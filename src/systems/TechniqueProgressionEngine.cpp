#include "TechniqueProgressionEngine.h"

#include "registry/ItemRegistry.h"
#include "systems/AnatomyOutput.h"

#include <algorithm>
#include <cctype>
#include <random>
#include <cmath>
#include <iomanip>
#include <sstream>

namespace terra::systems {
namespace {
std::string fixed(double value, int precision = 2) {
    std::ostringstream stream;
    stream.setf(std::ios::fixed);
    stream.precision(precision);
    stream << value;
    return stream.str();
}
} // namespace

TechniqueProgressionEngine::TechniqueProgressionEngine(const registry::GameDataRegistry& data,
                                                       const registry::ItemRegistry& items,
                                                       const config::BalanceConfig& balance)
    : data_(data), items_(&items), balance_(balance), cultivation_(data, balance) {}

TechniqueProgressionEngine::TechniqueProgressionEngine(const registry::GameDataRegistry& data,
                                                       const config::BalanceConfig& balance)
    : data_(data), balance_(balance), cultivation_(data, balance) {}

core::TechniqueMasteryState& TechniqueProgressionEngine::ensureState(
    core::Character& character, const registry::TechniqueDefinition& technique) const {
    auto found = character.techniqueMastery.find(technique.id);
    if (found == character.techniqueMastery.end()) {
        core::TechniqueMasteryState state;
        state.techniqueId = technique.id;
        state.rank = std::max(1, technique.rank);
        found = character.techniqueMastery.emplace(technique.id, std::move(state)).first;
    }
    if (found->second.rank < 1) found->second.rank = std::max(1, technique.rank);
    if (found->second.masteryLevel < 0) found->second.masteryLevel = 0;
    if (found->second.masteryExperience < 0.0) found->second.masteryExperience = 0.0;
    return found->second;
}

core::TechniqueMasteryState TechniqueProgressionEngine::masteryFor(
    const core::Character& character, const registry::TechniqueDefinition& technique) const {
    const auto found = character.techniqueMastery.find(technique.id);
    if (found != character.techniqueMastery.end()) return found->second;
    core::TechniqueMasteryState state;
    state.techniqueId = technique.id;
    state.rank = std::max(1, technique.rank);
    return state;
}

double TechniqueProgressionEngine::experienceToNextLevel(
    const core::Character& character, const core::TechniqueMasteryState& state, int maxLevel) const {
    (void)character;
    if (state.masteryLevel >= maxLevel) return 0.0;
    return std::max(0.0, balance_.technique.masteryXpBasePerLevel +
        state.masteryLevel * balance_.technique.masteryXpLevelScale);
}

SkillAvailability TechniqueProgressionEngine::skillAvailability(
        const core::Character& character,
        const registry::TechniqueDefinition& technique) const {
    SkillAvailability result;
    if (!technique.actuationNode.empty()) {
        const auto node = character.anatomy.nodes.find(technique.actuationNode);
        if (node != character.anatomy.nodes.end() && node->second.maximumIntegrity > 0.0 &&
            node->second.integrity / node->second.maximumIntegrity <
                balance_.injury.minimumLimbCondition) {
            const auto* definition = data_.anatomyNode(technique.actuationNode);
            result.usable = false;
            result.reason = (definition ? definition->name : technique.actuationNode) +
                " is too injured";
            return result;
        }
    }
    const auto mainHand = character.inventory.equipmentSlots.find("main_hand");
    const core::InventoryStack* weaponStack = mainHand == character.inventory.equipmentSlots.end()
        ? nullptr : character.inventory.stackFor(mainHand->second);
    const core::ItemDefinition* weapon = nullptr;
    bool mainHandOccupied = weaponStack && weaponStack->durability > 0;
    if (weaponStack && weaponStack->durability > 0 && items_) {
        const auto found = items_->items().find(weaponStack->itemId);
        if (found != items_->items().end()) {
            if (found->second.category == "weapon") weapon = &found->second;
            else mainHandOccupied = false;
        }
    }
    if (technique.requiresFreeHand && mainHandOccupied) {
        result.usable = false;
        result.reason = "Needs a free hand";
        return result;
    }
    if (technique.divineSenseCost > 0.0 &&
        character.divineSense.current + 1.0e-9 < technique.divineSenseCost) {
        result.usable = false;
        result.reason = "Divine Sense exhausted";
        return result;
    }
    if (!technique.combatStyleId.empty()) {
        if (const auto* style = data_.combatStyle(technique.combatStyleId)) {
            if (style->category == "weapon" &&
                (!weapon || weapon->combatStyleId != technique.combatStyleId)) {
                result.usable = false;
                result.reason = "Requires a " + style->name + " weapon equipped";
                return result;
            }
        }
    }
    return result;
}

core::CombatSkill TechniqueProgressionEngine::combatSkill(
    const core::Character& character, const registry::TechniqueDefinition& technique) const {
    const auto state = masteryFor(character, technique);
    const double masteryMultiplier = std::max(0.0,
        1.0 + state.masteryLevel * balance_.technique.masteryStatPerLevel);
    const int baseRank = std::max(1, technique.rank);
    const double rankMultiplier = std::pow(std::max(0.0, balance_.technique.rankStatMultiplier),
        std::max(0, state.rank - baseRank));
    const double flawFactor = state.flawed
        ? std::clamp(1.0 - 0.30 * std::clamp(state.flawSeverity, 0.0, 1.0), 0.05, 1.0) : 1.0;
    const double statMultiplier = masteryMultiplier * rankMultiplier * flawFactor;
    const double speedMultiplier = std::max(0.0,
        1.0 + state.masteryLevel * balance_.technique.masterySpeedPerLevel);

    double elementMultiplier = 1.0;
    double qiCostMultiplier = 1.0;
    if (!technique.elementId.empty()) {
        const auto affinity = character.affinities.find(technique.elementId);
        if (affinity != character.affinities.end()) {
            bool suppressed = false;
            for (const auto& injury : character.injuries)
                if (injury.severity != core::InjurySeverity::Minor &&
                    injury.healingHoursRemaining > 0.0)
                    suppressed = true;
            const double value = std::max(0.0, affinity->second.currentValue) *
                (suppressed ? balance_.affinity.injurySuppressionFactor : 1.0);
            double rootFactor = 1.0;
            {
                const auto& root = character.spiritualRoot;
                const std::size_t leanings = root.elementalLeanings.size();
                const bool leaning = std::find(root.elementalLeanings.begin(),
                    root.elementalLeanings.end(), technique.elementId) !=
                    root.elementalLeanings.end();
                if (root.neutral || leanings == 0)
                    rootFactor = balance_.affinity.rootSpecializationNeutral;
                else if (leaning)
                    rootFactor = leanings == 1 ? balance_.affinity.rootSpecializationOne :
                        leanings == 2 ? balance_.affinity.rootSpecializationTwo :
                        balance_.affinity.rootSpecializationThree;
            }
            elementMultiplier = (1.0 + value * balance_.affinity.techniqueDamagePerPoint) *
                rootFactor;
            qiCostMultiplier = std::max(balance_.affinity.techniqueMinimumQiCostMultiplier,
                1.0 - value * balance_.affinity.techniqueQiCostReductionPerPoint);
        }
    }

    double anatomyCondition = 1.0;
    std::string blockedNode;
    if (!technique.combatAnatomyNodes.empty()) {
        for (const auto& nodeId : technique.combatAnatomyNodes) {
            const auto node = character.anatomy.nodes.find(nodeId);
            const double condition = node == character.anatomy.nodes.end()
                ? 0.0
                : std::clamp(node->second.integrity /
                    std::max(0.001, node->second.maximumIntegrity), 0.0, 1.0);
            if (condition < anatomyCondition) {
                anatomyCondition = condition;
                blockedNode = nodeId;
            }
        }
    }
    bool anatomyUsable = anatomyCondition >= balance_.injury.minimumLimbCondition;
    // Weighted part output (additive plan v4 §3.2): condition applies once
    // per part inside the weighted sums; the old min-anatomyCondition
    // multiplier is gone. Multiplicative S*D is deferred for legendary
    // skills.
    const WeightedOutput weighted = weightedOutput(
        character, technique.strengthWeights, technique.dexterityWeights,
        &technique.soulWeights);
    double outputFactor = 1.0;
    if (!technique.strengthWeights.empty() || !technique.dexterityWeights.empty()) {
        double shareS = technique.strengthShare;
        double shareD = technique.dexterityShare;
        if (shareS + shareD <= 0.0) {
            shareS = 1.0;
            shareD = 0.0;
        }
        const double shareSum = shareS + shareD;
        outputFactor = std::max(0.0, (shareS / shareSum * weighted.strength +
                                     shareD / shareSum * weighted.dexterity) /
                                        5.0);
        const auto checkWeightedGate = [&](const std::unordered_map<std::string, double>& weights) {
            for (const auto& [nodeId, weight] : weights) {
                if (weight < 0.2) continue;
                const auto node = character.anatomy.nodes.find(nodeId);
                const double condition = node == character.anatomy.nodes.end()
                    ? 0.0
                    : std::clamp(node->second.integrity /
                            std::max(0.001, node->second.maximumIntegrity), 0.0, 1.0);
                if (condition < balance_.injury.minimumLimbCondition) {
                    anatomyUsable = false;
                    blockedNode = nodeId;
                }
            }
        };
        checkWeightedGate(technique.strengthWeights);
        checkWeightedGate(technique.dexterityWeights);
    }

    // Physical reaction factor: normalized blend of Strength, Dexterity and
    // the Head's gated visual/auditory perception channels.
    const double reactionShareSum = technique.strengthShare + technique.dexterityShare +
        technique.visualShare + technique.auditoryShare;
    double reactionFactor = outputFactor;
    if (reactionShareSum > 0.0) {
        const double blended = technique.strengthShare * weighted.strength +
            technique.dexterityShare * weighted.dexterity +
            technique.visualShare * weighted.visual +
            technique.auditoryShare * weighted.auditory;
        reactionFactor = std::max(0.0, blended / reactionShareSum / 5.0);
    }
    double soulWeightSum = 0.0;
    for (const auto& [nodeId, weight] : technique.soulWeights) {
        (void)nodeId;
        soulWeightSum += std::max(0.0, weight);
    }
    const double soulFactor = soulWeightSum > 0.0
        ? std::max(0.0, weighted.soul / soulWeightSum / 5.0) : 0.0;
    core::CombatSkill skill;
    skill.id = technique.id;
    skill.name = technique.name;
    skill.elementId = technique.elementId;
    skill.targetingBonuses = technique.targetingBonuses;
    skill.defensive = technique.role == "defense" || technique.role == "movement";
    skill.defenseKind = technique.defenseKind;
    skill.physicalDamage = technique.physicalDamage * statMultiplier * elementMultiplier * outputFactor;
    skill.soulDamage = technique.soulDamage * statMultiplier * elementMultiplier;
    skill.physicalDefense = technique.physicalDefense * statMultiplier * elementMultiplier * outputFactor;
    skill.soulDefense = technique.soulDefense * statMultiplier * elementMultiplier;
    skill.physicalParry = technique.physicalParry * statMultiplier * elementMultiplier * reactionFactor;
    skill.soulParry = technique.soulParry * statMultiplier * elementMultiplier * soulFactor;
    skill.physicalEvade = technique.physicalEvade * statMultiplier * elementMultiplier * reactionFactor;
    skill.soulEvade = technique.soulEvade * statMultiplier * elementMultiplier * soulFactor;
    skill.qiCost = technique.qiCost * qiCostMultiplier;
    skill.staminaCost = technique.staminaCost;
    skill.divineSenseCost = technique.divineSenseCost;
    skill.speed = technique.speed * speedMultiplier + technique.combatSpeedBonus;
    // Blood/toxin strike fields (v56): technique values, augmented by the
    // equipped weapon's profile (bleed) and item blood metadata.
    skill.bleedChance = technique.bleedChance;
    skill.bleedAmount = technique.bleedAmount;
    skill.toxinType = technique.toxinType;
    skill.toxinChance = technique.toxinChance;
    skill.toxinAmount = technique.toxinAmount;
    skill.bloodCostPercent = technique.bloodCostPercent;
    skill.bloodRestorePercent = technique.bloodRestorePercent;
    skill.bloodDrainPercent = technique.bloodDrainPercent;
    if (items_ != nullptr) {
        const auto slot = character.inventory.equipmentSlots.find("main_hand");
        if (slot != character.inventory.equipmentSlots.end() && !slot->second.empty()) {
            const core::ItemDefinition* mainHand = nullptr;
            if (const auto direct = items_->items().find(slot->second);
                direct != items_->items().end())
                mainHand = &direct->second;
            else {
                for (const auto& stack : character.inventory.stacks) {
                    if (stack.instanceId != slot->second && stack.itemId != slot->second) continue;
                    if (const auto found = items_->items().find(stack.itemId);
                        found != items_->items().end()) { mainHand = &found->second; break; }
                }
            }
            if (mainHand != nullptr) {
                if (mainHand->bleedChance > skill.bleedChance) {
                    skill.bleedChance = mainHand->bleedChance;
                    skill.bleedAmount = std::max(skill.bleedAmount, mainHand->bleedAmount);
                }
                if (!mainHand->weaponProfileId.empty()) {
                    if (const auto* profile = data_.weaponProfile(mainHand->weaponProfileId)) {
                        if (profile->bleedChance > skill.bleedChance) {
                            skill.bleedChance = profile->bleedChance;
                            skill.bleedAmount = std::max(skill.bleedAmount, profile->bleedAmount);
                        }
                        if (skill.toxinType.empty() && !profile->toxinType.empty()) {
                            skill.toxinType = profile->toxinType;
                            skill.toxinChance = profile->toxinChance;
                            skill.toxinAmount = profile->toxinAmount;
                        }
                    }
                }
                if (mainHand->bloodSpellPower > 0.0) {
                    skill.physicalDamage *= 1.0 + mainHand->bloodSpellPower;
                    skill.soulDamage *= 1.0 + mainHand->bloodSpellPower;
                }
            }
        }
    }
    skill.anatomyUsable = anatomyUsable;
    skill.anatomyCondition = anatomyCondition;
    if (!anatomyUsable) {
        const auto* node = data_.anatomyNode(blockedNode);
        skill.anatomyBlockReason = technique.name + " cannot be used: " +
            (node ? node->name : blockedNode) + " is below " +
            std::to_string(static_cast<int>(balance_.injury.minimumLimbCondition * 100.0)) +
            "% integrity.";
    }
    return skill;
}

TechniqueMasteryGain TechniqueProgressionEngine::awardUse(core::Character& character,
                                                          const std::string& techniqueId) {
    const auto resolved = resolveTechnique(character, techniqueId);
    const registry::TechniqueDefinition* technique = resolved ? &*resolved : nullptr;
    if (!technique) {
        TechniqueMasteryGain result;
        result.message = "Unknown technique: " + techniqueId + ".";
        return result;
    }
    auto result = awardExperience(character, *technique, balance_.technique.masteryXpPerUse);
    cultivation_.awardMethodExperience(character, balance_.cultivation.methodXpPerCombatUse);
    for (const auto& [attributeId, rate] : technique->attributeXpPerHour)
        character.attributeCreationXp[attributeId] += rate;
    return result;
}

TechniqueMasteryGain TechniqueProgressionEngine::awardTraining(core::Character& character,
                                                               const std::string& techniqueId,
                                                               double hours,
                                                               double sessionXpFactor) {
    const auto resolved = resolveTechnique(character, techniqueId);
    const registry::TechniqueDefinition* technique = resolved ? &*resolved : nullptr;
    if (!technique) {
        TechniqueMasteryGain result;
        result.message = "Unknown technique: " + techniqueId + ".";
        return result;
    }
    if (!std::isfinite(hours) || hours <= 0.0) {
        TechniqueMasteryGain result;
        result.techniqueName = technique->name;
        result.message = "Choose a positive training duration.";
        return result;
    }
    auto result = awardExperience(character, *technique,
        balance_.technique.masteryXpPerTrainingHour * hours *
            std::max(0.0, sessionXpFactor));
    for (const auto& [attributeId, rate] : technique->attributeXpPerHour)
        character.attributeCreationXp[attributeId] += rate * hours;
    return result;
}

std::optional<registry::TechniqueDefinition> TechniqueProgressionEngine::resolveTechnique(
        const core::Character& character, const std::string& techniqueId) const {
    if (const auto* found = data_.technique(techniqueId)) return *found;
    for (const auto& custom : character.customTechniques) {
        if (custom.id != techniqueId) continue;
        registry::TechniqueDefinition definition;
        definition.id = custom.id;
        definition.name = custom.name;
        definition.role = custom.role;
        definition.description = custom.description;
        definition.elementId = custom.elementId;
        definition.combatStyleId = custom.combatStyleId;
        definition.requiredStyleLevel = custom.requiredStyleLevel;
        definition.qiCost = custom.qiCost;
        definition.staminaCost = custom.staminaCost;
        definition.speed = custom.speed;
        definition.physicalDamage = custom.physicalDamage;
        definition.soulDamage = custom.soulDamage;
        definition.physicalDefense = custom.physicalDefense;
        definition.soulDefense = custom.soulDefense;
        definition.physicalParry = custom.physicalParry;
        definition.soulParry = custom.soulParry;
        definition.physicalEvade = custom.physicalEvade;
        definition.soulEvade = custom.soulEvade;
        definition.defenseKind = custom.defenseKind;
        definition.visualShare = custom.visualShare;
        definition.auditoryShare = custom.auditoryShare;
        definition.soulWeights = custom.soulWeights;
        definition.rank = custom.rank;
        definition.maxLevel = custom.maxLevel;
        definition.actuationNode = custom.actuationNode;
        definition.requiresFreeHand = custom.requiresFreeHand;
        definition.attributeXpPerHour = custom.attributeXpPerHour;
        definition.combatAnatomyNodes = custom.combatAnatomyNodes;
        return definition;
    }
    return std::nullopt;
}

int TechniqueProgressionEngine::creationLevel(double accumulatedXp) const {
    double remaining = std::max(0.0, accumulatedXp);
    int level = 0;
    while (true) {
        const double cost = balance_.technique.creationXpBasePerLevel +
            level * balance_.technique.creationXpLevelScale;
        if (cost <= 0.0 || remaining < cost) break;
        remaining -= cost;
        ++level;
    }
    return level;
}

double TechniqueProgressionEngine::creationBudget(const core::Character& character) const {
    double total = 0.0;
    for (const auto& [id, xp] : character.attributeCreationXp) { (void)id; total += xp; }
    for (const auto& [id, xp] : character.affinityCreationXp) { (void)id; total += xp; }
    return creationLevel(total) * balance_.technique.creationBudgetPerLevel;
}

bool TechniqueProgressionEngine::createInternal(core::Character& character,
                                                const TechniqueCreationSpec& spec,
                                                double budget,
                                                const std::string& derivedFromId,
                                                std::string& message,
                                                const bool* flawOverride) {
    const std::string name = [&spec] {
        std::string trimmed;
        for (char ch : spec.name) {
            if (ch == ' ' && trimmed.empty()) continue;
            trimmed += ch;
        }
        while (!trimmed.empty() && trimmed.back() == ' ') trimmed.pop_back();
        return trimmed;
    }();
    if (name.empty()) { message = "Give the technique a name."; return false; }
    if (spec.role != "offense" && spec.role != "defense" && spec.role != "training") {
        message = "Choose offense, defense, or training.";
        return false;
    }
    if (!spec.elementId.empty() && !character.affinities.contains(spec.elementId)) {
        message = "You have no " + spec.elementId + " affinity to shape.";
        return false;
    }
    if (!spec.combatStyleId.empty()) {
        const auto* style = data_.combatStyle(spec.combatStyleId);
        if (!style) { message = "Unknown combat style."; return false; }
        const auto trained = character.combatStyles.find(spec.combatStyleId);
        const bool canUse = (trained != character.combatStyles.end() && trained->second.level >= 1) ||
            (!style->elementId.empty() && style->elementId == spec.elementId);
        if (!canUse) {
            message = "You have not trained in that combat style.";
            return false;
        }
    }
    const double total = spec.physicalDamage + spec.soulDamage +
        spec.physicalDefense + spec.soulDefense;
    if (spec.physicalDamage < 0.0 || spec.soulDamage < 0.0 || spec.physicalDefense < 0.0 ||
        spec.soulDefense < 0.0 || spec.qiCost < 0.0 || spec.staminaCost < 0.0 ||
        spec.speed <= 0.0) {
        message = "Technique stats cannot be negative and speed must be positive.";
        return false;
    }
    if (total <= 0.0) { message = "Allocate some power to the technique."; return false; }
    if (total > budget + 1.0e-9) {
        message = "That allocation exceeds your creation budget (" +
            std::to_string(static_cast<int>(budget)) + "). Train more first.";
        return false;
    }
    std::string slug;
    for (char ch : name) {
        const char lower = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        if ((lower >= 'a' && lower <= 'z') || (lower >= '0' && lower <= '9')) slug += lower;
        else if (!slug.empty() && slug.back() != '_') slug += '_';
    }
    while (!slug.empty() && slug.back() == '_') slug.pop_back();
    if (slug.empty()) slug = "form";
    std::string id = "custom_" + slug;
    for (int suffix = 1; data_.technique(id) || std::any_of(character.customTechniques.begin(),
            character.customTechniques.end(),
            [&id](const core::CustomTechniqueState& entry) { return entry.id == id; }); ++suffix)
        id = "custom_" + slug + "_" + std::to_string(suffix);
    const double flawChance = total > budget * 0.75 ? 0.30 : 0.05;
    const bool flawed = flawOverride != nullptr ? *flawOverride
        : std::bernoulli_distribution(flawChance)(rngRef());
    core::CustomTechniqueState custom;
    custom.id = id;
    custom.name = name;
    custom.role = spec.role;
    custom.elementId = spec.elementId;
    custom.combatStyleId = spec.combatStyleId;
    custom.qiCost = spec.qiCost;
    custom.staminaCost = spec.staminaCost;
    custom.speed = spec.speed;
    custom.physicalDamage = spec.physicalDamage;
    custom.soulDamage = spec.soulDamage;
    custom.physicalDefense = spec.physicalDefense;
    custom.soulDefense = spec.soulDefense;
    custom.physicalParry = spec.physicalParry;
    custom.soulParry = spec.soulParry;
    custom.physicalEvade = spec.physicalEvade;
    custom.soulEvade = spec.soulEvade;
    custom.defenseKind = spec.defenseKind.empty() && spec.role == "defense"
        ? std::string{"guard"} : spec.defenseKind;
    custom.visualShare = spec.visualShare;
    custom.auditoryShare = spec.auditoryShare;
    custom.rank = 1;
    custom.maxLevel = 10;
    custom.actuationNode = spec.role == "defense" ? "left_arm" : "right_arm";
    custom.requiresFreeHand = spec.combatStyleId.empty();
    custom.derivedFromId = derivedFromId;
    if (spec.physicalDamage > 0.0) custom.attributeXpPerHour["strength"] = spec.physicalDamage / 10.0;
    if (spec.soulDamage > 0.0) custom.attributeXpPerHour["spiritual_essence"] = spec.soulDamage / 10.0;
    if (spec.physicalDefense > 0.0) custom.attributeXpPerHour["constitution"] = spec.physicalDefense / 10.0;
    if (spec.soulDefense > 0.0) custom.attributeXpPerHour["divine_sense"] = spec.soulDefense / 10.0;
    if (spec.speed >= 1.2) custom.attributeXpPerHour["dexterity"] = 0.5;
    character.customTechniques.push_back(custom);
    if (std::find(character.learnedCombatSkills.begin(), character.learnedCombatSkills.end(), id) ==
        character.learnedCombatSkills.end())
        character.learnedCombatSkills.push_back(id);
    core::TechniqueMasteryState mastery;
    mastery.techniqueId = id;
    mastery.rank = 1;
    mastery.sourceRank = 1;
    mastery.flawed = flawed;
    mastery.flawSeverity = flawed ? 0.4 : 0.0;
    character.techniqueMastery[id] = mastery;
    message = std::string(derivedFromId.empty() ? "Created " : "Derived ") + name + " (" + id +
        ")" + (flawed ? ", though the form feels flawed." : ".");
    return true;
}

bool TechniqueProgressionEngine::createTechnique(core::Character& character,
                                                 const TechniqueCreationSpec& spec,
                                                 std::string& message,
                                                 const bool* flawOverride) {
    return createInternal(character, spec, creationBudget(character), "", message, flawOverride);
}

bool TechniqueProgressionEngine::deriveTechnique(core::Character& character,
                                                 const std::string& sourceId,
                                                 const TechniqueCreationSpec& spec,
                                                 std::string& message,
                                                 const bool* flawOverride) {
    const auto source = resolveTechnique(character, sourceId);
    if (!source) { message = "Unknown source technique."; return false; }
    const auto mastery = masteryFor(character, *source);
    if (mastery.masteryLevel < source->maxLevel || mastery.rank < 2) {
        message = "Deriving requires maximum mastery at rank 2 or higher.";
        return false;
    }
    TechniqueCreationSpec derived = spec;
    if (derived.physicalDamage == 0.0) derived.physicalDamage = source->physicalDamage;
    if (derived.soulDamage == 0.0) derived.soulDamage = source->soulDamage;
    if (derived.physicalDefense == 0.0) derived.physicalDefense = source->physicalDefense;
    if (derived.soulDefense == 0.0) derived.soulDefense = source->soulDefense;
    if (derived.speed == 1.0) derived.speed = source->speed;
    if (derived.qiCost == 0.0) derived.qiCost = source->qiCost;
    if (derived.staminaCost == 0.0) derived.staminaCost = source->staminaCost;
    if (derived.elementId.empty()) derived.elementId = source->elementId;
    if (derived.combatStyleId.empty()) derived.combatStyleId = source->combatStyleId;
    derived.role = source->role;
    const double budget = creationBudget(character) * (1.0 + 0.25 * std::max(0, mastery.rank - 2));
    return createInternal(character, derived, budget, sourceId, message, flawOverride);
}

bool TechniqueProgressionEngine::studyManualAdvancement(core::Character& character,
                                                        const std::string& techniqueId,
                                                        std::string& message) {
    const auto resolved = resolveTechnique(character, techniqueId);
    if (!resolved) { message = "Unknown technique."; return false; }
    auto& state = ensureState(character, *resolved);
    if (state.flawed) {
        state.flawed = false;
        state.flawSeverity = 0.0;
        message = "The manual corrects the flaws in your " + resolved->name + ".";
        return true;
    }
    if (state.masteryLevel >= resolved->maxLevel &&
        state.rank < balance_.technique.maxRankFromManual) {
        ++state.rank;
        message = "Study advances " + resolved->name + " to rank " +
            std::to_string(state.rank) + ".";
        return true;
    }
    message = "The manual offers no further insight into " + resolved->name + " yet.";
    return false;
}

std::string TechniqueProgressionEngine::applyManualSourceQuality(
        core::Character& character, const std::string& techniqueId,
        const std::string& sourceQuality) {
    const auto resolved = resolveTechnique(character, techniqueId);
    if (!resolved) return {};
    config::CultivationBalance::SourceQualityBalance quality{1.0, 0.15};
    if (const auto found = balance_.cultivation.sourceQualities.find(sourceQuality);
        found != balance_.cultivation.sourceQualities.end())
        quality = found->second;
    auto& state = ensureState(character, *resolved);
    std::string note;
    if (quality.flawChance > 0.0 && rngRef().chance(quality.flawChance)) {
        state.flawed = true;
        state.flawSeverity = std::clamp(quality.flawChance, 0.0, 1.0);
        note = " The form is flawed; better instruction could correct it.";
    }
    // Better sources teach faster: partial starting mastery scaled by the
    // ladder's learning multiplier.
    awardExperience(character, *resolved,
        balance_.technique.masteryXpBasePerLevel * quality.learningMultiplier * 0.5);
    return note;
}

TechniqueMasteryGain TechniqueProgressionEngine::awardExperience(
    core::Character& character, const registry::TechniqueDefinition& technique, double experience) {
    TechniqueMasteryGain result;
    result.techniqueName = technique.name;
    auto& state = ensureState(character, technique);
    result.previousLevel = state.masteryLevel;
    result.previousRank = state.rank;

    double gained = std::max(0.0, std::isfinite(experience) ? experience : 0.0);
    gained *= learningInsightFactor(balance_, character);
    if (state.flawed)
        gained *= std::clamp(1.0 - 0.30 * std::clamp(state.flawSeverity, 0.0, 1.0), 0.05, 1.0);
    result.experienceGained = gained;
    state.masteryExperience += gained;

    const int maxLevel = std::max(0, technique.maxLevel);
    while (state.masteryLevel < maxLevel) {
        const double threshold = experienceToNextLevel(character, state, maxLevel);
        if (threshold <= 0.0 || state.masteryExperience < threshold) break;
        state.masteryExperience -= threshold;
        ++state.masteryLevel;
        result.leveled = true;
    }
    if (state.masteryLevel >= maxLevel && state.rank < balance_.technique.maxRankFromUse) {
        ++state.rank;
        result.ranked = true;
        state.masteryExperience = 0.0;
    }

    result.level = state.masteryLevel;
    result.rank = state.rank;
    result.success = true;
    std::ostringstream message;
    message << technique.name << " mastery +" << fixed(gained) << " XP";
    if (result.leveled) message << "; level " << state.masteryLevel;
    if (result.ranked) message << "; rank " << state.rank;
    if (!result.leveled && !result.ranked) {
        const double next = experienceToNextLevel(character, state, maxLevel);
        if (next > 0.0)
            message << " (" << fixed(state.masteryExperience) << "/" << fixed(next) << ")";
        else
            message << " (maximum mastery)";
    }
    message << ".";
    result.message = message.str();
    return result;
}

} // namespace terra::systems
