#include "CultivationEngine.h"

#include "systems/AnatomyOutput.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <random>

namespace terra::systems {
namespace {
core::SeededRng& fallbackRng() {
    static core::SeededRng engine{0x5EED1234ull};
    return engine;
}
double attribute(const terra::core::Character& character, const std::string& id, double fallback = 5.0) {
    const double value = terra::core::effectiveAttributeValue(character, id);
    return value == 0.0 ? fallback : value;
}

double methodStateFactor(const config::BalanceConfig& balance,
                         const terra::core::CultivationMethodState& method) {
    double factor = 1.0;
    if (method.masteryRank >= 3) factor *= balance.cultivation.methodRankMasterMultiplier;
    else if (method.masteryRank >= 2) factor *= balance.cultivation.methodRankInitiateMultiplier;
    if (method.flawed)
        factor *= std::clamp(1.0 - 0.30 * std::clamp(method.flawSeverity, 0.0, 1.0), 0.05, 1.0);
    switch (method.compatibilityTier) {
    case 0: factor *= balance.cultivation.methodIncompatibleMultiplier; break;
    case 1: factor *= balance.cultivation.methodStrainingMultiplier; break;
    case 3: factor *= balance.cultivation.methodCompatibleMultiplier; break;
    default: break;
    }
    return std::max(0.0, factor);
}

double activeMethodMultiplier(const config::BalanceConfig& balance,
                              const terra::core::CultivationState& state,
                              const std::string& attributeId) {
    double result = 1.0;
    for (const auto& method : state.methods) {
        if (!method.activelyCultivated) continue;
        const auto found = method.attributeGrowthMultipliers.find(attributeId);
        if (found != method.attributeGrowthMultipliers.end()) result *= found->second;
        if (attributeId == "qi_capacity") result *= method.qiCapacityMultiplier;
        if (attributeId == "qi_recovery") result *= method.qiRecoveryMultiplier;
        result *= methodStateFactor(balance, method);
        break;
    }
    return result;
}

const std::pair<double, double>* talentRange(const config::BalanceConfig& balance, const std::string& grade) {
    const auto found = balance.cultivation.methodTalentRanges.find(grade);
    return found == balance.cultivation.methodTalentRanges.end() ? nullptr : &found->second;
}

std::string formatQuantity(double value) {
    char buffer[64];
    std::snprintf(buffer, sizeof(buffer), "%.2f", value);
    return buffer;
}
}

double methodTalentFallback(const config::BalanceConfig& balance, const std::string& grade) {
    const auto* range = talentRange(balance, grade);
    if (!range) return 1.0;
    return (range->first + range->second) * 0.5;
}

double rollMethodTalent(const config::BalanceConfig& balance, const std::string& grade) {
    const auto* range = talentRange(balance, grade);
    if (!range) return 1.0;
    return std::uniform_real_distribution<double>(range->first, range->second)(fallbackRng());
}

double cultivationMethodFactor(const config::BalanceConfig& balance,
                               const core::CultivationMethodState& method) {
    return methodStateFactor(balance, method);
}

double learningInsightFactor(const config::BalanceConfig& balance,
                             const core::Character& character) {
    const double insight = core::effectiveAttributeValue(character, "insight");
    const double threshold = balance.cultivation.learningInsightThreshold;
    if (insight <= threshold) return std::max(0.0, balance.cultivation.learningInsightBaseline);
    return std::max(0.0, balance.cultivation.learningInsightBaseline) +
        (insight - threshold) / std::max(0.001, balance.cultivation.learningInsightDivisor);
}

double CultivationEngine::awardMethodExperience(terra::core::Character& character,
                                                double amount) {
    if (!std::isfinite(amount) || amount <= 0.0) return 0.0;
    auto& methods = character.cultivation.methods;
    auto method = std::find_if(methods.begin(), methods.end(),
        [](const core::CultivationMethodState& entry) { return entry.activelyCultivated; });
    if (method == methods.end()) return 0.0;
    double quality = 1.0;
    const auto qualityIt = balance_.cultivation.sourceQualities.find(method->sourceQuality);
    if (qualityIt != balance_.cultivation.sourceQualities.end())
        quality = qualityIt->second.learningMultiplier;
    double factor = activeMethodTalent(character.cultivation) * quality;
    if (method->flawed)
        factor *= std::clamp(1.0 - 0.30 * std::clamp(method->flawSeverity, 0.0, 1.0), 0.05, 1.0);
    switch (method->compatibilityTier) {
    case 0: factor *= balance_.cultivation.methodIncompatibleMultiplier; break;
    case 1: factor *= balance_.cultivation.methodStrainingMultiplier; break;
    case 3: factor *= balance_.cultivation.methodCompatibleMultiplier; break;
    default: break;
    }
    const double applied = amount * std::max(0.0, factor);
    method->methodExperience += applied;
    int rank = std::max(1, method->masteryRank);
    if (method->methodExperience >= balance_.cultivation.methodRankMasterXp) rank = 3;
    else if (method->methodExperience >= balance_.cultivation.methodRankInitiateXp) rank = std::max(rank, 2);
    method->masteryRank = rank;
    return applied;
}

double CultivationEngine::passiveTick(terra::core::Character& character, double hours,
                                      double ambientQiDensity) {
    if (!std::isfinite(hours) || hours <= 0.0) return 0.0;
    if (character.needs.hunger >= 80.0 || character.needs.limitingFatigue() <= 0.0) return 0.0;
    auto& state = character.cultivation;
    const double talent = cultivationTalentMultiplier(state);
    const double root = std::max(0.0, character.spiritualRoot.currentValue);
    const double rootFactor = std::max(0.05,
        balance_.cultivation.meditationRootBaseline +
            root / std::max(0.001, balance_.cultivation.meditationRootDivisor));
    const double ambientFactor = std::max(0.0, 0.5 + 0.5 * std::max(0.0, ambientQiDensity));
    double buffMultiplier = 1.0;
    for (const auto& buff : character.activeBuffs)
        buffMultiplier *= buff.cultivationMultiplier;
    refreshEffectiveMaximumQi(character);
    const double meridian = meridianMultiplier(character);
    const double rawGain = state.maximumQi * balance_.cultivation.passiveMaxQiFractionPerDay *
        (hours / 24.0) * std::max(0.0, talent) * rootFactor *
        currentQiGrowthMultiplier(state) * ambientFactor * buffMultiplier;
    const double gain = rawGain * meridian;
    if (gain <= 0.0) return 0.0;
    const double baseGain = meridian > 1.0e-9 ? gain / meridian : rawGain;
    state.baseMaximumQi += baseGain;
    refreshEffectiveMaximumQi(character, false);
    state.currentQi = std::min(state.maximumQi, state.currentQi + gain);
    state.qiExperience += balance_.cultivation.passiveQiExperiencePerDay * (hours / 24.0) *
        std::max(0.0, talent) * currentQiGrowthMultiplier(state) * buffMultiplier;
    // Qi Recovery profile grows slowly through passive recovery.
    state.qiRecoveryExperience +=
        balance_.cultivation.qiRecoveryProfileXpPerDay * (hours / 24.0);
    const double growth = data_.grade(state.qiRecoveryGrade)
        ? data_.grade(state.qiRecoveryGrade)->growthMultiplier : 1.0;
    while (state.qiRecoveryExperience >= 10.0 + state.qiRecoveryValue * 10.0 &&
           state.qiRecoveryValue < 10.0) {
        state.qiRecoveryExperience -= 10.0 + state.qiRecoveryValue * 10.0;
        state.qiRecoveryValue = std::min(10.0,
            state.qiRecoveryValue + 0.1 * std::max(0.0, growth));
    }
    // Law comprehension seeps in while cultivating a method aligned with it.
    if (const auto* method = activeMethod(state)) {
        if (const auto* definition = data_.method(method->id)) {
            for (const auto& elementId : definition->preferredElements) {
                const auto* element = data_.element(elementId);
                const bool isLaw = element && (element->category == "elemental_law" ||
                    element->category == "supreme_edict" ||
                    elementId == "space" || elementId == "time");
                if (!isLaw) continue;
                double& track = character.lawComprehension[elementId];
                track = std::min(100.0, track +
                    balance_.cultivation.lawComprehensionGainPerHour * hours *
                        std::max(0.0, talent));
            }
        }
    }
    // Meridian quality grows slowly through passive cultivation; active
    // methods apply their bodyParts multiplier inside awardMeridianQuality.
    awardMeridianQuality(character, hours *
        (activeMethod(state) != nullptr ? 0.0015 : 0.0002), data_);
    return gain;
}

const terra::core::CultivationMethodState* CultivationEngine::activeMethod(
    const terra::core::CultivationState& state) const {
    for (const auto& method : state.methods) {
        if (method.activelyCultivated) return &method;
    }
    return nullptr;
}

double CultivationEngine::activeMethodTalent(const terra::core::CultivationState& state) const {
    const auto* method = activeMethod(state);
    if (!method) return 0.0;
    if (method->talentMultiplier > 0.0) return method->talentMultiplier;
    if (const auto* definition = data_.method(method->id))
        return methodTalentFallback(balance_, definition->grade);
    return 1.0;
}

double CultivationEngine::cultivationTalentMultiplier(const terra::core::CultivationState& state) const {
    const double talent = activeMethodTalent(state);
    return talent > 0.0 ? talent : balance_.cultivation.noActiveMethodCultivationMultiplier;
}


bool CultivationEngine::switchActiveMethod(terra::core::Character& character, const std::string& methodId) {
    auto& methods = character.cultivation.methods;
    const auto target = std::find_if(methods.begin(), methods.end(), [&methodId](const auto& method) {
        return method.id == methodId;
    });
    if (!methodId.empty() && target == methods.end()) return false;
    const auto active = std::find_if(methods.begin(), methods.end(), [](const auto& method) {
        return method.activelyCultivated;
    });
    if (active != methods.end() && active->id == methodId) return true;
    if (active != methods.end()) character.cultivationMethodAttributeValues.erase(active->id);
    for (auto& method : methods) method.activelyCultivated = !methodId.empty() && method.id == methodId;
    character.cultivation.qiRecoveryPerDay = calculateQiRecoveryPerDay(character);
    return true;
}

bool CultivationEngine::checkMethodRequirements(const terra::core::Character& character,
                                                const registry::MethodDefinition& definition,
                                                std::string& reason) const {
    const auto& requirements = definition.requirements;
    for (const auto& [attributeId, required] : requirements.attributes) {
        const double current = core::effectiveAttributeValue(character, attributeId);
        if (current + 1.0e-9 < required) {
            reason = definition.name + " requires " + attributeId + " >= " +
                formatQuantity(required) + " (current " + formatQuantity(current) + ").";
            return false;
        }
    }
    for (const auto& elementId : requirements.elements) {
        const auto affinity = character.affinities.find(elementId);
        if (affinity == character.affinities.end() || affinity->second.currentValue < 1.0) {
            reason = definition.name + " requires at least a trace of " + elementId +
                " affinity.";
            return false;
        }
    }
    for (const auto& nodeId : requirements.anatomyNodes) {
        if (character.anatomy.nodes.find(nodeId) == character.anatomy.nodes.end() ||
            nodeLiveCondition(character, nodeId) < 0.25) {
            reason = definition.name + " requires a sound " + nodeId + ".";
            return false;
        }
    }
    if (!requirements.raceTags.empty() &&
        std::find(requirements.raceTags.begin(), requirements.raceTags.end(),
            character.raceId) == requirements.raceTags.end() &&
        std::find(requirements.raceTags.begin(), requirements.raceTags.end(),
            character.subraceId) == requirements.raceTags.end()) {
        reason = definition.name + " can only be practiced by certain bloodlines.";
        return false;
    }
    if (!requirements.minimumRootGrade.empty() &&
        data_.gradeRank(character.spiritualRoot.grade) <
            data_.gradeRank(requirements.minimumRootGrade)) {
        reason = definition.name + " requires a Spiritual Root grade of at least " +
            requirements.minimumRootGrade + ".";
        return false;
    }
    if (character.spiritualRoot.currentValue + 1.0e-9 < requirements.minimumRootValue) {
        reason = definition.name + " requires a Spiritual Root value of at least " +
            formatQuantity(requirements.minimumRootValue) + ".";
        return false;
    }
    if (!requirements.minimumRealmId.empty()) {
        const auto& realms = data_.realms();
        const auto wanted = std::find_if(realms.begin(), realms.end(),
            [&requirements](const registry::RealmDefinition& realm) {
                return realm.id == requirements.minimumRealmId;
            });
        const auto current = std::find_if(realms.begin(), realms.end(),
            [&character](const registry::RealmDefinition& realm) {
                return realm.id == character.cultivation.realmId;
            });
        if (wanted != realms.end() && current != realms.end() && current < wanted) {
            reason = definition.name + " requires the " + wanted->name + " realm.";
            return false;
        }
    }
    return true;
}

int CultivationEngine::methodCompatibilityTier(
        const terra::core::Character& character,
        const registry::MethodDefinition& definition) const {
    int score = 2;
    const auto& root = character.spiritualRoot;
    const auto rootLeans = [&root](const std::string& elementId) {
        return std::find(root.elementalLeanings.begin(), root.elementalLeanings.end(),
            elementId) != root.elementalLeanings.end();
    };
    const auto affinityValue = [&character](const std::string& elementId) {
        const auto found = character.affinities.find(elementId);
        return found == character.affinities.end() ? 0.0 : found->second.currentValue;
    };
    for (const auto& elementId : definition.preferredElements)
        if (rootLeans(elementId) || affinityValue(elementId) >= 5.0)
            score = std::min(3, score + 1);
    for (const auto& elementId : definition.opposedElements)
        if (rootLeans(elementId) || affinityValue(elementId) >= 7.0)
            score = std::max(0, score - 1);
    const auto tagMatches = [&character](const std::string& tag) {
        return tag == character.raceId || tag == character.subraceId ||
            tag == character.backgroundId;
    };
    for (const auto& tag : definition.preferredTags)
        if (tagMatches(tag)) score = std::min(3, score + 1);
    for (const auto& tag : definition.opposedTags)
        if (tagMatches(tag)) score = std::max(0, score - 1);
    for (const auto& nodeId : definition.requirements.anatomyNodes) {
        if (character.anatomy.nodes.find(nodeId) != character.anatomy.nodes.end() &&
            nodeLiveCondition(character, nodeId) < 0.5)
            score = std::max(0, score - 1);
    }
    if (score == 1) {
        for (const auto& known : character.cultivation.methods) {
            if (std::find(definition.complementaryMethodIds.begin(),
                    definition.complementaryMethodIds.end(), known.id) !=
                definition.complementaryMethodIds.end()) {
                score = 2;
                break;
            }
        }
    }
    return std::clamp(score, 0, 3);
}

bool CultivationEngine::learnMethod(terra::core::Character& character,
                                    const registry::MethodDefinition& definition,
                                    const std::string& sourceQuality,
                                    std::string& message,
                                    const bool* flawOverride) {
    std::string reason;
    if (!checkMethodRequirements(character, definition, reason)) {
        message = reason;
        return false;
    }
    const auto qualityOf = [this](const std::string& quality) {
        const auto found = balance_.cultivation.sourceQualities.find(quality);
        return found == balance_.cultivation.sourceQualities.end()
            ? config::CultivationBalance::SourceQualityBalance{}
            : found->second;
    };
    const auto quality = qualityOf(sourceQuality);
    for (auto& known : character.cultivation.methods) {
        if (known.id != definition.id) continue;
        if (known.flawed &&
            quality.learningMultiplier > qualityOf(known.sourceQuality).learningMultiplier) {
            known.flawed = false;
            known.flawSeverity = 0.0;
            known.flawRevealed = true;
            known.revealed = true;
            known.sourceQuality = sourceQuality;
            message = "A better source exposed the flaws in your " + definition.name +
                "; they are corrected.";
            return true;
        }
        message = "You already know " + definition.name + ".";
        return false;
    }
    const bool flawed = flawOverride != nullptr ? *flawOverride
        : std::bernoulli_distribution(std::clamp(quality.flawChance, 0.0, 1.0))(rngRef());
    core::CultivationMethodState state;
    state.id = definition.id;
    state.name = definition.name;
    state.masteryRank = 1;
    state.talentMultiplier = rollMethodTalent(balance_, definition.grade);
    state.attributeGrowthMultipliers = definition.attributeGrowthMultipliers;
    state.qiCapacityMultiplier = definition.qiCapacityMultiplier;
    state.qiRecoveryMultiplier = definition.qiRecoveryMultiplier;
    state.lifespanMultiplier = std::max(0.0, definition.lifespanMultiplier);
    state.affinityTrainingMultiplier = std::max(0.0, definition.affinityTrainingMultiplier);
    state.comprehensionMultiplier = std::max(0.0, definition.comprehensionMultiplier);
    state.sourceQuality = sourceQuality;
    state.flawed = flawed;
    state.flawSeverity = flawed
        ? std::clamp(1.0 - 0.5 * quality.learningMultiplier, 0.1, 0.6) : 0.0;
    state.flawRevealed = false;
    state.revealed = true;
    state.compatibilityTier = methodCompatibilityTier(character, definition);
    state.methodExperience = balance_.cultivation.methodLearnBaseXp *
        std::max(0.0, quality.learningMultiplier) * (flawed ? 0.5 : 1.0);
    if (state.methodExperience >= balance_.cultivation.methodRankMasterXp)
        state.masteryRank = 3;
    else if (state.methodExperience >= balance_.cultivation.methodRankInitiateXp)
        state.masteryRank = 2;
    character.cultivation.methods.push_back(std::move(state));
    static const char* tierNames[] = {"Incompatible", "Straining", "Stable", "Compatible"};
    message = "Learned " + definition.name + " (" + sourceQuality + " source, " +
        tierNames[std::clamp(character.cultivation.methods.back().compatibilityTier, 0, 3)] +
        ")" + (flawed ? ", but the transcription seems flawed." : ".");
    return true;
}

bool CultivationEngine::createMethod(terra::core::Character& character,
                                     const std::string& name,
                                     const std::string& elementId,
                                     const std::string& grade,
                                     std::string& message) {
    const std::string trimmedName = [&name] {
        std::string trimmed;
        for (char ch : name) {
            if (ch == ' ' && trimmed.empty()) continue;
            trimmed += ch;
        }
        while (!trimmed.empty() && trimmed.back() == ' ') trimmed.pop_back();
        return trimmed;
    }();
    if (trimmedName.empty()) {
        message = "Give the method a name.";
        return false;
    }
    double totalCreationXp = 0.0;
    for (const auto& [id, xp] : character.affinityCreationXp) { (void)id; totalCreationXp += xp; }
    for (const auto& [id, xp] : character.attributeCreationXp) { (void)id; totalCreationXp += xp; }
    if (totalCreationXp < balance_.technique.creationXpBasePerLevel) {
        message = "Not enough creation insight yet (train and study first).";
        return false;
    }
    const auto affinityIt = character.affinities.find(elementId);
    if (affinityIt == character.affinities.end() || affinityIt->second.currentValue < 5.0) {
        message = "The method needs at least 5.0 affinity in its element.";
        return false;
    }
    std::string slug;
    for (char ch : trimmedName) {
        const char lower = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        if ((lower >= 'a' && lower <= 'z') || (lower >= '0' && lower <= '9')) slug += lower;
        else if (!slug.empty() && slug.back() != '_') slug += '_';
    }
    while (!slug.empty() && slug.back() == '_') slug.pop_back();
    if (slug.empty()) slug = "custom";
    std::string id = "custom_method_" + slug;
    for (int suffix = 1; data_.method(id) || std::any_of(character.cultivation.methods.begin(),
            character.cultivation.methods.end(),
            [&id](const core::CultivationMethodState& entry) { return entry.id == id; }); ++suffix)
        id = "custom_method_" + slug + "_" + std::to_string(suffix);
    const std::string useGrade = grade.empty() ? "C" : grade;
    const double affinityValue = affinityIt->second.currentValue;
    core::CultivationMethodState state;
    state.id = id;
    state.name = trimmedName;
    state.masteryRank = 1;
    state.talentMultiplier = rollMethodTalent(balance_, useGrade);
    state.qiCapacityMultiplier = 1.0;
    state.qiRecoveryMultiplier = 1.0 + affinityValue / 40.0;
    state.lifespanMultiplier = 1.0;
    state.affinityTrainingMultiplier = 1.0 + affinityValue / 50.0;
    state.comprehensionMultiplier = 1.05;
    state.sourceQuality = "Heavenly";
    state.revealed = true;
    if (!elementId.empty())
        state.attributeGrowthMultipliers["spiritual_essence"] =
            1.0 + affinityValue / 25.0;
    state.methodExperience = balance_.cultivation.methodLearnBaseXp;
    character.cultivation.methods.push_back(std::move(state));
    message = "Created method " + trimmedName + " (" + id + ").";
    return true;
}

terra::core::CultivationResult CultivationEngine::estimateMeditation(
    const terra::core::Character& character, const terra::core::CultivationState& state,
    double hours, double ambientQiDensity, double elementalFactor) const {
    terra::core::CultivationResult result;
    if (!std::isfinite(hours) || hours <= 0.0 || !std::isfinite(ambientQiDensity) || ambientQiDensity < 0.0) {
        result.message = "Meditation requires positive time and non-negative ambient Qi.";
        return result;
    }
    const double root = std::max(0.0, character.spiritualRoot.currentValue);
    const double essence = attribute(character, "spiritual_essence");
    const double qiControl = attribute(character, "qi_control");
    const double constitution = attribute(character, "constitution");
    const double insight = attribute(character, "insight");
    const double divineSense = attribute(character, "divine_sense");
    const auto* rootGrade = data_.grade(character.spiritualRoot.grade);
    const double gradeMultiplier = rootGrade ? std::max(0.0, rootGrade->growthMultiplier) : 1.0;
    const double rootMultiplier = std::max(0.05,
        balance_.cultivation.meditationRootBaseline + root / balance_.cultivation.meditationRootDivisor);
    const double controlMultiplier = std::max(0.05,
        balance_.cultivation.meditationControlBaseline + qiControl / balance_.cultivation.meditationControlDivisor);
    const double essenceMultiplier = std::max(0.05,
        balance_.cultivation.meditationEssenceBaseline +
        std::max(0.0, essence) / balance_.cultivation.meditationEssenceDivisor);
    const double constitutionMultiplier = std::max(0.05,
        balance_.cultivation.maximumQiGrowthConstitutionBaseline +
        std::max(0.0, constitution) / balance_.cultivation.maximumQiGrowthConstitutionDivisor);
    const double insightMultiplier = std::max(0.05,
        balance_.cultivation.meditationInsightBaseline +
        std::max(0.0, insight) / balance_.cultivation.meditationInsightDivisor);
    const double divineSenseMultiplier = std::max(0.05,
        balance_.cultivation.meditationDivineSenseBaseline +
        std::max(0.0, divineSense) / balance_.cultivation.meditationDivineSenseDivisor);
    const double talentMultiplier = cultivationTalentMultiplier(state);
    const double capacityMultiplier = activeMethodMultiplier(balance_, state, "qi_capacity") * talentMultiplier;
    const double recoveryMultiplier = activeMethodMultiplier(balance_, state, "qi_recovery") * talentMultiplier;
    const double realmGrowthMultiplier = currentQiGrowthMultiplier(state);
    const double legacyMultiplier = 1.0 + character.legacyCount *
        balance_.cultivation.legacyCultivationBonusPerAscension;
    // Method combination: cultivating a method while its complementary method
    // is also learned harmonizes the cycle.
    double combinationMultiplier = 1.0;
    {
        const auto& methods = character.cultivation.methods;
        const auto active = std::find_if(methods.begin(), methods.end(),
            [](const core::CultivationMethodState& entry) {
                return entry.activelyCultivated;
            });
        if (active != methods.end()) {
            if (const auto* definition = data_.method(active->id)) {
                for (const auto& other : methods) {
                    if (other.id == active->id) continue;
                    if (std::find(definition->complementaryMethodIds.begin(),
                            definition->complementaryMethodIds.end(), other.id) ==
                        definition->complementaryMethodIds.end()) continue;
                    combinationMultiplier *= balance_.cultivation.methodCombinationMultiplier;
                }
            }
        }
    }

    // Cultivation capacity grows from root quality, spiritual essence, body
    // foundation, comprehension, and the active method. Capacity is applied
    // before Qi intake so meditating at full capacity still visibly deepens the
    // Dantian. The current major realm's growth multiplier scales both gains.
    const double elemental = std::max(0.0, elementalFactor);
    const double meridian = meridianMultiplier(character);
    const double currentEffectiveMaximum = resolvedBaseMaximumQi(character) * meridian;
    result.maximumQiGained = std::max(0.0, hours *
        balance_.cultivation.maximumQiGrowthBasePerHour * gradeMultiplier *
        rootMultiplier * essenceMultiplier * constitutionMultiplier *
        insightMultiplier * capacityMultiplier * realmGrowthMultiplier *
        combinationMultiplier * legacyMultiplier) * elemental * meridian;

    result.qiPotential = hours *
        (balance_.cultivation.meditationBaseRate + ambientQiDensity * balance_.cultivation.meditationAmbientScale) *
        gradeMultiplier * rootMultiplier * controlMultiplier * essenceMultiplier *
        divineSenseMultiplier * recoveryMultiplier * realmGrowthMultiplier *
        combinationMultiplier * legacyMultiplier * elemental * meridian;
    const double newMaximumQi = currentEffectiveMaximum + result.maximumQiGained;
    const double capacityRoom = std::max(0.0, newMaximumQi - state.currentQi);
    result.qiGained = std::min(capacityRoom, result.qiPotential);
    result.success = true;
    result.message = "Meditation completed; current Qi and cultivation capacity advanced.";
    return result;
}

terra::core::CultivationResult CultivationEngine::meditate(terra::core::Character& character,
                                                            terra::core::CultivationState& state,
                                                            double hours, double ambientQiDensity,
                                                            double elementalFactor) {
    refreshEffectiveMaximumQi(character);
    auto result = estimateMeditation(character, state, hours, ambientQiDensity, elementalFactor);
    if (!result.success) return result;

    awardMethodExperience(character, hours * balance_.cultivation.methodXpPerMeditationHour);
    if (const auto* active = activeMethod(state)) {
        if (active->compatibilityTier == 1) {
            character.needs.mentalFatigue =
                std::max(0.0, character.needs.mentalFatigue - 1.0 * hours);
            result.message += " The method strains the meridians.";
        } else if (active->compatibilityTier == 0 &&
                   std::bernoulli_distribution(std::min(1.0,
                       balance_.cultivation.mismatchBacklashChancePerHour * hours))(rngRef())) {
            core::Injury backlash;
            backlash.id = "method_backlash";
            backlash.type = "method_backlash";
            backlash.anatomyNode = "meridians";
            backlash.severity = core::InjurySeverity::Minor;
            backlash.healingHoursRemaining = balance_.injury.minorHealingHours;
            backlash.totalHealingHours = balance_.injury.minorHealingHours;
            backlash.description = "Qi backlash from an incompatible method.";
            character.injuries.push_back(std::move(backlash));
            result.message += " The method is incompatible; Qi backlash injures you!";
        }
    }
    const double meridianAtGain = meridianMultiplier(character);
    if (meridianAtGain > 1.0e-9)
        state.baseMaximumQi += result.maximumQiGained / meridianAtGain;
    refreshEffectiveMaximumQi(character, false);
    state.currentQi = std::clamp(state.currentQi + result.qiGained, 0.0, state.maximumQi);

    const double essence = attribute(character, "spiritual_essence");
    const double dailyProgress = hours / 24.0 * balance_.cultivation.passiveQiExperiencePerDay *
        (balance_.cultivation.passiveEssenceBaseline + std::max(0.0, essence) / balance_.cultivation.passiveEssenceDivisor);
    state.qiExperience += dailyProgress;
    awardMeridianQuality(character, hours *
        (activeMethod(state) != nullptr ? 0.002 : 0.00025), data_);
    state.qiRecoveryPerDay = calculateQiRecoveryPerDay(character);
    state.currentQi = std::min(state.currentQi, state.maximumQi);
    return result;
}

double CultivationEngine::calculateQiRecoveryPerDay(const terra::core::Character& character) const {
    const double root = std::max(0.0, character.spiritualRoot.currentValue);
    const double qiControl = std::max(0.0, attribute(character, "qi_control"));
    const auto* grade = data_.grade(character.spiritualRoot.grade);
    const double gradePotential = grade ? grade->growthMultiplier : 1.0;
    const double rootPotential = gradePotential *
        (balance_.cultivation.qiRecoveryRootBase + root * balance_.cultivation.qiRecoveryRootValueScale);
    const double control = balance_.cultivation.qiRecoveryControlBaseline +
        qiControl / std::max(0.001, balance_.cultivation.qiRecoveryControlDivisor);
    const double profileFactor = balance_.cultivation.qiRecoveryProfileBaseline +
        std::clamp(character.cultivation.qiRecoveryValue, 0.0, 10.0) /
            std::max(0.001, balance_.cultivation.qiRecoveryProfileDivisor);
    return rootPotential * control * profileFactor *
        activeMethodMultiplier(balance_, character.cultivation, "qi_recovery") *
        cultivationTalentMultiplier(character.cultivation) *
        currentQiGrowthMultiplier(character.cultivation) *
        meridianMultiplier(character);
}

double CultivationEngine::restoreQi(terra::core::Character& character, double elapsedHours, bool inCombat) {
    if (!std::isfinite(elapsedHours) || elapsedHours <= 0.0) return 0.0;
    auto& cultivation = character.cultivation;
    refreshEffectiveMaximumQi(character);
    cultivation.qiRecoveryPerDay = calculateQiRecoveryPerDay(character);
    const double multiplier = inCombat ? balance_.cultivation.combatRecoveryFactor : 1.0;
    const double amount = cultivation.qiRecoveryPerDay * (elapsedHours / 24.0) * multiplier;
    const double before = cultivation.currentQi;
    cultivation.currentQi = std::clamp(before + amount, 0.0, cultivation.maximumQi);
    return cultivation.currentQi - before;
}

double CultivationEngine::nextBreakthroughCost(const terra::core::CultivationState& state) const {
    std::string destinationRealmId;
    const auto* destination = nextStage(state, &destinationRealmId);
    if (!destination) return 0.0;
    const double anchor = state.lastBreakthroughQiCost > 0.0
        ? state.lastBreakthroughQiCost
        : std::max(0.0, balance_.cultivation.startingBreakthroughQiCost);
    double multiplier = 1.0;
    if (destinationRealmId == state.realmId) {
        multiplier = destination->breakthroughCostMultiplier;
    } else if (const auto* destinationRealm = realmFor(destinationRealmId)) {
        multiplier = destinationRealm->majorBreakthroughCostMultiplier;
    } else {
        multiplier = 1.0;
    }
    const double cost = std::max(destination->breakthroughQiCost,
        anchor * std::max(0.0, multiplier));
    return std::min(cost, balance_.cultivation.maximumBreakthroughQiCost);
}

double CultivationEngine::currentQiGrowthMultiplier(const terra::core::CultivationState& state) const {
    const auto* realm = realmFor(state.realmId);
    return realm ? std::max(0.0, realm->qiGrowthMultiplier) : 1.0;
}

double CultivationEngine::nextQiGrowthMultiplier(const terra::core::CultivationState& state) const {
    std::string destinationRealmId;
    const auto* destination = nextStage(state, &destinationRealmId);
    if (!destination) return currentQiGrowthMultiplier(state);
    if (destinationRealmId == state.realmId) return currentQiGrowthMultiplier(state);
    const auto* destinationRealm = realmFor(destinationRealmId);
    return destinationRealm ? std::max(0.0, destinationRealm->qiGrowthMultiplier) : 1.0;
}

double CultivationEngine::nextCoreAttributeMultiplier(const terra::core::CultivationState& state) const {
    std::string destinationRealmId;
    const auto* destination = nextStage(state, &destinationRealmId);
    if (!destination || destinationRealmId == state.realmId) return 1.0;
    const auto* destinationRealm = realmFor(destinationRealmId);
    return destinationRealm ? std::max(0.0, destinationRealm->coreAttributeMultiplier) : 1.0;
}

double CultivationEngine::effectiveBreakthroughDifficulty(const terra::core::CultivationState& state) const {
    const auto* destination = nextStage(state);
    if (!destination) return 0.0;
    const double difficulty = destination->breakthroughDifficulty + state.breakthroughDifficulty -
        state.pendingBreakthroughReduction;
    return std::clamp(difficulty, 0.0, 100.0);
}

double CultivationEngine::breakthroughChance(const terra::core::Character& character,
                                             const terra::core::CultivationState& state) const {
    const auto* destination = nextStage(state);
    if (!destination) return 0.0;
    const double difficulty = effectiveBreakthroughDifficulty(state);
    if (difficulty >= 100.0) return 0.0;
    if (difficulty <= 0.0) return 1.0;
    const double curve = std::pow(std::max(0.0, 1.0 - difficulty / 100.0),
        balance_.cultivation.breakthroughDifficultyExponent);
    const double insight = attribute(character, "insight");
    const double root = character.spiritualRoot.currentValue;
    const double talent = activeMethodTalent(state);
    const double method = (talent > 0.0 ? talent : 1.0) *
        activeMethodMultiplier(balance_, state, "breakthrough");
    const double lawFactor = std::clamp(0.75 + lawComprehensionScore(character), 0.5, 2.0);
    const double chance = destination->baseSuccessChance * curve *
        (balance_.cultivation.breakthroughInsightBaseline +
         insight / balance_.cultivation.breakthroughInsightDivisor) *
        (balance_.cultivation.breakthroughRootBaseline +
         root / balance_.cultivation.breakthroughRootDivisor) * method * lawFactor;
    return std::clamp(chance, 0.0, 1.0);
}

double CultivationEngine::lawComprehensionScore(const terra::core::Character& character) const {
    double comprehensionTotal = 0.0;
    for (const auto& [elementId, affinity] : character.affinities) {
        (void)elementId;
        comprehensionTotal += std::max(0.0, affinity.comprehension);
    }
    const double averageComprehension = character.affinities.empty() ? 1.0
        : comprehensionTotal / static_cast<double>(character.affinities.size());
    double lawTotal = 0.0;
    for (const auto& [lawId, value] : character.lawComprehension) {
        (void)lawId;
        lawTotal += std::max(0.0, value);
    }
    const double averageLaw = character.lawComprehension.empty() ? 0.0
        : lawTotal / static_cast<double>(character.lawComprehension.size());
    return (attribute(character, "insight") + attribute(character, "divine_sense")) /
            (2.0 * std::max(0.001, balance_.cultivation.lawComprehensionDivisor)) +
        averageComprehension / std::max(0.001, balance_.cultivation.lawComprehensionDivisor) +
        averageLaw / 100.0;
}

double CultivationEngine::effectiveQiThreshold(const terra::core::Character& character,
                                               const registry::RealmStageDefinition& stage) const {
    double comprehensionTotal = 0.0;
    for (const auto& [elementId, affinity] : character.affinities) {
        (void)elementId;
        comprehensionTotal += std::max(0.0, affinity.comprehension);
    }
    const double averageComprehension = character.affinities.empty() ? 1.0
        : comprehensionTotal / static_cast<double>(character.affinities.size());
    const double rootFactor = std::clamp(
        1.0 - data_.gradeRank(character.spiritualRoot.grade) *
            balance_.cultivation.breakthroughThresholdRootGradeScale, 0.5, 1.5);
    const double talent = activeMethodTalent(character.cultivation);
    const double talentFactor = 1.0 /
        (1.0 + std::max(0.0, talent) / balance_.cultivation.breakthroughThresholdTalentDivisor);
    const double comprehensionFactor = 1.0 /
        (1.0 + averageComprehension / balance_.cultivation.breakthroughThresholdComprehensionDivisor);
    return std::max(0.0, stage.qiThreshold * rootFactor * talentFactor * comprehensionFactor);
}

terra::core::CultivationResult CultivationEngine::completeBreakthrough(
        terra::core::Character& character, terra::core::CultivationState& state,
        const std::string& destinationRealmId, int destinationStageIndex, double cost,
        const std::string& aidText, double bonusFactor) {
    terra::core::CultivationResult result;
    const auto* destinationRealm = realmFor(destinationRealmId);
    if (!destinationRealm || destinationStageIndex < 0 ||
        static_cast<std::size_t>(destinationStageIndex) >= destinationRealm->stages.size()) {
        result.message = "That breakthrough destination no longer exists.";
        return result;
    }
    const auto& destination = destinationRealm->stages[static_cast<std::size_t>(destinationStageIndex)];
    const std::string previousRealmId = state.realmId;
    refreshEffectiveMaximumQi(character);
    const double oldMaximumQi = state.maximumQi;
    state.realmId = destinationRealmId;
    state.realmStage = destinationStageIndex;
    for (std::size_t i = 0; i < data_.realms().size(); ++i)
        if (data_.realms()[i].id == destinationRealmId)
            state.realmRank = static_cast<int>(i);
    {
        const double wantedEffective = std::max(state.maximumQi,
            effectiveQiThreshold(character, destination) * std::max(0.0, bonusFactor));
        const double meridian = std::max(meridianMultiplier(character), 1.0e-9);
        state.baseMaximumQi = std::max(0.0, wantedEffective) / meridian;
        refreshEffectiveMaximumQi(character, false);
    }
    state.lastBreakthroughQiCost = cost;
    state.breakthroughDifficulty = 0.0;
    state.breakthroughEncounterPhase = 0;
    state.breakthroughEncounterRealmId.clear();
    state.breakthroughEncounterStageId.clear();
    state.breakthroughEncounterCost = 0.0;
    result.success = true;
    result.maximumQiGained = state.maximumQi - oldMaximumQi;

    const bool major = destinationRealmId != previousRealmId;
    if (major) {
        for (const auto& element : data_.elements()) {
            if (element.category != "elemental_law" && element.category != "supreme_edict")
                continue;
            double& track = character.lawComprehension[element.id];
            track = std::min(100.0,
                track + balance_.cultivation.lawComprehensionPerTribulation);
        }
    }
    const double appliedQiGrowthMultiplier = currentQiGrowthMultiplier(state);
    const double appliedCoreAttributeMultiplier =
        major ? std::max(0.0, destinationRealm->coreAttributeMultiplier) : 1.0;
    if (major) {
        bool partsScaled = false;
        for (auto& [attributeId, attributeState] : character.attributes) {
            const bool physical = attributeId == "strength" ||
                attributeId == "dexterity" || attributeId == "constitution" ||
                attributeId == "physical_stamina";
            if (physical && !character.anatomy.nodes.empty()) {
                // Scale part outputs/health once instead; the stored global
                // is a presentation mean refreshed below.
                if (!partsScaled) {
                    partsScaled = true;
                    for (auto& [nodeId, node] : character.anatomy.nodes) {
                        (void)nodeId;
                        if (node.soulNode) {
                            if (node.soulOutput > 0.0)
                                node.soulOutput *= appliedCoreAttributeMultiplier;
                            continue;
                        }
                        if (!node.healthPool) continue;
                        if (!node.secondary && !node.bloodNode) {
                            if (node.strengthOutput <= 0.0)
                                node.strengthOutput = attributeState.value;
                            if (node.dexterityOutput <= 0.0)
                                node.dexterityOutput = attributeState.value;
                        }
                        if (!node.bloodNode) {
                            node.strengthOutput *= appliedCoreAttributeMultiplier;
                            node.dexterityOutput *= appliedCoreAttributeMultiplier;
                        }
                        if (node.visualOutput > 0.0)
                            node.visualOutput *= appliedCoreAttributeMultiplier;
                        if (node.auditoryOutput > 0.0)
                            node.auditoryOutput *= appliedCoreAttributeMultiplier;
                        const double growth = node.healthGrowthRate >= 0.0
                            ? node.healthGrowthRate : 0.004;
                        if (growth > 0.0)
                            node.healthTraining =
                                ((1.0 + node.healthTraining * growth) *
                                     appliedCoreAttributeMultiplier -
                                 1.0) /
                                 growth;
                    }
                    recomputePartMaxima(character);
                }
                continue;
            }
            attributeState.value *= appliedCoreAttributeMultiplier;
        }
        refreshPresentationAttributes(character);
        for (auto& [methodId, values] : character.cultivationMethodAttributeValues) {
            (void)methodId;
            for (auto& [attributeId, value] : values) {
                (void)attributeId;
                value *= appliedCoreAttributeMultiplier;
            }
        }
    }
    double lifespanMultiplier = 1.0;
    const double totalAttributeGain = major ? destination.majorAttributeGain : destination.smallAttributeGain;
    std::string activeMethodId;
    const auto activeMethodState = std::find_if(state.methods.begin(), state.methods.end(),
        [](const auto& methodState) { return methodState.activelyCultivated; });
    if (activeMethodState != state.methods.end()) {
        activeMethodId = activeMethodState->id;
        lifespanMultiplier = std::max(0.0, activeMethodState->lifespanMultiplier);
    }
    for (auto& [attributeId, attributeState] : character.attributes) {
        double multiplier = 1.0;
        if (activeMethodState != state.methods.end()) {
            const auto configured = activeMethodState->attributeGrowthMultipliers.find(attributeId);
            if (configured != activeMethodState->attributeGrowthMultipliers.end())
                multiplier = std::max(0.0, configured->second);
        }
        const double adjustedGain = totalAttributeGain * multiplier;
        if ((attributeId == "strength" || attributeId == "dexterity" ||
             attributeId == "constitution" || attributeId == "physical_stamina") &&
            !character.anatomy.nodes.empty()) {
            // Physical breakthrough gains distribute to parts (even split;
            // stage baseAttributeShare is folded into adjustedGain's caller
            // share below via the method-value split being skipped).
            awardPhysicalValue(character, attributeId,
                               adjustedGain * destination.baseAttributeShare, {}, data_);
            continue;
        }
        const double baseGain = adjustedGain * destination.baseAttributeShare;
        attributeState.value += baseGain;
        if (!activeMethodId.empty())
            character.cultivationMethodAttributeValues[activeMethodId][attributeId] += adjustedGain - baseGain;
    }
    const double lifespanGain = (major ? balance_.cultivation.lifespanGainMajorRealm
                                       : balance_.cultivation.lifespanGainMinorStage) *
        lifespanMultiplier;
    const long long lifespanYears = std::llround(lifespanGain);
    if (lifespanYears > 0) {
        character.maximumLifespan += static_cast<int>(lifespanYears);
        character.lifespanYears += static_cast<int>(lifespanYears);
    }
    awardMethodExperience(character, balance_.cultivation.methodXpPerBreakthrough);
    result.message = "Breakthrough succeeded; spent " + formatQuantity(cost) + " Qi" + aidText + ". ";
    if (major) {
        result.message += "Realm multipliers applied: Qi growth x" +
            formatQuantity(appliedQiGrowthMultiplier) + ", core attributes x" +
            formatQuantity(appliedCoreAttributeMultiplier) + ".";
    } else {
        result.message += "Qi growth multiplier retained at x" +
            formatQuantity(appliedQiGrowthMultiplier) +
            "; core attributes unchanged (x1.00).";
    }
    if (lifespanYears > 0)
        result.message += " Lifespan +" + std::to_string(lifespanYears) + " years.";
    state.qiRecoveryPerDay = calculateQiRecoveryPerDay(character);
    return result;
}

terra::core::CultivationResult CultivationEngine::advanceBreakthroughEncounter(
        terra::core::Character& character, terra::core::CultivationState& state,
        const std::string& choice) {
    terra::core::CultivationResult result;
    if (state.breakthroughEncounterPhase <= 0) {
        result.message = "No major breakthrough tribulation is under way.";
        return result;
    }
    const auto* destinationRealm = realmFor(state.breakthroughEncounterRealmId);
    int destinationStageIndex = -1;
    if (destinationRealm) {
        for (std::size_t i = 0; i < destinationRealm->stages.size(); ++i)
            if (destinationRealm->stages[i].id == state.breakthroughEncounterStageId)
                destinationStageIndex = static_cast<int>(i);
    }
    if (!destinationRealm || destinationStageIndex < 0) {
        state.breakthroughEncounterPhase = 0;
        result.message = "The tribulation dissipates; its target is gone.";
        return result;
    }
    const double cost = state.breakthroughEncounterCost;
    if (choice == "withdraw") {
        state.currentQi = std::min(state.maximumQi, state.currentQi + cost * 0.5);
        state.breakthroughDifficulty = std::clamp(state.breakthroughDifficulty +
            balance_.cultivation.failedBreakthroughDifficultyIncrease * 0.5, 0.0, 100.0);
        state.breakthroughEncounterPhase = 0;
        state.breakthroughEncounterRealmId.clear();
        state.breakthroughEncounterStageId.clear();
        state.breakthroughEncounterCost = 0.0;
        result.message = "You withdraw from the tribulation; half the Qi returns, "
            "but the way is harder now.";
        return result;
    }
    const char* attributeId = state.breakthroughEncounterPhase == 1 ? "qi_control" :
        state.breakthroughEncounterPhase == 2 ? "divine_sense" : "insight";
    const char* phaseName = state.breakthroughEncounterPhase == 1 ? "Dantian stability" :
        state.breakthroughEncounterPhase == 2 ? "Soul baptism" : "Heart demon";
    const double modifier = choice == "push" ? -0.15 : choice == "cautious" ? 0.10 : 0.0;
    const double chance = std::clamp(
        0.55 + (attribute(character, attributeId) - 5.0) * 0.05 + modifier, 0.05, 0.95);
    if (!std::bernoulli_distribution(chance)(rngRef())) {
        // Failing the heart-demon trial invites a curse that only rare
        // Heavenly Medicine can cleanse.
        if (state.breakthroughEncounterPhase == 3) {
            const bool alreadyCursed = std::any_of(character.ailments.begin(),
                character.ailments.end(), [](const core::Ailment& ailment) {
                    return ailment.kind == "curse" &&
                        ailment.source == "heart_demon";
                });
            if (!alreadyCursed) {
                core::Ailment curse;
                curse.id = "ailment_curse_" +
                    std::to_string(character.ailments.size() + 1);
                curse.kind = "curse";
                curse.severity = core::InjurySeverity::Severe;
                curse.hoursRemaining = -1.0;
                curse.totalHours = -1.0;
                curse.source = "heart_demon";
                curse.cureTag = "heavenly_medicine";
                curse.description =
                    "A heart-demon curse gnaws at the Dantian; only Heavenly Medicine can cleanse it.";
                character.ailments.push_back(std::move(curse));
            }
        }
        refreshEffectiveMaximumQi(character);
        setEffectiveMaximumQi(character, std::max(1.0, state.maximumQi -
            cost * balance_.cultivation.failedBreakthroughMaxQiLossFraction));
        state.currentQi = std::min(state.currentQi, state.maximumQi);
        state.breakthroughDifficulty = std::clamp(state.breakthroughDifficulty +
            balance_.cultivation.failedBreakthroughDifficultyIncrease, 0.0, 100.0);
        state.breakthroughEncounterPhase = 0;
        state.breakthroughEncounterRealmId.clear();
        state.breakthroughEncounterStageId.clear();
        state.breakthroughEncounterCost = 0.0;
        result.message = std::string("The ") + phaseName +
            " overwhelms you; the breakthrough fails and maximum Qi is damaged.";
        if (checkRealmRegression(character))
            result.message += " Your realm regresses.";
        if (std::any_of(character.ailments.begin(), character.ailments.end(),
                [](const core::Ailment& ailment) {
                    return ailment.kind == "curse" && ailment.source == "heart_demon";
                }))
            result.message += " A curse settles over your heart.";
        return result;
    }
    // Enduring a tribulation phase deepens law comprehension.
    for (const auto& element : data_.elements()) {
        if (element.category != "elemental_law" && element.category != "supreme_edict")
            continue;
        double& track = character.lawComprehension[element.id];
        track = std::min(100.0, track + balance_.cultivation.lawComprehensionPerTribulation);
    }
    ++state.breakthroughEncounterPhase;
    if (state.breakthroughEncounterPhase > 3) {
        const double bonus = choice == "push" ? 1.10 : 1.0;
        result = completeBreakthrough(character, state, state.breakthroughEncounterRealmId,
            destinationStageIndex, cost, "", bonus);
        return result;
    }
    const char* nextPhase = state.breakthroughEncounterPhase == 2 ? "Soul baptism" : "Heart demon";
    result.success = true;
    result.message = std::string("You endure ") + phaseName +
        ". The tribulation deepens: " + nextPhase + " awaits.";
    return result;
}

bool CultivationEngine::checkRealmRegression(terra::core::Character& character) {
    auto& state = character.cultivation;
    struct Entry { const registry::RealmDefinition* realm; int stage; };
    std::vector<Entry> stages;
    for (const auto& realm : data_.realms())
        for (int i = 0; i < static_cast<int>(realm.stages.size()); ++i)
            stages.push_back({&realm, i});
    int current = -1;
    for (int i = 0; i < static_cast<int>(stages.size()); ++i)
        if (stages[static_cast<std::size_t>(i)].realm->id == state.realmId &&
            stages[static_cast<std::size_t>(i)].stage == state.realmStage)
            current = i;
    if (current <= 0) return false;
    int target = current;
    while (target > 0 &&
           character.cultivation.maximumQi + 1.0e-9 <
               effectiveQiThreshold(character,
                   stages[static_cast<std::size_t>(target)].realm->stages[
                       static_cast<std::size_t>(stages[static_cast<std::size_t>(target)].stage)]))
        --target;
    if (target == current) return false;
    state.realmId = stages[static_cast<std::size_t>(target)].realm->id;
    state.realmStage = stages[static_cast<std::size_t>(target)].stage;
    for (std::size_t i = 0; i < data_.realms().size(); ++i)
        if (data_.realms()[i].id == state.realmId)
            state.realmRank = static_cast<int>(i);
    state.pendingActionLockTurns = 2;
    state.qiRecoveryPerDay = calculateQiRecoveryPerDay(character);
    return true;
}

terra::core::CultivationResult CultivationEngine::attemptBreakthrough(terra::core::Character& character,
                                                                      terra::core::CultivationState& state) {
    terra::core::CultivationResult result;
    std::string destinationRealmId;
    int destinationStageIndex = 0;
    const auto* destination = nextStage(state, &destinationRealmId, &destinationStageIndex);
    if (!destination) {
        result.message = "You have reached the final configured cultivation stage.";
        return result;
    }
    if (destination->requiresSpiritualRoot && character.spiritualRoot.currentValue <= 0.0) {
        result.message = "This realm requires a Spiritual Root.";
        return result;
    }
    // Transcendent realms demand Law/Edict comprehension (Phase E).
    if (const auto* destinationRealm = realmFor(destinationRealmId)) {
        for (const auto& [lawId, required] : destinationRealm->lawRequirements) {
            const auto track = character.lawComprehension.find(lawId);
            const double have = track == character.lawComprehension.end() ? 0.0 : track->second;
            if (have + 1.0e-9 < required) {
                const auto* element = data_.element(lawId);
                result.message = "This realm requires " +
                    std::to_string(static_cast<int>(required)) + " comprehension of the " +
                    (element ? element->name : lawId) + " law (currently " +
                    std::to_string(static_cast<int>(have)) + ").";
                return result;
            }
        }
        // Spatial Tempering additionally demands five-element harmonization.
        if (destinationRealmId == "spatial_tempering") {
            for (const char* elementId : {"earth", "water", "fire", "metal", "wood"}) {
                const auto affinity = character.affinities.find(elementId);
                const double value = affinity == character.affinities.end()
                    ? 0.0 : affinity->second.currentValue;
                if (value + 1.0e-9 < balance_.cultivation.harmonizationMinimumAffinity) {
                    result.message = std::string("Spatial Tempering requires harmonized "
                        "five elements; your ") + elementId +
                        " affinity is too weak.";
                    return result;
                }
            }
        }
    }
    const double cost = nextBreakthroughCost(state);
    if (state.currentQi < cost) {
        result.message = "Not enough current Qi to attempt this breakthrough.";
        return result;
    }
    if (state.breakthroughEncounterPhase > 0) {
        result.message = "You are already facing a major breakthrough tribulation.";
        return result;
    }
    const bool majorEntry = destinationRealmId != state.realmId;
    if (majorEntry && effectiveBreakthroughDifficulty(state) > 0.0) {
        const bool consumedAid = state.pendingBreakthroughReduction > 0.0;
        state.currentQi -= cost;
        state.pendingBreakthroughReduction = 0.0;
        state.lastBreakthroughQiCost = cost;
        state.breakthroughEncounterPhase = 1;
        state.breakthroughEncounterRealmId = destinationRealmId;
        state.breakthroughEncounterStageId = destination->id;
        state.breakthroughEncounterCost = cost;
        awardMethodExperience(character, balance_.cultivation.methodXpPerBreakthrough);
        result.message = "A major breakthrough tribulation begins: Dantian stability" +
            std::string(consumedAid ? "; breakthrough aids consumed" : "") +
            ". Choose how to face each trial on the Cultivation screen.";
        return result;
    }
    const double chance = breakthroughChance(character, state);
    const bool consumedBreakthroughAid = state.pendingBreakthroughReduction > 0.0;
    state.currentQi -= cost;
    // Pending pill/treasure reduction is spent by this attempt, successful or not.
    state.pendingBreakthroughReduction = 0.0;
    const std::string costText = formatQuantity(cost);
    const std::string aidText = consumedBreakthroughAid
        ? "; consumed breakthrough aids"
        : "";

    std::bernoulli_distribution roll(chance);
    if (roll(rngRef())) {
        result = completeBreakthrough(character, state, destinationRealmId,
            destinationStageIndex, cost, aidText, 1.0);
    } else {
        refreshEffectiveMaximumQi(character);
        setEffectiveMaximumQi(character, std::max(1.0, state.maximumQi -
            cost * balance_.cultivation.failedBreakthroughMaxQiLossFraction));
        state.currentQi = std::min(state.currentQi, state.maximumQi);
        state.breakthroughDifficulty = std::clamp(state.breakthroughDifficulty +
            balance_.cultivation.failedBreakthroughDifficultyIncrease, 0.0, 100.0);
        result.message = "Breakthrough failed; spent " + costText + " Qi" + aidText +
            "; maximum Qi was damaged and breakthrough difficulty rose.";
        if (checkRealmRegression(character))
            result.message += " Your realm regresses.";
    }
    return result;
}

const terra::registry::RealmDefinition* CultivationEngine::realmFor(const std::string& realmId) const {
    const auto& realms = data_.realms();
    const auto found = std::find_if(realms.begin(), realms.end(),
        [&realmId](const auto& realm) { return realm.id == realmId; });
    return found == realms.end() ? nullptr : &*found;
}

const terra::registry::RealmDefinition* CultivationEngine::currentRealm(
    const terra::core::CultivationState& state) const {
    return realmFor(state.realmId);
}

const terra::registry::RealmStageDefinition* CultivationEngine::currentStage(
    const terra::core::CultivationState& state) const {
    const auto& realms = data_.realms();
    const auto realm = std::find_if(realms.begin(), realms.end(),
        [&state](const auto& entry) { return entry.id == state.realmId; });
    if (realm == realms.end() || state.realmStage < 0 ||
        static_cast<std::size_t>(state.realmStage) >= realm->stages.size()) return nullptr;
    return &realm->stages[static_cast<std::size_t>(state.realmStage)];
}

const terra::registry::RealmStageDefinition* CultivationEngine::nextStage(
    const terra::core::CultivationState& state, std::string* nextRealmId, int* nextStageIndex) const {
    const auto& realms = data_.realms();
    const auto realm = std::find_if(realms.begin(), realms.end(),
        [&state](const auto& entry) { return entry.id == state.realmId; });
    if (realm == realms.end()) return nullptr;
    if (static_cast<std::size_t>(state.realmStage + 1) < realm->stages.size()) {
        if (nextRealmId) *nextRealmId = realm->id;
        if (nextStageIndex) *nextStageIndex = state.realmStage + 1;
        return &realm->stages[static_cast<std::size_t>(state.realmStage + 1)];
    }
    const auto nextRealm = std::next(realm);
    if (nextRealm == realms.end() || nextRealm->stages.empty()) return nullptr;
    if (nextRealmId) *nextRealmId = nextRealm->id;
    if (nextStageIndex) *nextStageIndex = 0;
    return &nextRealm->stages.front();
}

double CultivationEngine::trainAttribute(terra::core::Character& character, const std::string& attributeId,
                                         double experience, double gradeGrowthMultiplier) const {
    return trainAttribute(character, attributeId, experience, gradeGrowthMultiplier, {});
}

double CultivationEngine::trainAttribute(
    terra::core::Character& character, const std::string& attributeId, double experience,
    double gradeGrowthMultiplier,
    const std::unordered_map<std::string, double>& bodyXpShares) const {
    if (experience <= 0.0 || gradeGrowthMultiplier <= 0.0) return 0.0;
    if (isAnatomyProgressionChannel(attributeId))
        return awardAnatomyChannelXp(character, attributeId, experience * gradeGrowthMultiplier, data_);
    const auto found = character.attributes.find(attributeId);
    if (found == character.attributes.end()) return 0.0;
    // Physical channels route to anatomy parts (explicit shares or even
    // split); global physical attributes are presentation means of parts.
    if ((attributeId == "strength" || attributeId == "dexterity" ||
         attributeId == "constitution" || attributeId == "physical_stamina") &&
        !character.anatomy.nodes.empty())
        return awardPhysicalXp(character, attributeId,
                               experience * gradeGrowthMultiplier, bodyXpShares, data_);
    auto& state = found->second;
    const double previousValue = state.value;
    const auto* grade = data_.grade(state.potentialGrade);
    const double usualMaximum = data_.averageHumanNumericValue() *
        (grade ? std::max(0.0, grade->maximumMultiplier) : 1.0);
    state.experience += experience * gradeGrowthMultiplier;
    while (true) {
        const double threshold = balance_.cultivation.attributeXpBasePerLevel +
            state.value * balance_.cultivation.attributeXpValueScale;
        if (threshold <= 0.0) break;
        double cost = threshold;
        if (state.value >= usualMaximum) {
            const double beyond = balance_.cultivation.beyondCeilingFactor;
            if (beyond <= 0.0) break;
            cost = threshold / beyond;
        }
        if (state.experience < cost) break;
        state.experience -= cost;
        state.value += 1.0;
    }
    return state.value - previousValue;
}

} // namespace terra::systems
