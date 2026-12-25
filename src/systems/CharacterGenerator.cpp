#include "CharacterGenerator.h"

#include "core/Rng.h"
#include "systems/AnatomyOutput.h"
#include "systems/KitSystem.h"
#include "systems/AncestryEngine.h"
#include "systems/CultivationEngine.h"

#include <algorithm>
#include <cmath>
#include <random>
#include <stdexcept>

namespace terra::systems {
namespace {
core::SeededRng& randomEngine() {
    static core::SeededRng engine{0xC0FFEE01ull};
    return engine;
}

template <typename T>
const T* findById(const std::vector<T>& values, const std::string& id) {
    const auto found = std::find_if(values.begin(), values.end(),
        [&id](const T& value) { return value.id == id; });
    return found == values.end() ? nullptr : &*found;
}

const registry::SubraceDefinition* findSubrace(const registry::RaceDefinition& race, const std::string& id) {
    return findById(race.subraces, id);
}

const registry::RaceDefinition* raceFor(const registry::GameDataRegistry& data, const core::ParentRecord& record) {
    return data.race(record.raceId);
}

const registry::SubraceDefinition* subraceFor(const registry::GameDataRegistry& data, const core::ParentRecord& record) {
    const auto* race = raceFor(data, record);
    return race ? findSubrace(*race, record.subraceId) : nullptr;
}

core::OrganizationType organizationTypeFrom(const std::string& type) {
    if (type == "clan") return core::OrganizationType::Clan;
    if (type == "sect") return core::OrganizationType::Sect;
    if (type == "guild") return core::OrganizationType::Guild;
    return core::OrganizationType::Other;
}

std::string gradeAtRank(const registry::GameDataRegistry& data, int rank) {
    const auto& grades = data.grades();
    if (grades.empty()) return "C";
    rank = std::clamp(rank, 0, static_cast<int>(grades.size()) - 1);
    return grades[static_cast<std::size_t>(rank)].id;
}
}

CharacterGenerator::CharacterGenerator(const registry::GameDataRegistry& data, const registry::ItemRegistry& items,
                                       const config::BalanceConfig& balance)
    : data_(data), items_(items), balance_(balance), catalog_(data, items, &balance) {}

core::ParentProfile CharacterGenerator::makeParent(const std::string& name, const std::string& raceId,
                                                    const std::string& subraceId) const {
    const auto* race = data_.race(raceId);
    if (!race) throw std::invalid_argument("Unknown parent race id: " + raceId);
    const auto* subrace = findSubrace(*race, subraceId);
    if (!subrace) throw std::invalid_argument("Unknown parent subrace id: " + subraceId);

    core::ParentProfile profile;
    profile.record.name = name;
    profile.record.raceId = race->id;
    profile.record.raceName = race->name;
    profile.record.subraceId = subrace->id;
    profile.record.subraceName = subrace->name;
    AncestryEngine ancestry(data_, balance_);
    for (const auto& attribute : data_.attributes()) {
        const auto shift = subrace->attributeGradeWeights.find(attribute.id);
        profile.attributeGrades[attribute.id] = ancestry.shiftedGrade(shift == subrace->attributeGradeWeights.end()
            ? 1.0 : shift->second);
    }
    profile.spiritualRootGrade = ancestry.shiftedGrade(1.0);
    return profile;
}

core::Character CharacterGenerator::generate(const std::string& raceId, const std::string& subraceId,
                                             const std::string& backgroundId, int rerollsRemaining) const {
    const auto* race = data_.race(raceId);
    if (!race) throw std::invalid_argument("Unknown race id: " + raceId);
    const auto* subrace = findSubrace(*race, subraceId);
    if (!subrace) throw std::invalid_argument("Unknown subrace id: " + subraceId);
    const auto* background = findById(data_.backgrounds(), backgroundId);
    if (!background) throw std::invalid_argument("Unknown background id: " + backgroundId);

    core::AncestryState ancestry;
    ancestry.dominantRaceId = race->id;
    ancestry.dominantRaceName = race->name;
    ancestry.dominantSubraceId = subrace->id;
    ancestry.dominantSubraceName = subrace->name;
    ancestry.summary = "Lineage: " + subrace->name + " (" + race->name + ").";
    ancestry.outlierTier = AncestryEngine(data_, balance_).rollOutlier();
    if (ancestry.outlierTier != core::OutlierTier::None)
        ancestry.summary += std::string(" ") + core::outlierTierName(ancestry.outlierTier) + ".";
    return build(nullptr, nullptr, ancestry, *race, *subrace, *background, rerollsRemaining);
}

core::Character CharacterGenerator::generateFromParents(const core::ParentProfile& mother,
                                                        const core::ParentProfile& father,
                                                        const std::string& backgroundId,
                                                        int rerollsRemaining) const {
    const auto* background = findById(data_.backgrounds(), backgroundId);
    if (!background) throw std::invalid_argument("Unknown background id: " + backgroundId);
    AncestryEngine ancestryEngine(data_, balance_);
    const auto ancestry = ancestryEngine.resolve(mother, father);
    const auto* race = data_.race(ancestry.dominantRaceId);
    if (!race) throw std::invalid_argument("Dominant ancestry references an unknown race");
    const auto* subrace = findSubrace(*race, ancestry.dominantSubraceId);
    if (!subrace) throw std::invalid_argument("Dominant ancestry references an unknown subrace");
    return build(&mother, &father, ancestry, *race, *subrace, *background, rerollsRemaining);
}

core::Character CharacterGenerator::build(const core::ParentProfile* mother, const core::ParentProfile* father,
                                          const core::AncestryState& ancestry, const registry::RaceDefinition& race,
                                          const registry::SubraceDefinition& subrace,
                                          const registry::BackgroundDefinition& background,
                                          int rerollsRemaining) const {
    core::Character character;
    character.name = "New Cultivator";
    character.raceId = race.id;
    character.raceName = race.name;
    character.subraceId = subrace.id;
    character.subraceName = subrace.name;
    character.backgroundId = background.id;
    character.backgroundName = background.name;
    character.ancestry = ancestry;
    character.rerollsRemaining = std::clamp(rerollsRemaining, 0, balance_.character.rerollLimit);
    character.learnedCombatSkills = {"basic_offense", "basic_defensive", "do_nothing",
                                     "push_ups", "divine_sense_scan"};
    for (const auto& skillId : character.learnedCombatSkills) {
        if (const auto* technique = data_.technique(skillId)) {
            core::TechniqueMasteryState mastery;
            mastery.techniqueId = skillId;
            mastery.rank = std::max(1, technique->rank);
            character.techniqueMastery.emplace(skillId, std::move(mastery));
        }
    }
    character.history = "Raised as a " + background.name + ". " + background.description;

    AncestryEngine ancestryEngine(data_, balance_);
    const bool parentMode = mother != nullptr && father != nullptr;

    std::uniform_real_distribution<double> unit(0.0, 1.0);
    for (const auto& definition : data_.attributes()) {
        const registry::SubraceDefinition* sourceSubrace = &subrace;
        if (parentMode) {
            const std::string source = ancestry.traitSources.contains(definition.id)
                ? ancestry.traitSources.at(definition.id) : "mother";
            const auto& record = source == "father" ? father->record : mother->record;
            if (const auto* found = subraceFor(data_, record)) sourceSubrace = found;
        }

        double minimum = definition.minimum;
        double maximum = definition.maximum;
        if (const auto range = sourceSubrace->attributeRanges.find(definition.id);
            range != sourceSubrace->attributeRanges.end()) {
            minimum = range->second.first;
            maximum = range->second.second;
        }
        double value = std::uniform_real_distribution<double>(minimum, maximum)(randomEngine());
        if (const auto bonus = background.attributeBonuses.find(definition.id); bonus != background.attributeBonuses.end())
            value += bonus->second;

        std::string grade;
        if (parentMode) {
            const std::string& motherGrade = mother->attributeGrades.contains(definition.id)
                ? mother->attributeGrades.at(definition.id) : std::string{"C"};
            const std::string& fatherGrade = father->attributeGrades.contains(definition.id)
                ? father->attributeGrades.at(definition.id) : std::string{"C"};
            const bool skip = std::bernoulli_distribution(balance_.character.skipGenerationChance)(randomEngine());
            grade = ancestryEngine.inheritGrade(motherGrade, fatherGrade, skip);
        } else {
            const auto shift = sourceSubrace->attributeGradeWeights.find(definition.id);
            grade = ancestryEngine.shiftedGrade(shift == sourceSubrace->attributeGradeWeights.end()
                ? 1.0 : shift->second);
        }
        character.attributes.emplace(definition.id,
            core::AttributeState{definition.id, definition.name, value, grade, 0.0});
    }

    // Spiritual Root: fixed birth grade/value/composition.
    if (parentMode) {
        const bool skip = std::bernoulli_distribution(balance_.character.skipGenerationChance)(randomEngine());
        character.spiritualRoot.grade = ancestryEngine.inheritGrade(
            mother->spiritualRootGrade, father->spiritualRootGrade, skip);
    } else {
        character.spiritualRoot.grade = ancestryEngine.shiftedGrade(1.0);
    }
    character.spiritualRoot.currentValue = std::uniform_real_distribution<double>(
        data_.spiritualRootRules().minimumValue, data_.spiritualRootRules().maximumValue)(randomEngine());
    std::discrete_distribution<std::size_t> rootComposition(
        data_.spiritualRootRules().compositionWeights.begin(), data_.spiritualRootRules().compositionWeights.end());
    const std::size_t leaningCount = rootComposition(randomEngine());
    character.spiritualRoot.neutral = leaningCount == 0;
    if (leaningCount > 0 && !data_.elements().empty()) {
        std::vector<std::size_t> elementIndices(data_.elements().size());
        for (std::size_t i = 0; i < elementIndices.size(); ++i) elementIndices[i] = i;
        std::shuffle(elementIndices.begin(), elementIndices.end(), randomEngine());
        for (std::size_t i = 0; i < std::min(leaningCount, elementIndices.size()); ++i)
            character.spiritualRoot.elementalLeanings.push_back(data_.elements()[elementIndices[i]].id);
    }

    // Elemental affinities: every element gets a grade and a current value.
    for (const auto& element : data_.elements()) {
        double shift = 1.0;
        if (const auto leaning = subrace.affinityGradeWeights.find(element.id);
            leaning != subrace.affinityGradeWeights.end()) shift = leaning->second;
        const std::string grade = ancestryEngine.shiftedGrade(shift);
        const double value = std::uniform_real_distribution<double>(0.0, 10.0)(randomEngine());
        const auto* gradeDefinition = data_.grade(grade);
        const int rank = std::max(0, data_.gradeRank(grade));
        character.affinities.emplace(element.id, core::AffinityState{
            element.id, grade, value, 0.0,
            gradeDefinition ? gradeDefinition->growthMultiplier : 1.0,
            gradeDefinition ? gradeDefinition->maximumMultiplier : 1.0,
            1.0 + 0.1 * static_cast<double>(rank)});
    }

    // Qi Recovery affinity profile: its own grade/value rolled at birth.
    character.cultivation.qiRecoveryGrade = ancestryEngine.shiftedGrade(1.0);
    character.cultivation.qiRecoveryValue = std::uniform_real_distribution<double>(0.0, 10.0)(randomEngine());
    character.cultivation.qiRecoveryExperience = 0.0;

    // Overall outlier: rare profile that escapes the usual racial distribution.
    if (ancestry.outlierTier != core::OutlierTier::None && !character.attributes.empty()) {
        const double multiplier = ancestry.outlierTier == core::OutlierTier::Heavenly
            ? balance_.character.heavenlyOutlierMultiplier
            : ancestry.outlierTier == core::OutlierTier::Big
                ? balance_.character.bigOutlierMultiplier
                : balance_.character.smallOutlierMultiplier;
        const int gradeSteps = ancestry.outlierTier == core::OutlierTier::Heavenly ? 3
            : ancestry.outlierTier == core::OutlierTier::Big ? 2 : 1;
        std::vector<std::string> attributeIds;
        for (const auto& [id, state] : character.attributes) { (void)state; attributeIds.push_back(id); }
        std::uniform_int_distribution<std::size_t> pick(0, attributeIds.size() - 1);
        auto& attribute = character.attributes.at(attributeIds[pick(randomEngine())]);
        attribute.value *= multiplier;
        attribute.potentialGrade = gradeAtRank(data_, data_.gradeRank(attribute.potentialGrade) + gradeSteps);
        character.spiritualRoot.grade = gradeAtRank(data_,
            data_.gradeRank(character.spiritualRoot.grade) + gradeSteps);
        character.spiritualRoot.currentValue = std::min(
            data_.spiritualRootRules().maximumValue,
            character.spiritualRoot.currentValue * std::sqrt(multiplier));
    }

    // Starting maximum Qi is derived from Spiritual Root grade and value.
    const int rootRank = std::max(0, data_.gradeRank(character.spiritualRoot.grade));
    const double gradeFactor = data_.grades().size() > 1
        ? static_cast<double>(rootRank) / static_cast<double>(data_.grades().size() - 1) : 0.0;
    const double valueSpan = std::max(0.001,
        data_.spiritualRootRules().maximumValue - data_.spiritualRootRules().minimumValue);
    const double valueFactor = (character.spiritualRoot.currentValue - data_.spiritualRootRules().minimumValue) / valueSpan;
    const double qiFactor = std::clamp((gradeFactor + valueFactor) * 0.5, 0.0, 1.0);
    const double startingMaximumQi = balance_.character.startingMaximumQiMinimum +
        (balance_.character.startingMaximumQiMaximum - balance_.character.startingMaximumQiMinimum) * qiFactor;
    character.cultivation.baseMaximumQi = startingMaximumQi;
    character.cultivation.maximumQi = startingMaximumQi;
    character.cultivation.maximumQiSyncValue = startingMaximumQi;
    character.cultivation.lastBreakthroughQiCost = balance_.cultivation.startingBreakthroughQiCost;
    // Divine Sense pool starts full (mortal realm rank 0).
    {
        const auto ds = character.attributes.find("divine_sense");
        const double dsValue = ds == character.attributes.end() ? 0.0 : ds->second.value;
        character.divineSense.maximum = balance_.perception.divineSensePoolBase +
            std::max(0.0, dsValue) * balance_.perception.divineSensePoolPerPoint;
        character.divineSense.current = character.divineSense.maximum;
    }

    // Anatomy nodes come from the race/subrace definition, defaulting to all registered nodes.
    std::vector<std::string> anatomyIds = race.baselineAnatomyNodeIds;
    for (const auto& nodeId : subrace.extraAnatomyNodeIds)
        anatomyIds.push_back(nodeId);
    if (anatomyIds.empty()) {
        for (const auto& node : data_.anatomyNodes()) anatomyIds.push_back(node.id);
    }
    for (const auto& nodeId : anatomyIds) {
        const auto* definition = data_.anatomyNode(nodeId);
        if (!definition) continue;
        core::AnatomyNodeState state;
        state.id = definition->id;
        state.name = definition->name;
        state.category = definition->category;
        state.weight = definition->weight;
        state.soulNode = definition->soulNode;
        state.baseHealth = definition->baseHealth > 0.0 ? definition->baseHealth : 50.0;
        state.healthGrowthRate = definition->healthGrowthRate;
        state.secondary = definition->secondary;
        state.bloodNode = definition->bloodNode;
        state.vitalityDefined = definition->vitalityDefined;
        state.protectedBy = definition->protectedBy;
        state.healthPool = definition->healthPool;
        state.targetable = definition->targetable;
        state.meridianChannel = definition->meridianChannel;
        state.defenseAllocation = definition->defenseAllocation >= 0.0
            ? definition->defenseAllocation
            : core::defaultAnatomyDefenseAllocation(definition->id);
        if (const auto raceOverride = race.defenseAllocations.find(definition->id);
            raceOverride != race.defenseAllocations.end())
            state.defenseAllocation = raceOverride->second;
        if (const auto subraceOverride = subrace.defenseAllocations.find(definition->id);
            subraceOverride != subrace.defenseAllocations.end())
            state.defenseAllocation = subraceOverride->second;
        if (!state.healthPool) {
            state.integrity = 0.0;
            state.maximumIntegrity = 0.0;
            state.vitality = 0.0;
        } else {
            state.integrity = state.baseHealth;
            state.maximumIntegrity = state.baseHealth;
            state.vitality = definition->vitalityDefined ? definition->vitality
                : (definition->secondary
                    ? 0.0 : core::anatomyVitalityFor(definition->id));
        }
        if (state.meridianChannel) {
            const double spread = 0.05;
            const double baseQuality = definition->baseMeridianQuality > 0.0
                ? definition->baseMeridianQuality : 1.0;
            // Derive the roll from a local copy of the generator state so
            // adding Meridian quality never shifts later generation rolls.
            core::SeededRng qualityRng{randomEngine().state ^ 0x9E3779B97F4A7C15ull};
            const double offset = (qualityRng.nextDouble() * 2.0 - 1.0) * spread;
            state.baseMeridianQuality = std::max(0.0, baseQuality + offset);
            state.meridianQuality = state.baseMeridianQuality;
        }
        if (definition->id == "head") {
            state.visualOutput = 5.0;
            state.auditoryOutput = 5.0;
        }
        if (definition->id == "soul_sea")
            state.soulOutput = 5.0;
        if (!definition->soulNode && !definition->secondary && !definition->bloodNode && state.healthPool) {
            const auto strIt = character.attributes.find("strength");
            const auto dexIt = character.attributes.find("dexterity");
            state.strengthOutput =
                strIt == character.attributes.end() ? 0.0 : strIt->second.value;
            state.dexterityOutput =
                dexIt == character.attributes.end() ? 0.0 : dexIt->second.value;
        }
        state.efficiency = 1.0;
        state.effects = definition->effects;
        character.anatomy.nodes.emplace(state.id, std::move(state));
    }
    // Blood pool is universal anatomy (v56), even when a race baseline
    // lists an explicit subset of nodes.
    if (character.anatomy.nodes.count("blood") == 0) {
        if (const auto* definition = data_.anatomyNode("blood")) {
            core::AnatomyNodeState state;
            state.id = definition->id;
            state.name = definition->name;
            state.category = definition->category;
            state.weight = definition->weight;
            state.baseHealth = definition->baseHealth > 0.0 ? definition->baseHealth : 100.0;
            state.healthGrowthRate = definition->healthGrowthRate;
            state.secondary = definition->secondary;
            state.bloodNode = true;
            state.vitalityDefined = true;
            state.vitality = 0.0;
            state.protectedBy = definition->protectedBy;
            state.healthPool = true;
            state.targetable = false;
            state.meridianChannel = definition->meridianChannel;
            state.defenseAllocation = 0.0;
            state.integrity = state.baseHealth;
            state.maximumIntegrity = state.baseHealth;
            state.efficiency = 1.0;
            state.effects = definition->effects;
            character.anatomy.nodes.emplace(state.id, std::move(state));
        }
    }
    // Sensory subparts are universal anatomy even when a race baseline lists
    // an explicit subset of nodes.
    for (const char* requiredId : {"eyes", "ears"}) {
        if (character.anatomy.nodes.count(requiredId) != 0) continue;
        const auto* definition = data_.anatomyNode(requiredId);
        if (definition == nullptr) continue;
        core::AnatomyNodeState state;
        state.id = definition->id;
        state.name = definition->name;
        state.category = definition->category;
        state.weight = definition->weight;
        state.baseHealth = definition->baseHealth > 0.0 ? definition->baseHealth : 5.0;
        state.healthGrowthRate = definition->healthGrowthRate;
        state.secondary = true;
        state.protectedBy = definition->protectedBy.empty()
            ? std::string{"head"} : definition->protectedBy;
        state.healthPool = definition->healthPool;
        state.targetable = definition->targetable;
        state.meridianChannel = definition->meridianChannel;
        state.defenseAllocation = definition->defenseAllocation >= 0.0
            ? definition->defenseAllocation
            : core::defaultAnatomyDefenseAllocation(definition->id);
        state.integrity = state.baseHealth;
        state.maximumIntegrity = state.baseHealth;
        state.vitality = 0.0;
        state.efficiency = 1.0;
        state.effects = definition->effects;
        character.anatomy.nodes.emplace(state.id, std::move(state));
    }

    // Effective maximum Qi depends on the generated Meridian quality.
    refreshEffectiveMaximumQi(character, false);
    character.cultivation.currentQi = character.cultivation.maximumQi;

    std::uniform_int_distribution<int> lifespan(race.lifespanMinimum, race.lifespanMaximum);
    character.maximumLifespan = lifespan(randomEngine());
    character.lifespanYears = character.maximumLifespan;
    character.movementMultiplier = subrace.movement;
    character.lifeStage = character.age < 6 ? "child" : character.age < 16 ? "youth"
        : character.age < 60 ? "adult" : "elder";

    // Starting method and organization access from the background.
    if (!background.startingMethodId.empty()) {
        if (const auto* method = data_.method(background.startingMethodId)) {
            core::CultivationMethodState state;
            state.id = method->id;
            state.name = method->name;
            state.masteryRank = 1;
            state.activelyCultivated = true;
            state.talentMultiplier = rollMethodTalent(balance_, method->grade);
            state.attributeGrowthMultipliers = method->attributeGrowthMultipliers;
            state.qiCapacityMultiplier = method->qiCapacityMultiplier;
            state.qiRecoveryMultiplier = method->qiRecoveryMultiplier;
            state.lifespanMultiplier = method->lifespanMultiplier;
            state.affinityTrainingMultiplier = method->affinityTrainingMultiplier;
            state.comprehensionMultiplier = method->comprehensionMultiplier;
            state.sourceQuality = "Common";
            character.cultivation.methods.push_back(std::move(state));
        }
    }
    if (!background.startingOrganizationId.empty()) {
        const auto found = std::find_if(data_.organizations().begin(), data_.organizations().end(),
            [&background](const auto& organization) { return organization.id == background.startingOrganizationId; });
        if (found != data_.organizations().end()) {
            core::OrganizationMembership membership;
            membership.organizationId = found->id;
            membership.type = organizationTypeFrom(found->type);
            membership.rankId = background.startingRankId.empty() && !found->ranks.empty()
                ? found->ranks.front().id : background.startingRankId;
            membership.service = 10.0;
            membership.reputation = 5.0;
            membership.contribution = 5.0;
            membership.loyalty = 10.0;
            character.society.memberships.push_back(std::move(membership));
        }
    }

    for (const auto& itemId : background.startingItemIds) {
        const auto item = items_.items().find(itemId);
        if (item != items_.items().end()) character.inventory.add(item->second, 1);
    }
    for (const auto& kitId : background.startingKitIds) {
        const auto kitItems = KitSystem::resolveById(data_, catalog_, kitId,
            "background|" + background.id + "|" + race.id + "|" + subrace.id);
        for (const auto& itemId : kitItems) {
            const auto item = items_.items().find(itemId);
            if (item != items_.items().end()) character.inventory.add(item->second, 1);
        }
    }
    if (const auto ration = items_.items().find("travel_ration"); ration != items_.items().end())
        character.inventory.add(ration->second, 2);

    if (character.ancestry.parentRoll)
        character.history += " Born to " + character.ancestry.mother.name + " and " + character.ancestry.father.name + ".";
    else
        character.history += " Raised within the " + subrace.name + " tradition.";
    return character;
}

} // namespace terra::systems
