#include "BalanceConfig.h"

#include <fstream>
#include <nlohmann/json.hpp>
#include <stdexcept>

namespace terra::config {
namespace {
using json = nlohmann::json;

double read(const json& node, const char* key, double fallback) {
    if (!node.contains(key)) return fallback;
    return node.at(key).get<double>();
}

int readInt(const json& node, const char* key, int fallback) {
    if (!node.contains(key)) return fallback;
    return node.at(key).get<int>();
}

const json& section(const json& root, const char* key) {
    static const json empty = json::object();
    if (!root.contains(key) || !root.at(key).is_object()) return empty;
    return root.at(key);
}
}

bool BalanceConfig::load(const std::string& path, std::string& error) {
    try {
        std::ifstream input(path);
        if (!input) throw std::runtime_error("Unable to open balance config: " + path);
        json root;
        input >> root;
        if (root.value("schemaVersion", 0) != 1)
            throw std::runtime_error("Unsupported balance config schemaVersion");

        const auto& characterJson = section(root, "character");
        character.carryWeightPerStrength = read(characterJson, "carryWeightPerStrength", character.carryWeightPerStrength);
        character.speedDexterityWeight = read(characterJson, "speedDexterityWeight", character.speedDexterityWeight);
        character.speedStrengthWeight = read(characterJson, "speedStrengthWeight", character.speedStrengthWeight);
        character.speedConstitutionWeight = read(characterJson, "speedConstitutionWeight", character.speedConstitutionWeight);
        character.speedMinimumFactor = read(characterJson, "speedMinimumFactor", character.speedMinimumFactor);
        character.speedMaximumFactor = read(characterJson, "speedMaximumFactor", character.speedMaximumFactor);
        character.smallOutlierChance = read(characterJson, "smallOutlierChance", character.smallOutlierChance);
        character.bigOutlierChance = read(characterJson, "bigOutlierChance", character.bigOutlierChance);
        character.heavenlyOutlierChance = read(characterJson, "heavenlyOutlierChance", character.heavenlyOutlierChance);
        character.rerollLimit = readInt(characterJson, "rerollLimit", character.rerollLimit);
        character.startingMaximumQiMinimum = read(characterJson, "startingMaximumQiMinimum", character.startingMaximumQiMinimum);
        character.startingMaximumQiMaximum = read(characterJson, "startingMaximumQiMaximum", character.startingMaximumQiMaximum);
        character.parentGradeWeight = read(characterJson, "parentGradeWeight", character.parentGradeWeight);
        character.parentGradePenalty = read(characterJson, "parentGradePenalty", character.parentGradePenalty);
        character.traitSourceBias = read(characterJson, "traitSourceBias", character.traitSourceBias);
        character.skipGenerationChance = read(characterJson, "skipGenerationChance", character.skipGenerationChance);
        character.smallOutlierMultiplier = read(characterJson, "smallOutlierMultiplier", character.smallOutlierMultiplier);
        character.bigOutlierMultiplier = read(characterJson, "bigOutlierMultiplier", character.bigOutlierMultiplier);
        character.heavenlyOutlierMultiplier = read(characterJson, "heavenlyOutlierMultiplier", character.heavenlyOutlierMultiplier);
        character.spiritualRootValueMinimum = read(characterJson, "spiritualRootValueMinimum", character.spiritualRootValueMinimum);
        character.spiritualRootValueMaximum = read(characterJson, "spiritualRootValueMaximum", character.spiritualRootValueMaximum);
        character.cultivationStartAge = readInt(characterJson, "cultivationStartAge", character.cultivationStartAge);
        character.workStartAge = readInt(characterJson, "workStartAge", character.workStartAge);
        character.marriageAge = readInt(characterJson, "marriageAge", character.marriageAge);
        character.adultAge = readInt(characterJson, "adultAge", character.adultAge);
        character.elderAge = readInt(characterJson, "elderAge", character.elderAge);

        const auto& cultivationJson = section(root, "cultivation");
        cultivation.meditationBaseRate = read(cultivationJson, "meditationBaseRate", cultivation.meditationBaseRate);
        cultivation.meditationAmbientScale = read(cultivationJson, "meditationAmbientScale", cultivation.meditationAmbientScale);
        cultivation.meditationRootBaseline = read(cultivationJson, "meditationRootBaseline", cultivation.meditationRootBaseline);
        cultivation.meditationRootDivisor = read(cultivationJson, "meditationRootDivisor", cultivation.meditationRootDivisor);
        cultivation.meditationControlBaseline = read(cultivationJson, "meditationControlBaseline", cultivation.meditationControlBaseline);
        cultivation.meditationControlDivisor = read(cultivationJson, "meditationControlDivisor", cultivation.meditationControlDivisor);
        cultivation.meditationEssenceBaseline = read(cultivationJson, "meditationEssenceBaseline", cultivation.meditationEssenceBaseline);
        cultivation.meditationEssenceDivisor = read(cultivationJson, "meditationEssenceDivisor", cultivation.meditationEssenceDivisor);
        cultivation.meditationInsightBaseline = read(cultivationJson, "meditationInsightBaseline", cultivation.meditationInsightBaseline);
        cultivation.meditationInsightDivisor = read(cultivationJson, "meditationInsightDivisor", cultivation.meditationInsightDivisor);
        cultivation.meditationDivineSenseBaseline = read(cultivationJson, "meditationDivineSenseBaseline", cultivation.meditationDivineSenseBaseline);
        cultivation.meditationDivineSenseDivisor = read(cultivationJson, "meditationDivineSenseDivisor", cultivation.meditationDivineSenseDivisor);
        cultivation.maximumQiGrowthBasePerHour = read(cultivationJson, "maximumQiGrowthBasePerHour", cultivation.maximumQiGrowthBasePerHour);
        cultivation.maximumQiGrowthConstitutionBaseline = read(cultivationJson, "maximumQiGrowthConstitutionBaseline", cultivation.maximumQiGrowthConstitutionBaseline);
        cultivation.maximumQiGrowthConstitutionDivisor = read(cultivationJson, "maximumQiGrowthConstitutionDivisor", cultivation.maximumQiGrowthConstitutionDivisor);
        cultivation.passiveQiExperiencePerDay = read(cultivationJson, "passiveQiExperiencePerDay", cultivation.passiveQiExperiencePerDay);
        cultivation.passiveEssenceBaseline = read(cultivationJson, "passiveEssenceBaseline", cultivation.passiveEssenceBaseline);
        cultivation.passiveEssenceDivisor = read(cultivationJson, "passiveEssenceDivisor", cultivation.passiveEssenceDivisor);
        cultivation.qiRecoveryRootBase = read(cultivationJson, "qiRecoveryRootBase", cultivation.qiRecoveryRootBase);
        cultivation.qiRecoveryRootValueScale = read(cultivationJson, "qiRecoveryRootValueScale", cultivation.qiRecoveryRootValueScale);
        cultivation.qiRecoveryProfileBaseline = read(cultivationJson, "qiRecoveryProfileBaseline", cultivation.qiRecoveryProfileBaseline);
        cultivation.qiRecoveryProfileDivisor = read(cultivationJson, "qiRecoveryProfileDivisor", cultivation.qiRecoveryProfileDivisor);
        cultivation.qiRecoveryProfileXpPerDay = read(cultivationJson, "qiRecoveryProfileXpPerDay", cultivation.qiRecoveryProfileXpPerDay);
        cultivation.qiRecoveryControlBaseline = read(cultivationJson, "qiRecoveryControlBaseline", cultivation.qiRecoveryControlBaseline);
        cultivation.qiRecoveryControlDivisor = read(cultivationJson, "qiRecoveryControlDivisor", cultivation.qiRecoveryControlDivisor);
        cultivation.combatRecoveryFactor = read(cultivationJson, "combatRecoveryFactor", cultivation.combatRecoveryFactor);
        cultivation.breakthroughInsightBaseline = read(cultivationJson, "breakthroughInsightBaseline", cultivation.breakthroughInsightBaseline);
        cultivation.breakthroughInsightDivisor = read(cultivationJson, "breakthroughInsightDivisor", cultivation.breakthroughInsightDivisor);
        cultivation.breakthroughRootBaseline = read(cultivationJson, "breakthroughRootBaseline", cultivation.breakthroughRootBaseline);
        cultivation.breakthroughRootDivisor = read(cultivationJson, "breakthroughRootDivisor", cultivation.breakthroughRootDivisor);
        cultivation.breakthroughMinimumChance = read(cultivationJson, "breakthroughMinimumChance", cultivation.breakthroughMinimumChance);
        cultivation.breakthroughMaximumChance = read(cultivationJson, "breakthroughMaximumChance", cultivation.breakthroughMaximumChance);
        cultivation.failedBreakthroughMaxQiLossFraction = read(cultivationJson, "failedBreakthroughMaxQiLossFraction", cultivation.failedBreakthroughMaxQiLossFraction);
        cultivation.attributeXpBasePerLevel = read(cultivationJson, "attributeXpBasePerLevel", cultivation.attributeXpBasePerLevel);
        cultivation.attributeXpValueScale = read(cultivationJson, "attributeXpValueScale", cultivation.attributeXpValueScale);
        cultivation.combatTechniqueXpHoursPerUse = read(cultivationJson, "combatTechniqueXpHoursPerUse",
            cultivation.combatTechniqueXpHoursPerUse);
        cultivation.combatTechniqueXpAttributeHourCap = read(cultivationJson, "combatTechniqueXpAttributeHourCap",
            cultivation.combatTechniqueXpAttributeHourCap);
        cultivation.learningInsightBaseline = read(cultivationJson, "learningInsightBaseline",
            cultivation.learningInsightBaseline);
        cultivation.learningInsightDivisor = read(cultivationJson, "learningInsightDivisor",
            cultivation.learningInsightDivisor);
        cultivation.learningInsightThreshold = read(cultivationJson, "learningInsightThreshold",
            cultivation.learningInsightThreshold);
        cultivation.beyondCeilingFactor = read(cultivationJson, "beyondCeilingFactor",
            cultivation.beyondCeilingFactor);
        cultivation.methodXpPerMeditationHour = read(cultivationJson, "methodXpPerMeditationHour",
            cultivation.methodXpPerMeditationHour);
        cultivation.methodXpPerCombatUse = read(cultivationJson, "methodXpPerCombatUse",
            cultivation.methodXpPerCombatUse);
        cultivation.methodXpPerBreakthrough = read(cultivationJson, "methodXpPerBreakthrough",
            cultivation.methodXpPerBreakthrough);
        cultivation.methodLearnBaseXp = read(cultivationJson, "methodLearnBaseXp",
            cultivation.methodLearnBaseXp);
        cultivation.mismatchBacklashChancePerHour = read(cultivationJson,
            "mismatchBacklashChancePerHour", cultivation.mismatchBacklashChancePerHour);
        cultivation.methodRankInitiateXp = read(cultivationJson, "methodRankInitiateXp",
            cultivation.methodRankInitiateXp);
        cultivation.methodRankMasterXp = read(cultivationJson, "methodRankMasterXp",
            cultivation.methodRankMasterXp);
        cultivation.methodRankInitiateMultiplier = read(cultivationJson,
            "methodRankInitiateMultiplier", cultivation.methodRankInitiateMultiplier);
        cultivation.methodRankMasterMultiplier = read(cultivationJson,
            "methodRankMasterMultiplier", cultivation.methodRankMasterMultiplier);
        cultivation.methodIncompatibleMultiplier = read(cultivationJson,
            "methodIncompatibleMultiplier", cultivation.methodIncompatibleMultiplier);
        cultivation.methodStrainingMultiplier = read(cultivationJson,
            "methodStrainingMultiplier", cultivation.methodStrainingMultiplier);
        cultivation.methodCompatibleMultiplier = read(cultivationJson,
            "methodCompatibleMultiplier", cultivation.methodCompatibleMultiplier);
        cultivation.methodCombinationMultiplier = read(cultivationJson,
            "methodCombinationMultiplier", cultivation.methodCombinationMultiplier);
        cultivation.passiveMaxQiFractionPerDay = read(cultivationJson,
            "passiveMaxQiFractionPerDay", cultivation.passiveMaxQiFractionPerDay);
        cultivation.ambientElementalBonusPerLean = read(cultivationJson,
            "ambientElementalBonusPerLean", cultivation.ambientElementalBonusPerLean);
        cultivation.preferredMatchReference = read(cultivationJson,
            "preferredMatchReference", cultivation.preferredMatchReference);
        cultivation.preferredMismatchPenalty = read(cultivationJson,
            "preferredMismatchPenalty", cultivation.preferredMismatchPenalty);
        cultivation.opposedPenaltyPerLean = read(cultivationJson,
            "opposedPenaltyPerLean", cultivation.opposedPenaltyPerLean);
        if (cultivation.preferredMatchReference <= 0.0)
            throw std::runtime_error("preferredMatchReference must be positive");
        cultivation.breakthroughThresholdRootGradeScale = read(cultivationJson,
            "breakthroughThresholdRootGradeScale", cultivation.breakthroughThresholdRootGradeScale);
        cultivation.breakthroughThresholdTalentDivisor = read(cultivationJson,
            "breakthroughThresholdTalentDivisor", cultivation.breakthroughThresholdTalentDivisor);
        cultivation.breakthroughThresholdComprehensionDivisor = read(cultivationJson,
            "breakthroughThresholdComprehensionDivisor",
            cultivation.breakthroughThresholdComprehensionDivisor);
        cultivation.lawComprehensionDivisor = read(cultivationJson, "lawComprehensionDivisor",
            cultivation.lawComprehensionDivisor);
        cultivation.lawComprehensionGainPerHour = read(cultivationJson, "lawComprehensionGainPerHour",
            cultivation.lawComprehensionGainPerHour);
        cultivation.lawComprehensionPerTribulation = read(cultivationJson, "lawComprehensionPerTribulation",
            cultivation.lawComprehensionPerTribulation);
        cultivation.harmonizationMinimumAffinity = read(cultivationJson, "harmonizationMinimumAffinity",
            cultivation.harmonizationMinimumAffinity);
        cultivation.lifespanGainMinorStage = read(cultivationJson, "lifespanGainMinorStage",
            cultivation.lifespanGainMinorStage);
        cultivation.lifespanGainMajorRealm = read(cultivationJson, "lifespanGainMajorRealm",
            cultivation.lifespanGainMajorRealm);
        cultivation.legacyCultivationBonusPerAscension = read(cultivationJson,
            "legacyCultivationBonusPerAscension",
            cultivation.legacyCultivationBonusPerAscension);
        if (cultivationJson.contains("sourceQualities")) {
            cultivation.sourceQualities.clear();
            for (const auto& [quality, values] : cultivationJson.at("sourceQualities").items()) {
                if (!values.is_object())
                    throw std::runtime_error("Invalid source quality entry: " + quality);
                CultivationBalance::SourceQualityBalance entry;
                entry.learningMultiplier = values.value("learningMultiplier", 1.0);
                entry.flawChance = values.value("flawChance", 0.0);
                if (entry.learningMultiplier < 0.0 || entry.flawChance < 0.0 ||
                    entry.flawChance > 1.0)
                    throw std::runtime_error("Invalid source quality entry: " + quality);
                cultivation.sourceQualities[quality] = entry;
            }
        }
        cultivation.noActiveMethodCultivationMultiplier = read(cultivationJson, "noActiveMethodCultivationMultiplier",
            cultivation.noActiveMethodCultivationMultiplier);
        cultivation.startingBreakthroughQiCost = read(cultivationJson, "startingBreakthroughQiCost",
            cultivation.startingBreakthroughQiCost);
        cultivation.maximumBreakthroughQiCost = read(cultivationJson, "maximumBreakthroughQiCost",
            cultivation.maximumBreakthroughQiCost);
        cultivation.breakthroughDifficultyExponent = read(cultivationJson, "breakthroughDifficultyExponent",
            cultivation.breakthroughDifficultyExponent);
        cultivation.failedBreakthroughDifficultyIncrease = read(cultivationJson, "failedBreakthroughDifficultyIncrease",
            cultivation.failedBreakthroughDifficultyIncrease);
        cultivation.maximumPendingBreakthroughReduction = read(cultivationJson, "maximumPendingBreakthroughReduction",
            cultivation.maximumPendingBreakthroughReduction);
        if (cultivationJson.contains("methodTalentRanges")) {
            cultivation.methodTalentRanges.clear();
            for (const auto& [grade, range] : cultivationJson.at("methodTalentRanges").items()) {
                if (!range.is_array() || range.size() != 2)
                    throw std::runtime_error("Invalid method talent range for grade " + grade);
                const double minimum = range[0].get<double>();
                const double maximum = range[1].get<double>();
                if (minimum < 0.0 || maximum < minimum)
                    throw std::runtime_error("Invalid method talent range for grade " + grade);
                cultivation.methodTalentRanges[grade] = {minimum, maximum};
            }
        }

        const auto& needsJson = section(root, "needs");
        needs.hungerPerHour = read(needsJson, "hungerPerHour", needs.hungerPerHour);
        needs.hungerDebuffThreshold = read(needsJson, "hungerDebuffThreshold",
            needs.hungerDebuffThreshold);
        needs.hungerDebuffScale = read(needsJson, "hungerDebuffScale",
            needs.hungerDebuffScale);
        needs.hungerDebuffExponent = read(needsJson, "hungerDebuffExponent",
            needs.hungerDebuffExponent);
        needs.sleepDebtHoursPerAwakeHour = read(needsJson, "sleepDebtHoursPerAwakeHour",
            needs.sleepDebtHoursPerAwakeHour);
        needs.sleepDebtRecoveryHoursPerSleepHour = read(needsJson,
            "sleepDebtRecoveryHoursPerSleepHour", needs.sleepDebtRecoveryHoursPerSleepHour);
        needs.sleepResetConsecutiveHours = read(needsJson, "sleepResetConsecutiveHours",
            needs.sleepResetConsecutiveHours);
        needs.sleepDeprivationNapIntervalHours = read(needsJson,
            "sleepDeprivationNapIntervalHours", needs.sleepDeprivationNapIntervalHours);
        needs.sleepDeprivationNapChance = read(needsJson, "sleepDeprivationNapChance",
            needs.sleepDeprivationNapChance);
        needs.sleepDeprivationNapHours = read(needsJson, "sleepDeprivationNapHours",
            needs.sleepDeprivationNapHours);
        needs.passivePhysicalRecoveryPerHour = read(needsJson, "passivePhysicalRecoveryPerHour",
            needs.passivePhysicalRecoveryPerHour);
        needs.passiveMentalRecoveryPerHour = read(needsJson, "passiveMentalRecoveryPerHour",
            needs.passiveMentalRecoveryPerHour);
        needs.activityPhysicalCostPerHour = read(needsJson, "activityPhysicalCostPerHour",
            needs.activityPhysicalCostPerHour);
        needs.activityMentalCostPerHour = read(needsJson, "activityMentalCostPerHour",
            needs.activityMentalCostPerHour);
        needs.studyMentalCostPerHour = read(needsJson, "studyMentalCostPerHour",
            needs.studyMentalCostPerHour);
        needs.meditationMentalCostPerHour = read(needsJson, "meditationMentalCostPerHour",
            needs.meditationMentalCostPerHour);
        needs.sleepPhysicalRecoveryPerHour = read(needsJson, "sleepPhysicalRecoveryPerHour",
            needs.sleepPhysicalRecoveryPerHour);
        needs.sleepMentalRecoveryPerHour = read(needsJson, "sleepMentalRecoveryPerHour",
            needs.sleepMentalRecoveryPerHour);
        needs.fatigueDebuffThreshold = read(needsJson, "fatigueDebuffThreshold",
            needs.fatigueDebuffThreshold);
        needs.fatigueDebuffScale = read(needsJson, "fatigueDebuffScale", needs.fatigueDebuffScale);
        needs.fatigueDebuffExponent = read(needsJson, "fatigueDebuffExponent",
            needs.fatigueDebuffExponent);
        needs.sleepDebtDebuffScale = read(needsJson, "sleepDebtDebuffScale",
            needs.sleepDebtDebuffScale);
        needs.sleepDebtDebuffExponent = read(needsJson, "sleepDebtDebuffExponent",
            needs.sleepDebtDebuffExponent);
        needs.outdoorSleepRecoveryMultiplier = read(needsJson, "outdoorSleepRecoveryMultiplier",
            needs.outdoorSleepRecoveryMultiplier);
        needs.sleepDebtDefaultThresholdHours = read(needsJson, "sleepDebtDefaultThresholdHours",
            needs.sleepDebtDefaultThresholdHours);
        needs.staminaRecoveryPerHourFraction = read(needsJson, "staminaRecoveryPerHourFraction",
            needs.staminaRecoveryPerHourFraction);
        needs.forcedSleepHours = read(needsJson, "forcedSleepHours", needs.forcedSleepHours);
        needs.starvationMaxQiLossPerDay = read(needsJson, "starvationMaxQiLossPerDay",
            needs.starvationMaxQiLossPerDay);
        if (needsJson.contains("sleepDebtThresholdHours")) {
            needs.sleepDebtThresholdHours.clear();
            for (const auto& [realmId, values] : needsJson.at("sleepDebtThresholdHours").items()) {
                if (!values.is_array())
                    throw std::runtime_error("sleepDebtThresholdHours must be arrays: " + realmId);
                std::vector<double> thresholds;
                for (const auto& value : values) {
                    const double hours = value.get<double>();
                    if (hours < 0.0)
                        throw std::runtime_error("Invalid sleep debt threshold: " + realmId);
                    thresholds.push_back(hours);
                }
                needs.sleepDebtThresholdHours[realmId] = std::move(thresholds);
            }
        }
        if (needsJson.contains("realmNeedMultipliers")) {
            needs.realmNeedMultipliers.clear();
            for (const auto& [realmId, value] : needsJson.at("realmNeedMultipliers").items())
                needs.realmNeedMultipliers[realmId] = value.get<double>();
        }
        if (needsJson.contains("realmFatigueMultipliers")) {
            needs.realmFatigueMultipliers.clear();
            for (const auto& [realmId, value] : needsJson.at("realmFatigueMultipliers").items())
                needs.realmFatigueMultipliers[realmId] = value.get<double>();
        }
        needs.enduranceBaseHours = read(needsJson, "enduranceBaseHours", needs.enduranceBaseHours);
        needs.endurancePerPhysicalStamina = read(needsJson, "endurancePerPhysicalStamina",
            needs.endurancePerPhysicalStamina);
        needs.endurancePerConstitution = read(needsJson, "endurancePerConstitution",
            needs.endurancePerConstitution);
        needs.sleepDeprivationFatigueScale = read(needsJson, "sleepDeprivationFatigueScale",
            needs.sleepDeprivationFatigueScale);
        needs.sleepDeprivationFatigueExponent = read(needsJson, "sleepDeprivationFatigueExponent",
            needs.sleepDeprivationFatigueExponent);
        if (needsJson.contains("realmEnduranceMultipliers")) {
            needs.realmEnduranceMultipliers.clear();
            for (const auto& [realmId, value] : needsJson.at("realmEnduranceMultipliers").items())
                needs.realmEnduranceMultipliers[realmId] = value.get<double>();
        }
        if (needs.hungerPerHour < 0.0 || needs.sleepDebtHoursPerAwakeHour < 0.0 ||
            needs.sleepDebtRecoveryHoursPerSleepHour < 0.0 ||
            needs.sleepResetConsecutiveHours < 0.0 ||
            needs.sleepDeprivationNapIntervalHours <= 0.0 ||
            needs.sleepDeprivationNapChance < 0.0 ||
            needs.sleepDeprivationNapChance > 1.0 ||
            needs.sleepDeprivationNapHours <= 0.0 ||
            needs.passivePhysicalRecoveryPerHour < 0.0 || needs.passiveMentalRecoveryPerHour < 0.0 ||
            needs.activityPhysicalCostPerHour < 0.0 || needs.activityMentalCostPerHour < 0.0 ||
            needs.studyMentalCostPerHour < 0.0 || needs.meditationMentalCostPerHour < 0.0 ||
            needs.sleepPhysicalRecoveryPerHour < 0.0 ||
            needs.sleepMentalRecoveryPerHour < 0.0 ||
            needs.hungerDebuffThreshold < 0.0 || needs.hungerDebuffThreshold > 100.0 ||
            needs.hungerDebuffScale < 0.0 || needs.hungerDebuffScale > 1.0 ||
            needs.hungerDebuffExponent <= 0.0 || needs.fatigueDebuffThreshold < 0.0 ||
            needs.fatigueDebuffThreshold > 100.0 || needs.fatigueDebuffScale < 0.0 ||
            needs.fatigueDebuffScale > 1.0 || needs.fatigueDebuffExponent <= 0.0 ||
            needs.sleepDebtDebuffScale < 0.0 || needs.sleepDebtDebuffScale > 1.0 ||
            needs.sleepDebtDebuffExponent <= 0.0 ||
            needs.outdoorSleepRecoveryMultiplier < 0.0 ||
            needs.outdoorSleepRecoveryMultiplier > 1.0 ||
            needs.sleepDebtDefaultThresholdHours < 0.0 ||
            needs.forcedSleepHours < 0.0 || needs.starvationMaxQiLossPerDay < 0.0)
            throw std::runtime_error("Invalid needs settings");
        for (const auto& [realmId, value] : needs.realmNeedMultipliers) {
            (void)realmId;
            if (value < 0.0) throw std::runtime_error("Invalid realm need multiplier");
        }
        for (const auto& [realmId, value] : needs.realmFatigueMultipliers) {
            (void)realmId;
            if (value < 0.0) throw std::runtime_error("Invalid realm fatigue multiplier");
        }

        const auto& worldJson = section(root, "world");
        world.realSecondsPerGameHour = read(worldJson, "realSecondsPerGameHour",
            world.realSecondsPerGameHour);
        world.travelRealSecondsPerGameMinute = read(worldJson, "travelRealSecondsPerGameMinute",
            world.travelRealSecondsPerGameMinute);
        world.travelLegRealSecondsMin = read(worldJson, "travelLegRealSecondsMin",
            world.travelLegRealSecondsMin);
        world.travelLegRealSecondsMax = read(worldJson, "travelLegRealSecondsMax",
            world.travelLegRealSecondsMax);
        world.instantTravelMaxMinutes = readInt(worldJson, "instantTravelMaxMinutes",
            world.instantTravelMaxMinutes);
        if (world.realSecondsPerGameHour <= 0.0)
            throw std::runtime_error("realSecondsPerGameHour must be positive");
        const auto& hazardJson = section(root, "hazard");
        hazard.referenceQi = read(hazardJson, "referenceQi", hazard.referenceQi);
        hazard.qiExponent = read(hazardJson, "qiExponent", hazard.qiExponent);
        hazard.minQiMultiplier = read(hazardJson, "minQiMultiplier",
            hazard.minQiMultiplier);
        hazard.maxQiMultiplier = read(hazardJson, "maxQiMultiplier",
            hazard.maxQiMultiplier);
        hazard.minEntryTickFraction = read(hazardJson, "minEntryTickFraction",
            hazard.minEntryTickFraction);
        hazard.hazardPathPenalty = read(hazardJson, "hazardPathPenalty",
            hazard.hazardPathPenalty);
        hazard.interruptBloodPercent = read(hazardJson, "interruptBloodPercent",
            hazard.interruptBloodPercent);
        hazard.maxResistance = read(hazardJson, "maxResistance",
            hazard.maxResistance);
        if (hazard.referenceQi <= 0.0 || hazard.maxResistance < 0.0 ||
            hazard.maxResistance > 1.0 || hazard.minEntryTickFraction < 0.0 ||
            hazard.hazardPathPenalty < 0.0)
            throw std::runtime_error("Invalid hazard settings");

        const auto& perceptionJson = section(root, "perception");
        perception.enemyHpInsight = readInt(perceptionJson, "enemyHpInsight", perception.enemyHpInsight);
        perception.externalAnatomyInsight = readInt(perceptionJson, "externalAnatomyInsight",
            perception.externalAnatomyInsight);
        perception.internalAnatomyInsight = readInt(perceptionJson, "internalAnatomyInsight",
            perception.internalAnatomyInsight);
        perception.internalDivineSense = readInt(perceptionJson, "internalDivineSense",
            perception.internalDivineSense);
        perception.techniqueInsight = readInt(perceptionJson, "techniqueInsight",
            perception.techniqueInsight);
        perception.magicalInsight = readInt(perceptionJson, "magicalInsight",
            perception.magicalInsight);
        perception.magicalDivineSenseWeight = read(perceptionJson, "magicalDivineSenseWeight",
            perception.magicalDivineSenseWeight);
        perception.powerHideRatio = read(perceptionJson, "powerHideRatio", perception.powerHideRatio);
        perception.realmHideGap = readInt(perceptionJson, "realmHideGap", perception.realmHideGap);
        perception.discoverBaseScore = read(perceptionJson, "discoverBaseScore",
            perception.discoverBaseScore);
        perception.discoverBroadClueRatio = read(perceptionJson, "discoverBroadClueRatio",
            perception.discoverBroadClueRatio);
        perception.discoverAlertRatio = read(perceptionJson, "discoverAlertRatio",
            perception.discoverAlertRatio);
        perception.appraisalBaseFee = read(perceptionJson, "appraisalBaseFee",
            perception.appraisalBaseFee);
        perception.appraisalFeePerDifficulty = read(perceptionJson,
            "appraisalFeePerDifficulty", perception.appraisalFeePerDifficulty);
        perception.intentConcealmentThreshold = read(perceptionJson,
            "intentConcealmentThreshold", perception.intentConcealmentThreshold);
        perception.divineSensePoolBase = read(perceptionJson, "divineSensePoolBase", perception.divineSensePoolBase);
        perception.divineSensePoolPerPoint = read(perceptionJson, "divineSensePoolPerPoint", perception.divineSensePoolPerPoint);
        perception.divineSensePoolPerRealmRank = read(perceptionJson, "divineSensePoolPerRealmRank", perception.divineSensePoolPerRealmRank);
        perception.divineSenseRecoveryPerHour = read(perceptionJson, "divineSenseRecoveryPerHour", perception.divineSenseRecoveryPerHour);
        perception.divineSenseSleepRecoveryMultiplier = read(perceptionJson, "divineSenseSleepRecoveryMultiplier", perception.divineSenseSleepRecoveryMultiplier);
        perception.divineSenseMeditationRecoveryMultiplier = read(perceptionJson, "divineSenseMeditationRecoveryMultiplier", perception.divineSenseMeditationRecoveryMultiplier);
        if (perception.enemyHpInsight < 0 || perception.externalAnatomyInsight < 0 ||
            perception.internalAnatomyInsight < 0 || perception.internalDivineSense < 0 ||
            perception.techniqueInsight < 0 || perception.magicalInsight < 0 ||
            perception.magicalDivineSenseWeight < 0.0 || perception.powerHideRatio < 0.0 ||
            perception.realmHideGap < 0 || perception.discoverBaseScore < 0.0 ||
            perception.discoverBroadClueRatio < 0.0 || perception.discoverBroadClueRatio > 1.0 ||
            perception.discoverAlertRatio < 0.0 || perception.discoverAlertRatio > 1.0 ||
            perception.appraisalBaseFee < 0.0 || perception.appraisalFeePerDifficulty < 0.0 ||
            perception.intentConcealmentThreshold < 0.0 ||
            perception.divineSensePoolBase < 0.0 || perception.divineSensePoolPerPoint < 0.0 ||
            perception.divineSensePoolPerRealmRank < 0.0 || perception.divineSenseRecoveryPerHour < 0.0 ||
            perception.divineSenseSleepRecoveryMultiplier < 0.0 ||
            perception.divineSenseMeditationRecoveryMultiplier < 0.0)
            throw std::runtime_error("Invalid perception settings");

        const auto& townJson = section(root, "town");
        town.restockIntervalDays = readInt(townJson, "restockIntervalDays", town.restockIntervalDays);
        town.restockQuantity = readInt(townJson, "restockQuantity", town.restockQuantity);
        town.reputationDiscountPerPoint = read(townJson, "reputationDiscountPerPoint",
            town.reputationDiscountPerPoint);
        town.maximumReputationDiscount = read(townJson, "maximumReputationDiscount",
            town.maximumReputationDiscount);
        town.scarcityPriceScale = read(townJson, "scarcityPriceScale", town.scarcityPriceScale);
        town.banditSuppressionDays = readInt(townJson, "banditSuppressionDays",
            town.banditSuppressionDays);
        town.abundanceSellScale = read(townJson, "abundanceSellScale", town.abundanceSellScale);
        town.longRoadMaxLegMinutes = readInt(townJson, "longRoadMaxLegMinutes", town.longRoadMaxLegMinutes);
        town.teleportPricePerDay = read(townJson, "teleportPricePerDay", town.teleportPricePerDay);
        town.teleportMemberFactor = read(townJson, "teleportMemberFactor", town.teleportMemberFactor);
        town.teleportPremiumFactor = read(townJson, "teleportPremiumFactor", town.teleportPremiumFactor);
        town.pulseJobBoardSize = readInt(townJson, "pulseJobBoardSize", town.pulseJobBoardSize);
        town.pulseJobBoardDays = readInt(townJson, "pulseJobBoardDays", town.pulseJobBoardDays);
        town.pulseOrganizationTaskBoardSize = readInt(townJson,
            "pulseOrganizationTaskBoardSize", town.pulseOrganizationTaskBoardSize);
        town.pulseEventChancePerTownPerDay = read(townJson,
            "pulseEventChancePerTownPerDay", town.pulseEventChancePerTownPerDay);
        town.pulseEventDurationDays = readInt(townJson, "pulseEventDurationDays",
            town.pulseEventDurationDays);
        town.pulseEventJobPayMultiplier = read(townJson, "pulseEventJobPayMultiplier",
            town.pulseEventJobPayMultiplier);
        town.pulseStockSaleChanceAt25kPopulation = read(townJson,
            "pulseStockSaleChanceAt25kPopulation", town.pulseStockSaleChanceAt25kPopulation);
        town.pulseJobPayMultiplierMinimum = read(townJson, "pulseJobPayMultiplierMinimum",
            town.pulseJobPayMultiplierMinimum);
        town.pulseJobPayMultiplierMaximum = read(townJson, "pulseJobPayMultiplierMaximum",
            town.pulseJobPayMultiplierMaximum);
        town.serviceFatigueThreshold = read(townJson, "serviceFatigueThreshold",
            town.serviceFatigueThreshold);
        town.favorPerPersonalJob = readInt(townJson, "favorPerPersonalJob",
            town.favorPerPersonalJob);
        town.favorPerLesson = readInt(townJson, "favorPerLesson", town.favorPerLesson);
        town.propertyUpkeepFraction = read(townJson, "propertyUpkeepFraction",
            town.propertyUpkeepFraction);
        town.gatherTier1Ambient = read(townJson, "gatherTier1Ambient", town.gatherTier1Ambient);
        town.gatherTier4Ambient = read(townJson, "gatherTier4Ambient", town.gatherTier4Ambient);
        town.pulseEventDemandMultipliers.clear();
        if (townJson.contains("pulseEventDemandMultipliers")) {
            for (const auto& [kind, categories] :
                 townJson.at("pulseEventDemandMultipliers").items()) {
                if (!categories.is_object())
                    throw std::runtime_error(
                        "pulseEventDemandMultipliers must be objects: " + kind);
                std::unordered_map<std::string, double> multipliers;
                for (const auto& [category, value] : categories.items()) {
                    const double multiplier = value.get<double>();
                    if (multiplier <= 0.0 || multiplier > 5.0)
                        throw std::runtime_error(
                            "Invalid pulse event demand multiplier: " + kind);
                    multipliers[category] = multiplier;
                }
                town.pulseEventDemandMultipliers[kind] = std::move(multipliers);
            }
        }
        town.regionalSpecialties.clear();
        if (townJson.contains("regionalSpecialties")) {
            for (const auto& [townId, categories] :
                 townJson.at("regionalSpecialties").items()) {
                if (!categories.is_object())
                    throw std::runtime_error(
                        "regionalSpecialties must be objects: " + townId);
                std::unordered_map<std::string, double> multipliers;
                for (const auto& [category, value] : categories.items()) {
                    const double multiplier = value.get<double>();
                    if (multiplier <= 0.0 || multiplier > 5.0)
                        throw std::runtime_error(
                            "Invalid regional specialty multiplier: " + townId);
                    multipliers[category] = multiplier;
                }
                town.regionalSpecialties[townId] = std::move(multipliers);
            }
        }
        if (town.restockIntervalDays <= 0 || town.restockQuantity < 0 ||
            town.reputationDiscountPerPoint < 0.0 || town.maximumReputationDiscount < 0.0 ||
            town.maximumReputationDiscount > 1.0 || town.scarcityPriceScale < 0.0 ||
            town.abundanceSellScale < 0.0 || town.abundanceSellScale > 1.0 ||
            town.pulseJobBoardSize <= 0 || town.pulseJobBoardDays <= 0 ||
            town.pulseOrganizationTaskBoardSize < 0 ||
            town.pulseEventChancePerTownPerDay < 0.0 ||
            town.pulseEventChancePerTownPerDay > 1.0 ||
            town.pulseEventDurationDays <= 0 || town.pulseEventJobPayMultiplier < 1.0 ||
            town.pulseStockSaleChanceAt25kPopulation < 0.0 ||
            town.pulseStockSaleChanceAt25kPopulation > 1.0 ||
            town.pulseJobPayMultiplierMinimum <= 0.0 ||
            town.pulseJobPayMultiplierMaximum < town.pulseJobPayMultiplierMinimum ||
            town.serviceFatigueThreshold < 0.0 || town.serviceFatigueThreshold > 100.0 ||
            town.favorPerPersonalJob < 0 || town.favorPerLesson < 0 ||
            town.propertyUpkeepFraction < 0.0 || town.propertyUpkeepFraction > 1.0 ||
            town.gatherTier1Ambient < 0.0 || town.gatherTier4Ambient < town.gatherTier1Ambient)
            throw std::runtime_error("Invalid town restock settings");

        const auto& equipmentJson = section(root, "equipment");
        equipment.repairMinimumCost = read(equipmentJson, "repairMinimumCost",
            equipment.repairMinimumCost);
        equipment.repairValueDivisor = read(equipmentJson, "repairValueDivisor",
            equipment.repairValueDivisor);
        if (equipment.repairMinimumCost < 0.0 || equipment.repairValueDivisor <= 0.0)
            throw std::runtime_error("Invalid equipment repair settings");

        const auto& injuryJson = section(root, "injury");
        injury.injuryThresholdFraction = read(injuryJson, "injuryThresholdFraction",
            injury.injuryThresholdFraction);
        injury.criticalThresholdFraction = read(injuryJson, "criticalThresholdFraction",
            injury.criticalThresholdFraction);
        injury.severeThresholdFraction = read(injuryJson, "severeThresholdFraction",
            injury.severeThresholdFraction);
        injury.minorHealingHours = read(injuryJson, "minorHealingHours", injury.minorHealingHours);
        injury.severeHealingHours = read(injuryJson, "severeHealingHours", injury.severeHealingHours);
        injury.criticalHealingHours = read(injuryJson, "criticalHealingHours",
            injury.criticalHealingHours);
        injury.treatmentHealingFraction = read(injuryJson, "treatmentHealingFraction",
            injury.treatmentHealingFraction);
        injury.minimumLimbCondition = read(injuryJson, "minimumLimbCondition",
            injury.minimumLimbCondition);
        injury.minorStatPenalty = read(injuryJson, "minorStatPenalty", injury.minorStatPenalty);
        injury.severeStatPenalty = read(injuryJson, "severeStatPenalty", injury.severeStatPenalty);
        injury.criticalStatPenalty = read(injuryJson, "criticalStatPenalty",
            injury.criticalStatPenalty);
        injury.soulAilmentHours = read(injuryJson, "soulAilmentHours", injury.soulAilmentHours);
        injury.sicknessHours = read(injuryJson, "sicknessHours", injury.sicknessHours);
        injury.toxinHours = read(injuryJson, "toxinHours", injury.toxinHours);
        injury.ailmentFatiguePerHour = read(injuryJson, "ailmentFatiguePerHour", injury.ailmentFatiguePerHour);
        injury.curseMaxQiDrainPerDay = read(injuryJson, "curseMaxQiDrainPerDay", injury.curseMaxQiDrainPerDay);
        injury.clinicTreatmentFee = read(injuryJson, "clinicTreatmentFee", injury.clinicTreatmentFee);
        injury.clinicSoulRecoveryFraction = read(injuryJson, "clinicSoulRecoveryFraction", injury.clinicSoulRecoveryFraction);
        if (injuryJson.contains("doctorTiers") && injuryJson.at("doctorTiers").is_array()) {
            std::vector<InjuryBalance::DoctorTierBalance> tiers;
            for (const auto& entry : injuryJson.at("doctorTiers")) {
                InjuryBalance::DoctorTierBalance tier;
                tier.id = entry.value("id", std::string{"novice"});
                tier.name = entry.value("name", tier.id);
                tier.minNodeIntegrity = read(entry, "minNodeIntegrity", 0.8);
                tier.feeMultiplier = read(entry, "feeMultiplier", 1.0);
                tiers.push_back(std::move(tier));
            }
            if (!tiers.empty()) injury.doctorTiers = std::move(tiers);
        }
        if (injury.injuryThresholdFraction <= 0.0 || injury.injuryThresholdFraction > 1.0 ||
            injury.criticalThresholdFraction < 0.0 ||
            injury.severeThresholdFraction < 0.0 ||
            injury.criticalThresholdFraction > injury.injuryThresholdFraction ||
            injury.severeThresholdFraction > injury.criticalThresholdFraction ||
            injury.minorHealingHours < 0.0 || injury.severeHealingHours < 0.0 ||
            injury.criticalHealingHours < 0.0 ||
            injury.treatmentHealingFraction < 0.0 || injury.treatmentHealingFraction > 1.0 ||
            injury.minimumLimbCondition < 0.0 || injury.minimumLimbCondition > 1.0 ||
            injury.minorStatPenalty < 0.0 || injury.severeStatPenalty < 0.0 ||
            injury.criticalStatPenalty < 0.0 || injury.minorStatPenalty > 1.0 ||
            injury.severeStatPenalty > 1.0 || injury.criticalStatPenalty > 1.0)
            throw std::runtime_error("Invalid injury settings");

        const auto& activityJson = section(root, "activity");
        activity.interruptionChancePerHour = read(activityJson, "interruptionChancePerHour",
            activity.interruptionChancePerHour);
        activity.toolPayBonusPerPoint = read(activityJson, "toolPayBonusPerPoint",
            activity.toolPayBonusPerPoint);
        activity.toolPayBonusCap = read(activityJson, "toolPayBonusCap",
            activity.toolPayBonusCap);
        activity.jobAttributeBaseline = read(activityJson, "jobAttributeBaseline",
            activity.jobAttributeBaseline);
        activity.jobEfficiencyMinimum = read(activityJson, "jobEfficiencyMinimum",
            activity.jobEfficiencyMinimum);
        activity.jobEfficiencyMaximum = read(activityJson, "jobEfficiencyMaximum",
            activity.jobEfficiencyMaximum);
        if (activity.toolPayBonusPerPoint < 0.0 || activity.toolPayBonusCap < 0.0 ||
            activity.jobAttributeBaseline <= 0.0 ||
            activity.jobEfficiencyMinimum <= 0.0 ||
            activity.jobEfficiencyMaximum < activity.jobEfficiencyMinimum)
            throw std::runtime_error("Invalid activity tool bonus settings");
        if (activity.interruptionChancePerHour < 0.0 || activity.interruptionChancePerHour > 1.0)
            throw std::runtime_error("Invalid activity interruption chance");

        const auto& farmJson = section(root, "farm");
        farm.plowHours = read(farmJson, "plowHours", farm.plowHours);
        farm.plantHours = read(farmJson, "plantHours", farm.plantHours);
        farm.waterHours = read(farmJson, "waterHours", farm.waterHours);
        farm.fertilizeHours = read(farmJson, "fertilizeHours", farm.fertilizeHours);
        farm.tendHours = read(farmJson, "tendHours", farm.tendHours);
        farm.harvestHours = read(farmJson, "harvestHours", farm.harvestHours);
        farm.clearHours = read(farmJson, "clearHours", farm.clearHours);
        farm.minimumActionHours = read(farmJson, "minimumActionHours",
            farm.minimumActionHours);
        farm.moistureDryPerDay = read(farmJson, "moistureDryPerDay",
            farm.moistureDryPerDay);
        farm.rainMoisture = read(farmJson, "rainMoisture", farm.rainMoisture);
        farm.stormMoisture = read(farmJson, "stormMoisture", farm.stormMoisture);
        farm.snowMoisture = read(farmJson, "snowMoisture", farm.snowMoisture);
        farm.moistureGrowthThreshold = read(farmJson, "moistureGrowthThreshold",
            farm.moistureGrowthThreshold);
        farm.dryGrowthMultiplier = read(farmJson, "dryGrowthMultiplier",
            farm.dryGrowthMultiplier);
        farm.wiltingMoisture = read(farmJson, "wiltingMoisture", farm.wiltingMoisture);
        farm.neglectDaysToDeath = readInt(farmJson, "neglectDaysToDeath",
            farm.neglectDaysToDeath);
        farm.baseFertility = read(farmJson, "baseFertility", farm.baseFertility);
        farm.fertilityPerAmbient = read(farmJson, "fertilityPerAmbient",
            farm.fertilityPerAmbient);
        farm.fertilityJitter = read(farmJson, "fertilityJitter", farm.fertilityJitter);
        farm.fertilityConsumptionPerDay = read(farmJson, "fertilityConsumptionPerDay",
            farm.fertilityConsumptionPerDay);
        farm.fertilizerCap = read(farmJson, "fertilizerCap", farm.fertilizerCap);
        farm.weedGrowthPerDay = read(farmJson, "weedGrowthPerDay",
            farm.weedGrowthPerDay);
        farm.weedWetBonus = read(farmJson, "weedWetBonus", farm.weedWetBonus);
        farm.weedStormBonus = read(farmJson, "weedStormBonus", farm.weedStormBonus);
        farm.heavyWeedThreshold = read(farmJson, "heavyWeedThreshold",
            farm.heavyWeedThreshold);
        farm.tendWeedReduction = read(farmJson, "tendWeedReduction",
            farm.tendWeedReduction);
        farm.tendPestReduction = read(farmJson, "tendPestReduction",
            farm.tendPestReduction);
        farm.pestBaseChance = read(farmJson, "pestBaseChance", farm.pestBaseChance);
        farm.pestWarmWetMultiplier = read(farmJson, "pestWarmWetMultiplier",
            farm.pestWarmWetMultiplier);
        farm.pestGrowthPenalty = read(farmJson, "pestGrowthPenalty",
            farm.pestGrowthPenalty);
        farm.seedReturnChancePerTend = read(farmJson, "seedReturnChancePerTend",
            farm.seedReturnChancePerTend);
        farm.seedReturnChancePerFertility = read(farmJson,
            "seedReturnChancePerFertility", farm.seedReturnChancePerFertility);
        farm.yieldTendBonus = read(farmJson, "yieldTendBonus", farm.yieldTendBonus);
        farm.yieldTendCap = read(farmJson, "yieldTendCap", farm.yieldTendCap);
        farm.hoeSpeedBonusPerPower = read(farmJson, "hoeSpeedBonusPerPower",
            farm.hoeSpeedBonusPerPower);
        farm.hoeFertilityBonusPerPower = read(farmJson, "hoeFertilityBonusPerPower",
            farm.hoeFertilityBonusPerPower);
        farm.batchConfirmationHours = read(farmJson, "batchConfirmationHours",
            farm.batchConfirmationHours);
        if (farm.plowHours <= 0.0 || farm.plantHours <= 0.0 || farm.waterHours <= 0.0 ||
            farm.fertilizeHours <= 0.0 || farm.tendHours <= 0.0 ||
            farm.harvestHours <= 0.0 || farm.clearHours <= 0.0 ||
            farm.minimumActionHours <= 0.0 || farm.moistureDryPerDay < 0.0 ||
            farm.rainMoisture < 0.0 || farm.stormMoisture < 0.0 ||
            farm.snowMoisture < 0.0 || farm.moistureGrowthThreshold < 0.0 ||
            farm.dryGrowthMultiplier <= 0.0 || farm.wiltingMoisture < 0.0 ||
            farm.neglectDaysToDeath < 0 || farm.baseFertility < 0.0 ||
            farm.fertilityPerAmbient < 0.0 || farm.fertilityJitter < 0.0 ||
            farm.fertilityConsumptionPerDay < 0.0 || farm.fertilizerCap <= 0.0 ||
            farm.weedGrowthPerDay < 0.0 || farm.weedWetBonus < 0.0 ||
            farm.weedStormBonus < 0.0 || farm.heavyWeedThreshold < 0.0 ||
            farm.tendWeedReduction < 0.0 || farm.tendPestReduction < 0.0 ||
            farm.pestBaseChance < 0.0 || farm.pestBaseChance > 1.0 ||
            farm.pestWarmWetMultiplier < 0.0 || farm.pestGrowthPenalty < 0.0 ||
            farm.seedReturnChancePerTend < 0.0 ||
            farm.seedReturnChancePerFertility < 0.0 ||
            farm.yieldTendBonus < 0.0 || farm.yieldTendCap < 0.0 ||
            farm.hoeSpeedBonusPerPower < 0.0 ||
            farm.hoeFertilityBonusPerPower < 0.0 ||
            farm.batchConfirmationHours < 0.0)
            throw std::runtime_error("Invalid farm settings");

        const auto& affinityJson = section(root, "affinity");
        affinity.xpBasePerLevel = read(affinityJson, "xpBasePerLevel", affinity.xpBasePerLevel);
        affinity.xpValueScale = read(affinityJson, "xpValueScale", affinity.xpValueScale);
        affinity.xpPerCombatUse = read(affinityJson, "xpPerCombatUse", affinity.xpPerCombatUse);
        affinity.xpPerStudyHour = read(affinityJson, "xpPerStudyHour", affinity.xpPerStudyHour);
        affinity.valueMaximum = read(affinityJson, "valueMaximum", affinity.valueMaximum);
        affinity.techniqueDamagePerPoint = read(affinityJson, "techniqueDamagePerPoint",
            affinity.techniqueDamagePerPoint);
        affinity.techniqueQiCostReductionPerPoint = read(affinityJson, "techniqueQiCostReductionPerPoint",
            affinity.techniqueQiCostReductionPerPoint);
        affinity.techniqueMinimumQiCostMultiplier = read(affinityJson, "techniqueMinimumQiCostMultiplier",
            affinity.techniqueMinimumQiCostMultiplier);
        affinity.xpPerEnvironmentHour = read(affinityJson, "xpPerEnvironmentHour",
            affinity.xpPerEnvironmentHour);
        affinity.injurySuppressionFactor = read(affinityJson, "injurySuppressionFactor",
            affinity.injurySuppressionFactor);
        affinity.learningSpeedGrowthPerXp = read(affinityJson, "learningSpeedGrowthPerXp",
            affinity.learningSpeedGrowthPerXp);
        affinity.comprehensionGrowthPerXp = read(affinityJson, "comprehensionGrowthPerXp",
            affinity.comprehensionGrowthPerXp);
        affinity.resistanceGrowthPerHit = read(affinityJson, "resistanceGrowthPerHit",
            affinity.resistanceGrowthPerHit);
        affinity.secondaryMaximum = read(affinityJson, "secondaryMaximum",
            affinity.secondaryMaximum);
        affinity.rootSpecializationNeutral = read(affinityJson, "rootSpecializationNeutral",
            affinity.rootSpecializationNeutral);
        affinity.rootSpecializationOne = read(affinityJson, "rootSpecializationOne",
            affinity.rootSpecializationOne);
        affinity.rootSpecializationTwo = read(affinityJson, "rootSpecializationTwo",
            affinity.rootSpecializationTwo);
        affinity.rootSpecializationThree = read(affinityJson, "rootSpecializationThree",
            affinity.rootSpecializationThree);
        if (affinity.xpBasePerLevel < 0.0 || affinity.xpValueScale < 0.0 ||
            affinity.xpPerCombatUse < 0.0 || affinity.xpPerStudyHour < 0.0 ||
            affinity.valueMaximum < 0.0 || affinity.techniqueDamagePerPoint < 0.0 ||
            affinity.techniqueQiCostReductionPerPoint < 0.0 ||
            affinity.techniqueMinimumQiCostMultiplier < 0.0 ||
            affinity.techniqueMinimumQiCostMultiplier > 1.0 ||
            affinity.xpPerEnvironmentHour < 0.0 ||
            affinity.injurySuppressionFactor < 0.0 || affinity.injurySuppressionFactor > 1.0 ||
            affinity.learningSpeedGrowthPerXp < 0.0 || affinity.comprehensionGrowthPerXp < 0.0 ||
            affinity.resistanceGrowthPerHit < 0.0 || affinity.secondaryMaximum < 0.0 ||
            affinity.rootSpecializationNeutral < 0.0 || affinity.rootSpecializationOne < 0.0 ||
            affinity.rootSpecializationTwo < 0.0 || affinity.rootSpecializationThree < 0.0)
            throw std::runtime_error("Invalid affinity progression settings");

        const auto& techniqueJson = section(root, "technique");
        technique.masteryXpBasePerLevel = read(techniqueJson, "masteryXpBasePerLevel",
            technique.masteryXpBasePerLevel);
        technique.masteryXpLevelScale = read(techniqueJson, "masteryXpLevelScale",
            technique.masteryXpLevelScale);
        technique.masteryXpPerUse = read(techniqueJson, "masteryXpPerUse", technique.masteryXpPerUse);
        technique.masteryXpPerTrainingHour = read(techniqueJson, "masteryXpPerTrainingHour",
            technique.masteryXpPerTrainingHour);
        technique.trainingInsightExponent = read(techniqueJson, "trainingInsightExponent",
            technique.trainingInsightExponent);
        technique.trainingInsightFloor = read(techniqueJson, "trainingInsightFloor",
            technique.trainingInsightFloor);
        technique.trainingInsightOverageScale = read(techniqueJson, "trainingInsightOverageScale",
            technique.trainingInsightOverageScale);
        technique.trainingInsightMasteryIncrement = read(techniqueJson,
            "trainingInsightMasteryIncrement", technique.trainingInsightMasteryIncrement);
        if (techniqueJson.contains("trainingInsightBenchmarks") &&
            techniqueJson.at("trainingInsightBenchmarks").is_array()) {
            std::vector<double> benchmarks;
            for (const auto& entry : techniqueJson.at("trainingInsightBenchmarks"))
                if (entry.is_number()) benchmarks.push_back(entry.get<double>());
            if (!benchmarks.empty()) technique.trainingInsightBenchmarks = std::move(benchmarks);
        }
        technique.masteryStatPerLevel = read(techniqueJson, "masteryStatPerLevel",
            technique.masteryStatPerLevel);
        technique.masterySpeedPerLevel = read(techniqueJson, "masterySpeedPerLevel",
            technique.masterySpeedPerLevel);
        technique.rankStatMultiplier = read(techniqueJson, "rankStatMultiplier",
            technique.rankStatMultiplier);
        technique.maxRankFromUse = readInt(techniqueJson, "maxRankFromUse", technique.maxRankFromUse);
        technique.maxRankFromManual = readInt(techniqueJson, "maxRankFromManual",
            technique.maxRankFromManual);
        technique.maxRankFromRefinement = readInt(techniqueJson, "maxRankFromRefinement",
            technique.maxRankFromRefinement);
        technique.refinementSpiritStoneCostPerRank = readInt(techniqueJson,
            "refinementSpiritStoneCostPerRank", technique.refinementSpiritStoneCostPerRank);
        technique.creationXpBasePerLevel = read(techniqueJson, "creationXpBasePerLevel",
            technique.creationXpBasePerLevel);
        technique.creationXpLevelScale = read(techniqueJson, "creationXpLevelScale",
            technique.creationXpLevelScale);
        technique.creationBudgetPerLevel = read(techniqueJson, "creationBudgetPerLevel",
            technique.creationBudgetPerLevel);
        if (technique.masteryXpBasePerLevel < 0.0 || technique.masteryXpLevelScale < 0.0 ||
            technique.masteryXpPerUse < 0.0 || technique.masteryXpPerTrainingHour < 0.0 ||
            technique.masteryStatPerLevel < 0.0 || technique.masterySpeedPerLevel < 0.0 ||
            technique.rankStatMultiplier < 1.0 || technique.maxRankFromUse < 1 ||
            technique.maxRankFromManual < technique.maxRankFromUse ||
            technique.creationXpBasePerLevel < 0.0 || technique.creationXpLevelScale < 0.0 ||
            technique.creationBudgetPerLevel < 0.0)
            throw std::runtime_error("Invalid technique mastery settings");

        const auto& exchangeJson = section(root, "exchange");
        exchange.goldPerSpiritStone = readInt(exchangeJson, "goldPerSpiritStone",
            exchange.goldPerSpiritStone);
        exchange.maximumStonesPerTransaction = readInt(exchangeJson,
            "maximumStonesPerTransaction", exchange.maximumStonesPerTransaction);

        const auto& combatStyleJson = section(root, "combatStyle");
        combatStyle.trainingXpBasePerHour = read(combatStyleJson, "trainingXpBasePerHour",
            combatStyle.trainingXpBasePerHour);
        combatStyle.trainingInsightScale = read(combatStyleJson, "trainingInsightScale",
            combatStyle.trainingInsightScale);
        combatStyle.sparXpPerMatchingUse = read(combatStyleJson, "sparXpPerMatchingUse",
            combatStyle.sparXpPerMatchingUse);
        combatStyle.sparCompletionBonus = read(combatStyleJson, "sparCompletionBonus",
            combatStyle.sparCompletionBonus);
        combatStyle.maximumLevel = readInt(combatStyleJson, "maximumLevel",
            combatStyle.maximumLevel);

        const auto& combatJson = section(root, "combat");
        combat.unarmedDamage = read(combatJson, "unarmedDamage", combat.unarmedDamage);
        combat.maxExtraTurns = readInt(combatJson, "maxExtraTurns", combat.maxExtraTurns);
        if (combat.maxExtraTurns < 0)
            throw std::runtime_error("combat.maxExtraTurns cannot be negative");
        combat.momentumPerPoint = read(combatJson, "momentumPerPoint", combat.momentumPerPoint);
        combat.momentumCap = read(combatJson, "momentumCap", combat.momentumCap);
        combat.momentumAttackDecay = read(combatJson, "momentumAttackDecay", combat.momentumAttackDecay);
        combat.momentumDefenseGain = read(combatJson, "momentumDefenseGain", combat.momentumDefenseGain);
        combat.momentumDefenseLoss = read(combatJson, "momentumDefenseLoss", combat.momentumDefenseLoss);
        combat.momentumAttackerGain = read(combatJson, "momentumAttackerGain", combat.momentumAttackerGain);
        combat.evadeMinimumDexRatio = read(combatJson, "evadeMinimumDexRatio", combat.evadeMinimumDexRatio);
        combat.evadeMaximumChance = read(combatJson, "evadeMaximumChance", combat.evadeMaximumChance);
        combat.evadeDamageFraction = read(combatJson, "evadeDamageFraction", combat.evadeDamageFraction);
        combat.parryMinimumDexRatio = read(combatJson, "parryMinimumDexRatio", combat.parryMinimumDexRatio);
        combat.parryMinimumStrengthRatio = read(combatJson, "parryMinimumStrengthRatio", combat.parryMinimumStrengthRatio);
        combat.parryFloorRatio = read(combatJson, "parryFloorRatio", combat.parryFloorRatio);
        combat.parryChanceFloor = read(combatJson, "parryChanceFloor", combat.parryChanceFloor);
        combat.parryMidRatio = read(combatJson, "parryMidRatio", combat.parryMidRatio);
        combat.parryChanceMid = read(combatJson, "parryChanceMid", combat.parryChanceMid);
        combat.parryMaxRatio = read(combatJson, "parryMaxRatio", combat.parryMaxRatio);
        combat.parryChanceMax = read(combatJson, "parryChanceMax", combat.parryChanceMax);
        combat.parryDamageFraction = read(combatJson, "parryDamageFraction", combat.parryDamageFraction);
        combat.parryMomentumGain = read(combatJson, "parryMomentumGain", combat.parryMomentumGain);
        combat.quickDefenseDexRatio = read(combatJson, "quickDefenseDexRatio", combat.quickDefenseDexRatio);
        combat.quickDefenseEffectiveness = read(combatJson, "quickDefenseEffectiveness", combat.quickDefenseEffectiveness);
        combat.staggerSpeedRatio = read(combatJson, "staggerSpeedRatio", combat.staggerSpeedRatio);
        combat.staggerStrengthRatio = read(combatJson, "staggerStrengthRatio", combat.staggerStrengthRatio);
        combat.staggerMinimumScale = read(combatJson, "staggerMinimumScale", combat.staggerMinimumScale);
        combat.staggerMaximumScale = read(combatJson, "staggerMaximumScale", combat.staggerMaximumScale);
        combat.fleeFailedAttackSpeedScale = read(combatJson, "fleeFailedAttackSpeedScale", combat.fleeFailedAttackSpeedScale);
        combat.fleeUncatchableSpeedRatio = read(combatJson, "fleeUncatchableSpeedRatio", combat.fleeUncatchableSpeedRatio);
        combat.fleeCaughtCriticalMultiplier = read(combatJson, "fleeCaughtCriticalMultiplier", combat.fleeCaughtCriticalMultiplier);
        combat.fleeCatchSpeedFloor = read(combatJson, "fleeCatchSpeedFloor", combat.fleeCatchSpeedFloor);
        combat.fleeCatchChanceFloor = read(combatJson, "fleeCatchChanceFloor", combat.fleeCatchChanceFloor);
        combat.staminaRecoveryFraction = read(combatJson, "staminaRecoveryFraction", combat.staminaRecoveryFraction);
        combat.defenseVsDefenseStaminaBonus = read(combatJson, "defenseVsDefenseStaminaBonus", combat.defenseVsDefenseStaminaBonus);
        combat.targetedDexterityChanceScale = read(combatJson, "targetedDexterityChanceScale",
            combat.targetedDexterityChanceScale);
        combat.elementResistanceScale = read(combatJson, "elementResistanceScale",
            combat.elementResistanceScale);
        combat.elementMinimumDamageMultiplier = read(combatJson, "elementMinimumDamageMultiplier",
            combat.elementMinimumDamageMultiplier);
        combat.armExposureChanceScale = read(combatJson, "armExposureChanceScale",
            combat.armExposureChanceScale);
        combat.internalBaseHitChance = read(combatJson, "internalBaseHitChance",
            combat.internalBaseHitChance);
        combat.internalExposureChanceScale = read(combatJson, "internalExposureChanceScale",
            combat.internalExposureChanceScale);
        combat.momentumFlipBonusPerStreak = read(combatJson, "momentumFlipBonusPerStreak",
            combat.momentumFlipBonusPerStreak);
        combat.momentumFlipMaxStreak = readInt(combatJson, "momentumFlipMaxStreak",
            combat.momentumFlipMaxStreak);
        combat.consecutiveDefenseBonusPerTurn = read(combatJson, "consecutiveDefenseBonusPerTurn",
            combat.consecutiveDefenseBonusPerTurn);
        combat.consecutiveDefenseMaxTurns = readInt(combatJson, "consecutiveDefenseMaxTurns",
            combat.consecutiveDefenseMaxTurns);
        combat.torsoSpilloverThreshold = read(combatJson, "torsoSpilloverThreshold",
            combat.torsoSpilloverThreshold);
        combat.torsoSpilloverMinFraction = read(combatJson, "torsoSpilloverMinFraction",
            combat.torsoSpilloverMinFraction);
        combat.torsoSpilloverMaxFraction = read(combatJson, "torsoSpilloverMaxFraction",
            combat.torsoSpilloverMaxFraction);
        combat.torsoSpilloverChanceScale = read(combatJson, "torsoSpilloverChanceScale",
            combat.torsoSpilloverChanceScale);
        combat.headSpilloverThreshold = read(combatJson, "headSpilloverThreshold",
            combat.headSpilloverThreshold);
        combat.headSpilloverMinFraction = read(combatJson, "headSpilloverMinFraction",
            combat.headSpilloverMinFraction);
        combat.headSpilloverMaxFraction = read(combatJson, "headSpilloverMaxFraction",
            combat.headSpilloverMaxFraction);
        combat.headSpilloverChanceScale = read(combatJson, "headSpilloverChanceScale",
            combat.headSpilloverChanceScale);
        combat.trainedParryChanceFloor = read(combatJson, "trainedParryChanceFloor",
            combat.trainedParryChanceFloor);
        combat.trainedParryChanceCap = read(combatJson, "trainedParryChanceCap",
            combat.trainedParryChanceCap);
        combat.trainedEvadeChanceFloor = read(combatJson, "trainedEvadeChanceFloor",
            combat.trainedEvadeChanceFloor);
        combat.trainedEvadeChanceCap = read(combatJson, "trainedEvadeChanceCap",
            combat.trainedEvadeChanceCap);
        combat.reactionLogisticK = read(combatJson, "reactionLogisticK",
            combat.reactionLogisticK);
        combat.reactionParrySpeedWeight = read(combatJson, "reactionParrySpeedWeight",
            combat.reactionParrySpeedWeight);
        combat.reactionSoulPressureSoulWeight = read(combatJson, "reactionSoulPressureSoulWeight",
            combat.reactionSoulPressureSoulWeight);
        combat.baselinePhysicalDamage = read(combatJson, "baselinePhysicalDamage",
            combat.baselinePhysicalDamage);
        combat.baselineSoulDamage = read(combatJson, "baselineSoulDamage",
            combat.baselineSoulDamage);
        combat.untrainedParryChance = read(combatJson, "untrainedParryChance",
            combat.untrainedParryChance);
        combat.untrainedEvadeChance = read(combatJson, "untrainedEvadeChance",
            combat.untrainedEvadeChance);
        combat.intentInsightWeight = read(combatJson, "intentInsightWeight",
            combat.intentInsightWeight);
        combat.intentDivineSenseWeight = read(combatJson, "intentDivineSenseWeight",
            combat.intentDivineSenseWeight);
        combat.intentDexterityWeight = read(combatJson, "intentDexterityWeight",
            combat.intentDexterityWeight);
        combat.intentQiControlWeight = read(combatJson, "intentQiControlWeight",
            combat.intentQiControlWeight);
        combat.intentEssenceWeight = read(combatJson, "intentEssenceWeight",
            combat.intentEssenceWeight);
        combat.intentTargetDexterityWeight = read(combatJson, "intentTargetDexterityWeight",
            combat.intentTargetDexterityWeight);
        combat.intentTargetSpeedWeight = read(combatJson, "intentTargetSpeedWeight",
            combat.intentTargetSpeedWeight);
        combat.intentTargetPowerWeight = read(combatJson, "intentTargetPowerWeight",
            combat.intentTargetPowerWeight);
        combat.intentInjuredConcealScale = read(combatJson, "intentInjuredConcealScale",
            combat.intentInjuredConcealScale);
        combat.intentFleeingConcealScale = read(combatJson, "intentFleeingConcealScale",
            combat.intentFleeingConcealScale);
        combat.intentDarkReadScale = read(combatJson, "intentDarkReadScale",
            combat.intentDarkReadScale);
        if (combatJson.contains("intentTierThresholds"))
            combat.intentTierThresholds =
                combatJson.at("intentTierThresholds").get<std::vector<double>>();

        const auto& derivedJson = section(root, "derived");
        derived.physicalHpBase = read(derivedJson, "physicalHpBase", derived.physicalHpBase);
        derived.physicalHpConstitution = read(derivedJson, "physicalHpConstitution", derived.physicalHpConstitution);
        derived.physicalHpStrength = read(derivedJson, "physicalHpStrength", derived.physicalHpStrength);
        derived.soulHpBase = read(derivedJson, "soulHpBase", derived.soulHpBase);
        derived.soulHpEssence = read(derivedJson, "soulHpEssence", derived.soulHpEssence);
        derived.soulHpDivineSense = read(derivedJson, "soulHpDivineSense", derived.soulHpDivineSense);
        derived.bodyDefenseConstitution = read(derivedJson, "bodyDefenseConstitution", derived.bodyDefenseConstitution);
        derived.bodyDefenseStrength = read(derivedJson, "bodyDefenseStrength", derived.bodyDefenseStrength);
        derived.soulDefenseDivineSense = read(derivedJson, "soulDefenseDivineSense", derived.soulDefenseDivineSense);
        derived.soulDefenseEssence = read(derivedJson, "soulDefenseEssence", derived.soulDefenseEssence);
        derived.attackSpeedDexterity = read(derivedJson, "attackSpeedDexterity", derived.attackSpeedDexterity);
        derived.attackSpeedInsight = read(derivedJson, "attackSpeedInsight", derived.attackSpeedInsight);
        derived.movementDexterity = read(derivedJson, "movementDexterity", derived.movementDexterity);
        derived.movementStrength = read(derivedJson, "movementStrength", derived.movementStrength);
        derived.qiPowerQiControl = read(derivedJson, "qiPowerQiControl", derived.qiPowerQiControl);
        derived.qiPowerRoot = read(derivedJson, "qiPowerRoot", derived.qiPowerRoot);
        derived.physicalStaminaMultiplier = read(derivedJson, "physicalStaminaMultiplier", derived.physicalStaminaMultiplier);
        derived.soulPowerDivineSenseWeight = read(derivedJson, "soulPowerDivineSenseWeight", derived.soulPowerDivineSenseWeight);
        derived.soulPowerEssenceWeight = read(derivedJson, "soulPowerEssenceWeight", derived.soulPowerEssenceWeight);
        derived.anatomyFloor = read(derivedJson, "anatomyFloor", derived.anatomyFloor);

        const auto& mindJson = section(root, "mind");
        mind.deathStrikes = readInt(mindJson, "deathStrikes", mind.deathStrikes);
        mind.strikeClearHunger = read(mindJson, "strikeClearHunger", mind.strikeClearHunger);
        mind.maxDailyPurchases = readInt(mindJson, "maxDailyPurchases", mind.maxDailyPurchases);
        if (mindJson.contains("drives")) {
            mind.drives.clear();
            for (const auto& [driveId, values] : mindJson.at("drives").items()) {
                MindBalance::DriveWeights weights;
                weights.eatThreshold = values.value("eatThreshold", weights.eatThreshold);
                weights.eat = values.value("eat", weights.eat);
                weights.sleep = values.value("sleep", weights.sleep);
                weights.treat = values.value("treat", weights.treat);
                weights.work = values.value("work", weights.work);
                weights.cultivate = values.value("cultivate", weights.cultivate);
                weights.social = values.value("social", weights.social);
                weights.hirePrice = static_cast<int>(values.value("hirePrice",
                    static_cast<double>(weights.hirePrice)));
                mind.drives[driveId] = weights;
            }
        }

        const auto& socialJson = section(root, "social");
        social.chronicleCap = readInt(socialJson, "chronicleCap", social.chronicleCap);
        if (socialJson.contains("favorTiers"))
            social.favorTiers = socialJson.at("favorTiers").get<std::vector<int>>();
        social.giftValueDivisor = read(socialJson, "giftValueDivisor", social.giftValueDivisor);
        social.giftPreferenceBonus = read(socialJson, "giftPreferenceBonus", social.giftPreferenceBonus);
        social.charmBaseGain = readInt(socialJson, "charmBaseGain", social.charmBaseGain);
        social.charmCooldownDays = readInt(socialJson, "charmCooldownDays", social.charmCooldownDays);
        social.moodReadInsightThreshold = read(socialJson, "moodReadInsightThreshold",
            social.moodReadInsightThreshold);
        social.requestChancePerNamedNpcPerDay = read(socialJson, "requestChancePerNamedNpcPerDay",
            social.requestChancePerNamedNpcPerDay);
        social.requestDurationDays = readInt(socialJson, "requestDurationDays",
            social.requestDurationDays);
        social.requestRewardFavor = readInt(socialJson, "requestRewardFavor",
            social.requestRewardFavor);
        social.requestRewardGoldBase = readInt(socialJson, "requestRewardGoldBase",
            social.requestRewardGoldBase);

        const auto& townSpaceJson = section(root, "townSpace");
        townSpace.minutesPerCell = read(townSpaceJson, "minutesPerCell",
            townSpace.minutesPerCell);
        townSpace.maxWalkSpeedMultiplier = read(townSpaceJson,
            "maxWalkSpeedMultiplier", townSpace.maxWalkSpeedMultiplier);
        townSpace.doorForceBase = read(townSpaceJson, "doorForceBase",
            townSpace.doorForceBase);
        townSpace.doorForcePerLock = read(townSpaceJson, "doorForcePerLock",
            townSpace.doorForcePerLock);
        townSpace.blastQiPerLock = read(townSpaceJson, "blastQiPerLock",
            townSpace.blastQiPerLock);
        townSpace.silentDivineSensePerLock = read(townSpaceJson,
            "silentDivineSensePerLock", townSpace.silentDivineSensePerLock);
        townSpace.openDoorMinutes = readInt(townSpaceJson, "openDoorMinutes",
            townSpace.openDoorMinutes);
        townSpace.pickContainerMinutes = readInt(townSpaceJson, "pickContainerMinutes",
            townSpace.pickContainerMinutes);
        townSpace.detectionIntervalMinutes = readInt(townSpaceJson,
            "detectionIntervalMinutes", townSpace.detectionIntervalMinutes);
        townSpace.alarmDecayDays = readInt(townSpaceJson, "alarmDecayDays",
            townSpace.alarmDecayDays);
        townSpace.suspicionSuspicious = readInt(townSpaceJson, "suspicionSuspicious",
            townSpace.suspicionSuspicious);
        townSpace.suspicionInvestigating = readInt(townSpaceJson,
            "suspicionInvestigating", townSpace.suspicionInvestigating);
        townSpace.suspicionConfronted = readInt(townSpaceJson, "suspicionConfronted",
            townSpace.suspicionConfronted);
        townSpace.concealmentDexterityWeight = read(townSpaceJson,
            "concealmentDexterityWeight", townSpace.concealmentDexterityWeight);
        townSpace.concealmentStealthWeight = read(townSpaceJson,
            "concealmentStealthWeight", townSpace.concealmentStealthWeight);
        townSpace.concealmentHiddenBonus = read(townSpaceJson,
            "concealmentHiddenBonus", townSpace.concealmentHiddenBonus);
        townSpace.concealmentDarkBonus = read(townSpaceJson, "concealmentDarkBonus",
            townSpace.concealmentDarkBonus);
        townSpace.observerBasePerception = read(townSpaceJson,
            "observerBasePerception", townSpace.observerBasePerception);
        townSpace.observerInsightWeight = read(townSpaceJson,
            "observerInsightWeight", townSpace.observerInsightWeight);
        townSpace.observerDivineSenseWeight = read(townSpaceJson,
            "observerDivineSenseWeight", townSpace.observerDivineSenseWeight);
        townSpace.noisePerceptionBonus = read(townSpaceJson,
            "noisePerceptionBonus", townSpace.noisePerceptionBonus);
        townSpace.trespassFineBase = readInt(townSpaceJson, "trespassFineBase",
            townSpace.trespassFineBase);
        townSpace.trespassFinePerAlarm = readInt(townSpaceJson,
            "trespassFinePerAlarm", townSpace.trespassFinePerAlarm);
        townSpace.jailDaysBase = readInt(townSpaceJson, "jailDaysBase",
            townSpace.jailDaysBase);
        townSpace.jailDaysPerAlarm = readInt(townSpaceJson, "jailDaysPerAlarm",
            townSpace.jailDaysPerAlarm);
        if (townSpace.minutesPerCell <= 0.0 ||
            townSpace.maxWalkSpeedMultiplier < 1.0 ||
            townSpace.detectionIntervalMinutes <= 0 ||
            townSpace.suspicionSuspicious <= 0 ||
            townSpace.suspicionInvestigating <= townSpace.suspicionSuspicious ||
            townSpace.suspicionConfronted <= townSpace.suspicionInvestigating)
            throw std::runtime_error("Invalid town space settings");

        const auto& societyJson = section(root, "society");
        society.maxPlanSteps = readInt(societyJson, "maxPlanSteps", society.maxPlanSteps);
        society.maxKnownFactsPerNpc = readInt(societyJson, "maxKnownFactsPerNpc",
            society.maxKnownFactsPerNpc);
        society.factSpreadChance = read(societyJson, "factSpreadChance",
            society.factSpreadChance);
        society.factConfidenceDecay = read(societyJson, "factConfidenceDecay",
            society.factConfidenceDecay);
        society.factMinimumConfidence = read(societyJson, "factMinimumConfidence",
            society.factMinimumConfidence);
        society.detailedNpcBudget = readInt(societyJson, "detailedNpcBudget",
            society.detailedNpcBudget);
        society.socialEvaluationsPerHour = readInt(societyJson,
            "socialEvaluationsPerHour", society.socialEvaluationsPerHour);
        society.npcDailyWage = readInt(societyJson, "npcDailyWage", society.npcDailyWage);
        society.npcDailyLivingCost = readInt(societyJson, "npcDailyLivingCost",
            society.npcDailyLivingCost);
        society.townTreasuryPerCitizen = readInt(societyJson, "townTreasuryPerCitizen",
            society.townTreasuryPerCitizen);
        society.npcRationPrice = readInt(societyJson, "npcRationPrice",
            society.npcRationPrice);
        society.npcLarderCap = readInt(societyJson, "npcLarderCap", society.npcLarderCap);
        society.productionChancePerWorker = read(societyJson, "productionChancePerWorker",
            society.productionChancePerWorker);
        society.productionStockCap = readInt(societyJson, "productionStockCap",
            society.productionStockCap);
        society.organizationRecruitChance = read(societyJson, "organizationRecruitChance",
            society.organizationRecruitChance);
        society.organizationRelationDriftChance = read(societyJson,
            "organizationRelationDriftChance", society.organizationRelationDriftChance);
        society.stolenDecayDays = readInt(societyJson, "stolenDecayDays",
            society.stolenDecayDays);
        society.stolenHighValueThreshold = readInt(societyJson, "stolenHighValueThreshold",
            society.stolenHighValueThreshold);
        society.stolenHighValueTier = readInt(societyJson, "stolenHighValueTier",
            society.stolenHighValueTier);
        society.factSpreadsPerDay = readInt(societyJson, "factSpreadsPerDay",
            society.factSpreadsPerDay);
        if (society.maxPlanSteps <= 0 || society.maxKnownFactsPerNpc <= 0 ||
            society.factSpreadChance < 0.0 || society.factSpreadChance > 1.0 ||
            society.factConfidenceDecay < 0.0 || society.factConfidenceDecay > 1.0 ||
            society.factMinimumConfidence < 0.0 ||
            society.factMinimumConfidence > 1.0 ||
            society.npcDailyWage < 0 || society.npcDailyLivingCost < 0 ||
            society.townTreasuryPerCitizen < 0 ||
            society.npcRationPrice < 0 || society.npcLarderCap < 0 ||
            society.productionChancePerWorker < 0.0 ||
            society.productionChancePerWorker > 1.0 ||
            society.productionStockCap < 0 ||
            society.organizationRecruitChance < 0.0 ||
            society.organizationRecruitChance > 1.0 ||
            society.organizationRelationDriftChance < 0.0 ||
            society.organizationRelationDriftChance > 1.0 ||
            society.stolenDecayDays < 0 || society.stolenHighValueThreshold < 0 ||
            society.stolenHighValueTier < 0 || society.factSpreadsPerDay < 0)
            throw std::runtime_error("Invalid society settings");

        const auto& foodJson = section(root, "food");
        food.nourishingHungerThreshold = read(foodJson, "nourishingHungerThreshold",
            food.nourishingHungerThreshold);
        if (foodJson.contains("pantrySpoilage"))
            food.pantrySpoilage = foodJson.at("pantrySpoilage").get<bool>();
        food.maxCookedMeatBenefitOfPill = read(foodJson,
            "maxCookedMeatBenefitOfPill", food.maxCookedMeatBenefitOfPill);
        food.xpBenefitWeight = read(foodJson, "xpBenefitWeight", food.xpBenefitWeight);
        if (foodJson.contains("pillBenefitByTier") &&
            foodJson.at("pillBenefitByTier").is_array()) {
            food.pillBenefitByTier.clear();
            for (const auto& entry : foodJson.at("pillBenefitByTier"))
                food.pillBenefitByTier.push_back(entry.get<double>());
        }
        if (food.nourishingHungerThreshold < 0.0 ||
            food.maxCookedMeatBenefitOfPill <= 0.0 ||
            food.maxCookedMeatBenefitOfPill > 1.0 ||
            food.xpBenefitWeight < 0.0 || food.pillBenefitByTier.empty())
            throw std::runtime_error("Invalid food balance settings");
        for (const double benefit : food.pillBenefitByTier)
            if (benefit <= 0.0) throw std::runtime_error("Invalid food pill benefit reference");

        const auto& agingJson = section(root, "aging");
        aging.physicalDebuffStartFraction = read(agingJson, "physicalDebuffStartFraction", aging.physicalDebuffStartFraction);
        aging.physicalDebuffMaxPenalty = read(agingJson, "physicalDebuffMaxPenalty", aging.physicalDebuffMaxPenalty);
        aging.physicalDebuffExponent = read(agingJson, "physicalDebuffExponent", aging.physicalDebuffExponent);
        if (aging.physicalDebuffStartFraction < 0.0 || aging.physicalDebuffStartFraction >= 1.0 ||
            aging.physicalDebuffMaxPenalty < 0.0 || aging.physicalDebuffMaxPenalty > 1.0 ||
            aging.physicalDebuffExponent <= 0.0)
            throw std::runtime_error("Invalid aging balance settings");

        const auto& bloodJson = section(root, "blood");
        blood.noDebuffAbove = read(bloodJson, "noDebuffAbove", blood.noDebuffAbove);
        blood.moderateThreshold = read(bloodJson, "moderateThreshold", blood.moderateThreshold);
        blood.deathThreshold = read(bloodJson, "deathThreshold", blood.deathThreshold);
        blood.moderateMaxPenalty = read(bloodJson, "moderateMaxPenalty", blood.moderateMaxPenalty);
        blood.greatMaxPenalty = read(bloodJson, "greatMaxPenalty", blood.greatMaxPenalty);
        blood.referenceConstitution = read(bloodJson, "referenceConstitution", blood.referenceConstitution);
        blood.damageFactorMin = read(bloodJson, "damageFactorMin", blood.damageFactorMin);
        blood.damageFactorMax = read(bloodJson, "damageFactorMax", blood.damageFactorMax);
        blood.baseClotPerTick = read(bloodJson, "baseClotPerTick", blood.baseClotPerTick);
        blood.recoveryPerTick = read(bloodJson, "recoveryPerTick", blood.recoveryPerTick);
        blood.bleedProcConditionBelow = read(bloodJson, "bleedProcConditionBelow", blood.bleedProcConditionBelow);
        blood.demonicHarvestToxinThreshold = read(bloodJson, "demonicHarvestToxinThreshold", blood.demonicHarvestToxinThreshold);
        if (!(blood.deathThreshold >= 0.0 && blood.deathThreshold < blood.moderateThreshold &&
              blood.moderateThreshold < blood.noDebuffAbove && blood.noDebuffAbove <= 1.0) ||
            blood.moderateMaxPenalty < 0.0 || blood.moderateMaxPenalty > 1.0 ||
            blood.greatMaxPenalty < blood.moderateMaxPenalty || blood.greatMaxPenalty > 1.0 ||
            blood.referenceConstitution <= 0.0 || blood.damageFactorMin <= 0.0 ||
            blood.damageFactorMax < blood.damageFactorMin || blood.baseClotPerTick < 0.0 ||
            blood.recoveryPerTick < 0.0 || blood.bleedProcConditionBelow < 0.0 ||
            blood.bleedProcConditionBelow > 1.0 || blood.demonicHarvestToxinThreshold <= 0.0)
            throw std::runtime_error("Invalid blood balance settings");

        const auto& alchemyJson = section(root, "alchemy");
        const auto readTierCaps = [&alchemyJson](const char* key, std::vector<double>& out) {
            if (alchemyJson.contains(key) && alchemyJson.at(key).is_array()) {
                out.clear();
                for (const auto& entry : alchemyJson.at(key)) out.push_back(entry.get<double>());
            }
        };
        readTierCaps("attributeCapByTier", alchemy.attributeCapByTier);
        readTierCaps("maximumQiCapByTier", alchemy.maximumQiCapByTier);
        readTierCaps("bodyTemperingCapByTier", alchemy.bodyTemperingCapByTier);
        readTierCaps("bloodTemperingCapByTier", alchemy.bloodTemperingCapByTier);
        readTierCaps("meridianCapByTier", alchemy.meridianCapByTier);
        readTierCaps("groupedGainByTier", alchemy.groupedGainByTier);
        alchemy.focusedMultiplier = read(alchemyJson, "focusedMultiplier", alchemy.focusedMultiplier);
        alchemy.overcapToxinMultiplier = read(alchemyJson, "overcapToxinMultiplier", alchemy.overcapToxinMultiplier);
        alchemy.overcapFallbackFraction = read(alchemyJson, "overcapFallbackFraction", alchemy.overcapFallbackFraction);
        alchemy.multiTypeCureDiminish = read(alchemyJson, "multiTypeCureDiminish", alchemy.multiTypeCureDiminish);
        const auto capsValid = [](const std::vector<double>& caps) {
            if (caps.size() != 5) return false;
            for (double c : caps) if (c < 0.0) return false;
            return true;
        };
        if (!capsValid(alchemy.attributeCapByTier) || !capsValid(alchemy.maximumQiCapByTier) ||
            !capsValid(alchemy.bodyTemperingCapByTier) || !capsValid(alchemy.bloodTemperingCapByTier) ||
            !capsValid(alchemy.meridianCapByTier) || !capsValid(alchemy.groupedGainByTier) ||
            alchemy.focusedMultiplier <= 0.0 || alchemy.overcapToxinMultiplier < 1.0 ||
            alchemy.overcapFallbackFraction < 0.0 || alchemy.overcapFallbackFraction > 1.0 ||
            alchemy.multiTypeCureDiminish < 0.0)
            throw std::runtime_error("Invalid alchemy balance settings");

        if (character.startingMaximumQiMinimum <= 0.0 ||
            character.startingMaximumQiMaximum < character.startingMaximumQiMinimum)
            throw std::runtime_error("Invalid starting maximum Qi range");
        if (cultivation.breakthroughMinimumChance < 0.0 || cultivation.breakthroughMaximumChance > 1.0 ||
            cultivation.breakthroughMaximumChance < cultivation.breakthroughMinimumChance)
            throw std::runtime_error("Invalid breakthrough chance bounds");
        if (cultivation.noActiveMethodCultivationMultiplier < 0.0 ||
            cultivation.startingBreakthroughQiCost < 0.0 ||
            cultivation.maximumBreakthroughQiCost <= 0.0 ||
            cultivation.breakthroughDifficultyExponent <= 0.0 ||
            cultivation.failedBreakthroughDifficultyIncrease < 0.0 ||
            cultivation.maximumPendingBreakthroughReduction < 0.0 ||
            cultivation.combatTechniqueXpHoursPerUse < 0.0 ||
            cultivation.combatTechniqueXpAttributeHourCap < 0.0 ||
            cultivation.learningInsightDivisor <= 0.0 ||
            cultivation.beyondCeilingFactor < 0.0 || cultivation.beyondCeilingFactor > 1.0 ||
            cultivation.methodXpPerMeditationHour < 0.0 || cultivation.methodXpPerCombatUse < 0.0 ||
            cultivation.methodLearnBaseXp < 0.0 ||
            cultivation.mismatchBacklashChancePerHour < 0.0 ||
            cultivation.mismatchBacklashChancePerHour > 1.0 ||
            cultivation.methodRankMasterXp < cultivation.methodRankInitiateXp ||
            cultivation.passiveMaxQiFractionPerDay < 0.0 ||
            cultivation.passiveMaxQiFractionPerDay > 1.0 ||
            cultivation.breakthroughThresholdTalentDivisor <= 0.0 ||
            cultivation.breakthroughThresholdComprehensionDivisor <= 0.0 ||
            cultivation.lawComprehensionDivisor <= 0.0 ||
            cultivation.lifespanGainMinorStage < 0.0 || cultivation.lifespanGainMajorRealm < 0.0)
            throw std::runtime_error("Invalid cultivation breakthrough settings");
        for (const auto& [grade, range] : cultivation.methodTalentRanges) {
            (void)grade;
            if (range.first < 0.0 || range.second < range.first)
                throw std::runtime_error("Invalid method talent range");
        }
        if (exchange.goldPerSpiritStone <= 0 || exchange.maximumStonesPerTransaction <= 0)
            throw std::runtime_error("Invalid exchange settings");
        if (combatStyle.trainingXpBasePerHour < 0.0 || combatStyle.trainingInsightScale < 0.0 ||
            combatStyle.sparXpPerMatchingUse < 0.0 || combatStyle.sparCompletionBonus < 0.0 ||
            combatStyle.maximumLevel < 0)
            throw std::runtime_error("Invalid combat style settings");
        if (combat.staggerMinimumScale < 0.0 || combat.staggerMaximumScale < combat.staggerMinimumScale ||
            combat.targetedDexterityChanceScale < 0.0 ||
            combat.elementResistanceScale < 0.0 ||
            combat.elementMinimumDamageMultiplier < 0.0 ||
            combat.elementMinimumDamageMultiplier > 1.0 ||
            combat.armExposureChanceScale < 0.0 || combat.internalBaseHitChance < 0.0 ||
            combat.internalExposureChanceScale < 0.0 ||
            combat.torsoSpilloverThreshold < 0.0 || combat.torsoSpilloverThreshold > 1.0 ||
            combat.torsoSpilloverMinFraction < 0.0 || combat.torsoSpilloverMaxFraction < 0.0 ||
            combat.torsoSpilloverMaxFraction > 1.0 ||
            combat.torsoSpilloverChanceScale < 0.0 ||
            combat.headSpilloverThreshold < 0.0 || combat.headSpilloverThreshold > 1.0 ||
            combat.headSpilloverMinFraction < 0.0 || combat.headSpilloverMaxFraction < 0.0 ||
            combat.headSpilloverMaxFraction > 1.0 || combat.headSpilloverChanceScale < 0.0 ||
            combat.trainedParryChanceFloor < 0.0 || combat.trainedParryChanceCap < 0.0 ||
            combat.trainedParryChanceCap > 1.0 || combat.trainedEvadeChanceFloor < 0.0 ||
            combat.trainedEvadeChanceCap < 0.0 || combat.trainedEvadeChanceCap > 1.0 ||
            combat.reactionLogisticK <= 0.0 || combat.reactionParrySpeedWeight < 0.0 ||
            combat.reactionParrySpeedWeight > 1.0 || combat.baselinePhysicalDamage <= 0.0 ||
            combat.baselineSoulDamage <= 0.0 || combat.untrainedParryChance < 0.0 ||
            combat.untrainedParryChance > 1.0 || combat.untrainedEvadeChance < 0.0 ||
            combat.untrainedEvadeChance > 1.0)
            throw std::runtime_error("Invalid combat targeting settings");
        return true;
    } catch (const std::exception& exception) {
        error = exception.what();
        return false;
    }
}

} // namespace terra::config
