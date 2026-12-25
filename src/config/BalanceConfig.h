#pragma once

#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace terra::config {

// Every tunable coefficient used by the rules engines lives here and in
// data/balance.json. Implementation code must not grow new balance constants.
struct CharacterBalance {
    // Carry weight granted per point of effective Strength.
    double carryWeightPerStrength{5.0};
    // Hidden body-speed factor weights (Dexterity, Strength, Constitution).
    double speedDexterityWeight{0.5};
    double speedStrengthWeight{0.3};
    double speedConstitutionWeight{0.2};
    double speedMinimumFactor{0.25};
    double speedMaximumFactor{1.5};
    double smallOutlierChance{1.0 / 10000.0};
    double bigOutlierChance{1.0 / 1000000.0};
    double heavenlyOutlierChance{1.0 / 1000000000.0};
    int rerollLimit{3};
    double startingMaximumQiMinimum{0.1};
    double startingMaximumQiMaximum{2.0};
    double parentGradeWeight{0.35};
    double parentGradePenalty{0.5};
    double traitSourceBias{0.65};
    double skipGenerationChance{0.02};
    double smallOutlierMultiplier{2.0};
    double bigOutlierMultiplier{5.0};
    double heavenlyOutlierMultiplier{20.0};
    double spiritualRootValueMinimum{0.0};
    double spiritualRootValueMaximum{10.0};
    // Life-stage boundaries (years). Cultivation may begin at
    // cultivationStartAge; work, marriage, adulthood, and elder follow.
    int cultivationStartAge{6};
    int workStartAge{12};
    int marriageAge{16};
    int adultAge{18};
    int elderAge{60};
};

struct CultivationBalance {
    double meditationBaseRate{0.001};
    double meditationAmbientScale{0.01};
    double meditationRootBaseline{0.5};
    double meditationRootDivisor{10.0};
    double meditationControlBaseline{0.5};
    double meditationControlDivisor{10.0};
    double meditationEssenceBaseline{0.5};
    double meditationEssenceDivisor{10.0};
    double meditationInsightBaseline{0.5};
    double meditationInsightDivisor{10.0};
    double meditationDivineSenseBaseline{0.5};
    double meditationDivineSenseDivisor{10.0};
    // Capacity growth per meditation hour before root, essence, constitution,
    // insight, and active-method multipliers are applied.
    double maximumQiGrowthBasePerHour{0.004};
    double maximumQiGrowthConstitutionBaseline{0.5};
    double maximumQiGrowthConstitutionDivisor{10.0};
    double passiveQiExperiencePerDay{0.0001};
    double passiveEssenceBaseline{1.0};
    double passiveEssenceDivisor{10.0};
    double qiRecoveryRootBase{0.02};
    double qiRecoveryRootValueScale{0.01};
    // Qi Recovery affinity profile: recovery multiplier is
    // baseline + clamp(value, 0, 10) / divisor.
    double qiRecoveryProfileBaseline{0.5};
    double qiRecoveryProfileDivisor{10.0};
    double qiRecoveryProfileXpPerDay{1.0};
    double qiRecoveryControlBaseline{0.5};
    double qiRecoveryControlDivisor{10.0};
    double combatRecoveryFactor{24.0};
    double breakthroughInsightBaseline{0.75};
    double breakthroughInsightDivisor{20.0};
    double breakthroughRootBaseline{0.75};
    double breakthroughRootDivisor{20.0};
    double breakthroughMinimumChance{0.01};
    double breakthroughMaximumChance{0.99};
    // Retained for save/config compatibility. The difficulty-based curve uses
    // an explicit 0-1 clamp so difficulty 0 is guaranteed and 100 is impossible.
    double failedBreakthroughMaxQiLossFraction{0.05};
    double attributeXpBasePerLevel{10.0};
    double attributeXpValueScale{10.0};
    // Each successful combat technique use is credited as this many hours of
    // attribute XP. Per-attribute credit is capped for the whole encounter.
    double combatTechniqueXpHoursPerUse{1.0};
    double combatTechniqueXpAttributeHourCap{10.0};
    // Shared Insight learning factor: baseline + effective Insight / divisor,
    // applied only above the threshold.
    double learningInsightBaseline{1.0};
    double learningInsightDivisor{20.0};
    double learningInsightThreshold{10.0};
    // XP beyond an attribute grade's usual maximum advances at this fraction.
    double beyondCeilingFactor{0.25};
    // Method XP from actively cultivating the method.
    double methodXpPerMeditationHour{1.0};
    double methodXpPerCombatUse{0.25};
    double methodXpPerBreakthrough{5.0};
    double methodLearnBaseXp{10.0};
    double mismatchBacklashChancePerHour{0.02};
    double methodRankInitiateXp{50.0};
    double methodRankMasterXp{150.0};
    double methodRankInitiateMultiplier{1.15};
    double methodRankMasterMultiplier{1.30};
    double methodIncompatibleMultiplier{0.50};
    double methodStrainingMultiplier{0.85};
    double methodCompatibleMultiplier{1.05};
    // Bonus per learned complementary method while the active one is cultivated.
    double methodCombinationMultiplier{1.10};
    // Passive cultivation: fraction of maximum Qi gained per full day.
    double passiveMaxQiFractionPerDay{0.001};
    // Meditation bonus per matching elemental lean at a location.
    double ambientElementalBonusPerLean{0.15};
    // Unified element alignment (plan §3.2). Saturation is max-weight based,
    // not summed-lean based, to remove preferred-element-count bias.
    double preferredMatchReference{0.75};
    double preferredMismatchPenalty{0.20};
    double opposedPenaltyPerLean{0.35};
    // Dynamic breakthrough threshold adjustments.
    double breakthroughThresholdRootGradeScale{0.02};
    double breakthroughThresholdTalentDivisor{10.0};
    double breakthroughThresholdComprehensionDivisor{20.0};
    double lawComprehensionDivisor{20.0};
    // Explicit Law/Edict comprehension tracks (0-100): passive gain per hour
    // for method-preferred laws, tribulation grant, and the five-element
    // harmonization affinity floor for Spatial Tempering.
    double lawComprehensionGainPerHour{0.02};
    double lawComprehensionPerTribulation{2.0};
    double harmonizationMinimumAffinity{3.0};
    double lifespanGainMinorStage{2.0};
    double lifespanGainMajorRealm{25.0};
    // Permanent cultivation-gain bonus per completed ascension cycle.
    double legacyCultivationBonusPerAscension{0.10};

    struct SourceQualityBalance {
        double learningMultiplier{1.0};
        double flawChance{0.0};
    };
    // Source-quality ladder: Poor..Heavenly.
    std::unordered_map<std::string, SourceQualityBalance> sourceQualities{
        {"Poor", {0.60, 0.35}},
        {"Common", {1.00, 0.15}},
        {"Good", {1.30, 0.05}},
        {"Excellent", {1.70, 0.01}},
        {"Profound", {2.20, 0.0}},
        {"Heavenly", {3.00, 0.0}}
    };

    // A character with no active method cultivates at this fraction of a
    // baseline (C-grade) method. C-grade talent is around 1.0.
    double noActiveMethodCultivationMultiplier{0.05};
    // Anchor for the first breakthrough cost before transition multipliers.
    double startingBreakthroughQiCost{1.0};
    // Safety cap so repeated multiplier growth cannot overflow a double.
    double maximumBreakthroughQiCost{1.0e300};
    // Success chance is (1 - difficulty / 100) ^ exponent.
    double breakthroughDifficultyExponent{3.0};
    double failedBreakthroughDifficultyIncrease{5.0};
    // Safety cap on banked pill/treasure difficulty reduction.
    double maximumPendingBreakthroughReduction{200.0};

    // Permanent method talent roll per grade: {minimum, maximum}.
    std::unordered_map<std::string, std::pair<double, double>> methodTalentRanges{
        {"D", {0.05, 0.25}},
        {"C", {0.80, 1.20}},
        {"B", {1.50, 2.50}},
        {"A", {3.00, 5.00}},
        {"S", {8.00, 12.00}}
    };
};

struct NeedsBalance {
    double hungerPerHour{0.2};
    // Hunger weakens core attributes above this hunger level; the penalty
    // grows on an accelerating curve toward hungerDebuffScale at 100.
    double hungerDebuffThreshold{10.0};
    double hungerDebuffScale{0.50};
    double hungerDebuffExponent{1.5};
    // Sleep debt is measured in literal hours awake. These two rates let the
    // debt accumulate and recover without changing the hour-based thresholds.
    double sleepDebtHoursPerAwakeHour{1.0};
    double sleepDebtRecoveryHoursPerSleepHour{1.0};
    // Consecutive sleep needed to clear hoursAwake completely.
    double sleepResetConsecutiveHours{6.0};
    // While sleep deprived, every interval of awake hours has a chance to
    // force a short involuntary nap.
    double sleepDeprivationNapIntervalHours{5.0};
    double sleepDeprivationNapChance{0.10};
    double sleepDeprivationNapHours{1.0};
    double passivePhysicalRecoveryPerHour{0.5};
    double passiveMentalRecoveryPerHour{0.4};
    double activityPhysicalCostPerHour{1.0};
    double activityMentalCostPerHour{0.3};
    double studyMentalCostPerHour{0.5};
    double meditationMentalCostPerHour{0.8};
    double sleepPhysicalRecoveryPerHour{8.0};
    double sleepMentalRecoveryPerHour{8.0};
    // Fatigue weakens core attributes below this remaining-fatigue threshold.
    double fatigueDebuffThreshold{50.0};
    double fatigueDebuffScale{0.60};
    double fatigueDebuffExponent{1.5};
    // Sleep debt starts to weaken attributes once hoursAwake passes the
    // realm/stage threshold and reaches its maximum at twice that threshold.
    double sleepDebtDebuffScale{0.60};
    double sleepDebtDebuffExponent{1.5};
    double outdoorSleepRecoveryMultiplier{1.0 / 3.0};
    double sleepDebtDefaultThresholdHours{1.0e9};
    // Out-of-combat Physical Stamina regeneration as a fraction of the
    // derived maximum per hour (sleep restores at the sleep rate below).
    double staminaRecoveryPerHourFraction{0.05};
    // Endurance model (Phase O): hours of exertion before exhaustion =
    // (base + physStamina*perPhys + constitution*perCon) * realm multiplier.
    // The 0-100 fatigue pools drain at 100/endurance per travel hour.
    double enduranceBaseHours{12.0};
    double endurancePerPhysicalStamina{0.9};
    double endurancePerConstitution{0.4};
    std::unordered_map<std::string, double> realmEnduranceMultipliers;
    // Sleep-deprivation fatigue amplification past the debt threshold:
    // drain x (1 + scale * (excess/threshold)^exponent).
    double sleepDeprivationFatigueScale{2.0};
    double sleepDeprivationFatigueExponent{2.0};
    // Realm ID -> per-stage threshold in hours awake. Missing realms use the
    // default, which makes sleep debt irrelevant for higher cultivators.
    std::unordered_map<std::string, std::vector<double>> sleepDebtThresholdHours;
    double forcedSleepHours{8.0};
    double starvationMaxQiLossPerDay{0.01};
    // Realm ID -> multiplier for hunger growth. Missing IDs use 1.0.
    std::unordered_map<std::string, double> realmNeedMultipliers;
    // Realm ID -> multiplier for activity fatigue accumulation.
    std::unordered_map<std::string, double> realmFatigueMultipliers;
};

// NPC mind (Phase M): per-drive utility weights and relaxed death rules.
struct MindBalance {
    struct DriveWeights {
        double eatThreshold{50.0}; // hunger level where eating starts to compete
        double eat{1.0};
        double sleep{1.0};
        double treat{1.0};
        double work{1.0};
        double cultivate{1.0};
        double social{1.0};
        int hirePrice{50}; // gold a player must offer to hire this drive
    };
    std::unordered_map<std::string, DriveWeights> drives{
        {"cultivation", {70.0, 0.7, 0.8, 0.8, 0.5, 2.0, 0.3}},
        {"wealth", {55.0, 0.9, 1.0, 0.6, 2.0, 0.4, 0.5}},
        {"family", {45.0, 1.1, 1.0, 1.2, 1.2, 0.3, 2.0}},
        {"duty", {50.0, 0.8, 0.9, 0.7, 1.5, 0.6, 0.6}},
        {"survival", {35.0, 1.6, 1.3, 1.4, 0.8, 0.3, 0.4}},
    };
    int deathStrikes{6};
    double strikeClearHunger{70.0};
    int maxDailyPurchases{2};
};

// Dangerous terrain exposure + hazard-aware auto-path tuning (plan §4).
struct HazardBalance {
    // Defaults used when a hazard omits its own exposure tuning.
    double referenceQi{0.6};
    double qiExponent{1.15};
    double minQiMultiplier{0.35};
    double maxQiMultiplier{2.5};
    double minEntryTickFraction{1.0};
    // Auto-path entry cost for a hazardous cell:
    // 1.0 + hazardPathPenalty * sum(active hazard intensities).
    double hazardPathPenalty{4.0};
    // Sleep/camping interruption threshold (blood health fraction).
    double interruptBloodPercent{0.40};
    // Resistance clamp ceiling for method hazardResistance values.
    double maxResistance{0.8};
};

// Living Towns: chronicle size, favor tiers, conversation gains, and NPC
// errand tuning.
struct SocialBalance {
    int chronicleCap{150};
    // Favor needed for tiers 1..4 (tier 0 sits below the first threshold).
    std::vector<int> favorTiers{10, 30, 60, 100};
    // Gift favor = item value / this, plus a preference bonus by drive.
    double giftValueDivisor{25.0};
    double giftPreferenceBonus{0.5};
    int charmBaseGain{2};
    int charmCooldownDays{1};
    // Insight needed to read an NPC's mood reason clearly.
    double moodReadInsightThreshold{5.0};
    // Daily chance a named NPC posts an errand, how long it lasts, and pay.
    double requestChancePerNamedNpcPerDay{0.15};
    int requestDurationDays{3};
    int requestRewardFavor{6};
    int requestRewardGoldBase{8};
};

struct TownSpaceBalance {
    // Walking inside town.
    double minutesPerCell{1.0};
    // Real-time walk speed cap for high-realm characters. Town walking never
    // drops below the baseline, but the physical speedup is capped so the map
    // does not blur at high realms.
    double maxWalkSpeedMultiplier{2.0};
    // Door opening.
    double doorForceBase{4.0};
    double doorForcePerLock{4.0};
    double blastQiPerLock{15.0};
    double silentDivineSensePerLock{2.0};
    int openDoorMinutes{5};
    int pickContainerMinutes{10};
    // Detection and soft consequences.
    int detectionIntervalMinutes{10};
    int alarmDecayDays{3};
    int suspicionSuspicious{3};
    int suspicionInvestigating{6};
    int suspicionConfronted{9};
    double concealmentDexterityWeight{0.5};
    double concealmentStealthWeight{2.0};
    double concealmentHiddenBonus{6.0};
    double concealmentDarkBonus{3.0};
    double observerBasePerception{4.0};
    double observerInsightWeight{0.5};
    double observerDivineSenseWeight{0.5};
    double noisePerceptionBonus{6.0};
    int trespassFineBase{20};
    int trespassFinePerAlarm{40};
    int jailDaysBase{3};
    int jailDaysPerAlarm{2};
};

struct SocietyBalance {
    int maxPlanSteps{5};
    int maxKnownFactsPerNpc{12};
    double factSpreadChance{0.25};
    double factConfidenceDecay{0.05};
    double factMinimumConfidence{0.10};
    int detailedNpcBudget{40};
    int socialEvaluationsPerHour{20};
    // Economic agency: daily wages, living costs, treasury backing, and the
    // production workers add to their workplace shelves.
    int npcDailyWage{16};
    int npcDailyLivingCost{6};
    int townTreasuryPerCitizen{20};
    // Household larder: rations bought per day and the cap they are topped to.
    int npcRationPrice{2};
    int npcLarderCap{4};
    double productionChancePerWorker{0.5};
    int productionStockCap{12};
    // Organization agency: chance an unaffiliated adult joins per week and
    // how often inter-organization relations drift.
    double organizationRecruitChance{0.02};
    double organizationRelationDriftChance{0.10};
    // Stolen-goods heat: low-value items shed the mark after this many days;
    // items at or above the value threshold (or tier) keep it.
    int stolenDecayDays{7};
    int stolenHighValueThreshold{100};
    int stolenHighValueTier{3};
    // Daily cap on gossip spreads across the whole world.
    int factSpreadsPerDay{40};
};

struct WorldBalance {
    // Real seconds required to advance one in-game hour while the world runs.
    double realSecondsPerGameHour{60.0};
    // Wilderness transit pace (Phase U3): real seconds per game minute while
    // walking, with per-leg floor/cap so no leg feels like a loading bar.
    double travelRealSecondsPerGameMinute{0.15};
    double travelLegRealSecondsMin{3.0};
    double travelLegRealSecondsMax{90.0};
    // Legs at or under this many minutes complete instantly on command.
    int instantTravelMaxMinutes{180};
};

struct PerceptionBalance {
    int enemyHpInsight{5};
    int externalAnatomyInsight{4};
    int internalAnatomyInsight{7};
    int internalDivineSense{4};
    int techniqueInsight{6};
    int magicalInsight{4};
    double magicalDivineSenseWeight{0.5};
    double powerHideRatio{1.5};
    int realmHideGap{1};
    double discoverBaseScore{10.0};
    // Score at/above this fraction of the target requirement yields broad
    // clues; alertRatio is the rival-senses threshold for failed attempts.
    double discoverBroadClueRatio{0.80};
    double discoverAlertRatio{0.30};
    double appraisalBaseFee{5.0};
    double appraisalFeePerDifficulty{0.5};
    double intentConcealmentThreshold{30.0};
    // Spendable Divine Sense pool: maximum = base + effective divine_sense *
    // perPoint + realmRank * perRealmRank. Regenerates per hour, faster while
    // sleeping or meditating.
    double divineSensePoolBase{10.0};
    double divineSensePoolPerPoint{2.0};
    double divineSensePoolPerRealmRank{5.0};
    double divineSenseRecoveryPerHour{0.5};
    double divineSenseSleepRecoveryMultiplier{4.0};
    double divineSenseMeditationRecoveryMultiplier{2.0};
};

struct TownBalance {
    int restockIntervalDays{7};
    int restockQuantity{3};
    // Daily town pulse: rotating job/task postings and town events.
    int pulseJobBoardSize{4};
    int pulseJobBoardDays{3};
    int pulseOrganizationTaskBoardSize{2};
    double pulseEventChancePerTownPerDay{0.30};
    int pulseEventDurationDays{3};
    double pulseEventJobPayMultiplier{1.40};
    // Per stocked item per day, before population scaling.
    double pulseStockSaleChanceAt25kPopulation{0.25};
    double pulseJobPayMultiplierMinimum{0.80};
    double pulseJobPayMultiplierMaximum{1.50};
    // Service keepers refuse work below this limiting fatigue.
    double serviceFatigueThreshold{5.0};
    int favorPerPersonalJob{5};
    int favorPerLesson{2};
    // Ambient Qi needed to gather tier-1 (0.8) and tier-4 (2.0) resources.
    double propertyUpkeepFraction{0.01};
    double gatherTier1Ambient{0.8};
    double gatherTier4Ambient{2.0};
    // Town-event demand by item category ("*" catches every category).
    // Bandit roads make medicine and gear dearer; a caravan makes goods cheaper.
    std::unordered_map<std::string, std::unordered_map<std::string, double>>
        pulseEventDemandMultipliers;
    // Permanent regional demand by town x category (>1 demanded, <1 abundant).
    std::unordered_map<std::string, std::unordered_map<std::string, double>>
        regionalSpecialties;
    // Best organization reputation reduces buy prices and improves sale value.
    double reputationDiscountPerPoint{0.002};
    double maximumReputationDiscount{0.20};
    double scarcityPriceScale{0.50};
    int banditSuppressionDays{6};
    double abundanceSellScale{0.30};
    // Longest single stretch of road walkable in one command (Phase I
    // geography); longer journeys hop between waystation stops.
    int longRoadMaxLegMinutes{7200};
    // Teleport formation pricing (spirit stones per road-day of distance).
    double teleportPricePerDay{25.0};
    double teleportMemberFactor{0.5};
    double teleportPremiumFactor{2.0};
};

struct EquipmentBalance {
    // Repair cost = missing durability * max(minimum, item value / valueDivisor).
    double repairMinimumCost{1.0};
    double repairValueDivisor{20.0};
};

struct InjuryBalance {
    // A combat-hit anatomy node below this fraction of maximum integrity
    // creates a persistent injury.
    double injuryThresholdFraction{0.5};
    double criticalThresholdFraction{0.25};
    double severeThresholdFraction{0.10};
    double minorHealingHours{24.0};
    double severeHealingHours{72.0};
    double criticalHealingHours{168.0};
    // Treatment removes this fraction of the remaining healing time.
    double treatmentHealingFraction{0.5};
    // Below this limb condition a required arm cannot wield a weapon or use an
    // anatomy-dependent technique.
    double minimumLimbCondition{0.10};
    // Global severity penalty applied to defenses/speed/stamina while at
    // least one injury of that severity is active. The highest applies.
    double minorStatPenalty{0.01};
    double severeStatPenalty{0.04};
    double criticalStatPenalty{0.10};
    // Ailments (soul injuries, sickness, toxins, curses).
    double soulAilmentHours{120.0};
    double sicknessHours{48.0};
    double toxinHours{24.0};
    double ailmentFatiguePerHour{0.2};
    double curseMaxQiDrainPerDay{0.002};
    double clinicTreatmentFee{50.0};
    // Fraction of a soul ailment's remaining hours removed by clinic care.
    double clinicSoulRecoveryFraction{0.5};
    struct DoctorTierBalance {
        std::string id;
        std::string name;
        double minNodeIntegrity{0.8};
        double feeMultiplier{1.0};
    };
    std::vector<DoctorTierBalance> doctorTiers{
        {"novice", "Novice Physician", 0.80, 1.0},
        {"journeyman", "Journeyman Physician", 0.60, 2.5},
        {"adept", "Adept Physician", 0.40, 6.0},
        {"master", "Master Physician", 0.20, 15.0},
        {"grandmaster", "Grandmaster Physician", 0.01, 40.0}
    };
};

struct ActivityBalance {
    // Per-hour chance for a configured world-event interruption. Zero keeps
    // activities deterministic unless an explicit event interrupt is raised.
    double interruptionChancePerHour{0.0};
    double toolPayBonusPerPoint{0.10};
    double toolPayBonusCap{0.50};
    // Job work speed = governing attribute / baseline, clamped. At the
    // baseline a job takes its configured baseHours of clock time.
    double jobAttributeBaseline{5.0};
    double jobEfficiencyMinimum{0.25};
    double jobEfficiencyMaximum{3.0};
};

struct AffinityBalance {
    double xpBasePerLevel{10.0};
    double xpValueScale{10.0};
    double xpPerCombatUse{1.0};
    double xpPerStudyHour{1.0};
    double valueMaximum{10.0};
    // Current numeric affinity scales matching-element technique output and
    // reduces its Qi cost, with a configurable floor on the cost multiplier.
    double techniqueDamagePerPoint{0.02};
    double techniqueQiCostReductionPerPoint{0.01};
    double techniqueMinimumQiCostMultiplier{0.5};
    double xpPerEnvironmentHour{1.0};
    // Effective affinity multiplier while a severe/critical injury is unhealed.
    double injurySuppressionFactor{0.5};
    double learningSpeedGrowthPerXp{0.001};
    double comprehensionGrowthPerXp{0.001};
    double resistanceGrowthPerHit{0.005};
    double secondaryMaximum{3.0};
    // Spiritual Root composition specialization bonuses.
    double rootSpecializationNeutral{1.10};
    double rootSpecializationOne{1.50};
    double rootSpecializationTwo{1.25};
    double rootSpecializationThree{1.15};
};

struct TechniqueBalance {
    // Mastery XP needed for the next level: base + current level * scale.
    double masteryXpBasePerLevel{5.0};
    double masteryXpLevelScale{5.0};
    double masteryXpPerUse{1.0};
    double masteryXpPerTrainingHour{1.0};
    // Effective combat-stat multiplier gained per mastery level.
    double masteryStatPerLevel{0.03};
    double masterySpeedPerLevel{0.005};
    // Multiplier applied once per rank above the first.
    double rankStatMultiplier{1.20};
    // Use/training can evolve a technique to this rank. Higher ranks require
    // manual or authored content and are intentionally not automatic.
    int maxRankFromUse{2};
    int maxRankFromManual{5};
    // At maximum mastery, spirit stones can refine a form further.
    int maxRankFromRefinement{3};
    int refinementSpiritStoneCostPerRank{40};
    // Deliberate technique practice: Insight soft cap by authored technique rank.
    // Below cap: max(floor, ratio^exponent). Above: 1 + overageScale*(1 - 1/ratio).
    double trainingInsightExponent{1.5};
    double trainingInsightFloor{0.05};
    double trainingInsightOverageScale{0.5};
    double trainingInsightMasteryIncrement{2.0};
    std::vector<double> trainingInsightBenchmarks{
        8.0, 24.0, 72.0, 216.0, 648.0, 1944.0, 5832.0, 17496.0,
        52488.0, 157464.0, 472392.0, 1417176.0, 4251528.0
    };
    // Technique creation meters: cost of the next creation level.
    double creationXpBasePerLevel{20.0};
    double creationXpLevelScale{10.0};
    // Total stat budget granted per creation level spent.
    double creationBudgetPerLevel{10.0};
};

struct ExchangeBalance {
    int goldPerSpiritStone{10000};
    int maximumStonesPerTransaction{100};
};

struct CombatStyleBalance {
    // Baseline style XP per training hour before Insight scaling.
    double trainingXpBasePerHour{8.0};
    // Style XP multiplier per point of effective Insight.
    double trainingInsightScale{0.02};
    // Style XP per matching-style technique use during a spar.
    double sparXpPerMatchingUse{2.0};
    // Completion bonus for finishing a spar with the trainer style.
    double sparCompletionBonus{5.0};
    int maximumLevel{10};
};

struct CombatBalance {
    double unarmedDamage{2.0};
    // Maximum extra attack rounds granted by the round-speed ratio.
    // 0 means uncapped; default 5 bounds runaway realm-gap chains.
    int maxExtraTurns{5};
    double momentumPerPoint{0.05};
    double momentumCap{10.0};
    double momentumAttackDecay{1.0};
    double momentumDefenseGain{1.0};
    double momentumDefenseLoss{0.5};
    double momentumAttackerGain{0.5};
    double evadeMinimumDexRatio{0.5};
    double evadeMaximumChance{0.8};
    double evadeDamageFraction{0.3};
    double parryMinimumDexRatio{0.8};
    double parryMinimumStrengthRatio{0.7};
    double parryFloorRatio{0.7};
    double parryChanceFloor{0.2};
    double parryMidRatio{1.0};
    double parryChanceMid{0.4};
    double parryMaxRatio{2.0};
    double parryChanceMax{0.6};
    double parryDamageFraction{0.1};
    double parryMomentumGain{3.0};
    double quickDefenseDexRatio{0.7};
    double quickDefenseEffectiveness{0.5};
    double staggerSpeedRatio{3.0};
    double staggerStrengthRatio{0.7};
    double staggerMinimumScale{0.35};
    double staggerMaximumScale{0.95};
    double fleeFailedAttackSpeedScale{0.75};
    double fleeUncatchableSpeedRatio{1.5};
    double fleeCaughtCriticalMultiplier{2.0};
    double fleeCatchSpeedFloor{0.1};
    double fleeCatchChanceFloor{0.1};
    // Fraction of maximum Physical Stamina restored after each exchange.
    // When both fighters defend, recovery is raised by the bonus fraction.
    double staminaRecoveryFraction{0.05};
    double defenseVsDefenseStaminaBonus{0.05};
    // Head/torso targeted strikes gain this much hit chance for each full point
    // of attacker Dexterity above defender Dexterity.
    double targetedDexterityChanceScale{0.35};
    // Elemental resistance reduces matching elemental damage.
    double elementResistanceScale{0.05};
    double elementMinimumDamageMultiplier{0.5};
    // Damaged arms expose the head/torso.
    double armExposureChanceScale{0.50};
    // Torso-protected organs are nearly impossible to hit through a healthy torso.
    double internalBaseHitChance{0.01};
    // Torso spillover: hits on the torso wound heart/lungs behind it.
    double torsoSpilloverThreshold{0.40};
    double torsoSpilloverMinFraction{0.15};
    double torsoSpilloverMaxFraction{0.60};
    double torsoSpilloverChanceScale{0.50};
    // Head spillover: hits on Head/skull wound eyes/ears behind it.
    double headSpilloverThreshold{0.40};
    double headSpilloverMinFraction{0.05};
    double headSpilloverMaxFraction{0.40};
    double headSpilloverChanceScale{0.50};
    double internalExposureChanceScale{0.80};
    // Trained Parry/Evade rating contests (logistic in log rating ratio).
    double trainedParryChanceFloor{0.0};
    double trainedParryChanceCap{0.60};
    double trainedEvadeChanceFloor{0.0};
    double trainedEvadeChanceCap{0.80};
    double reactionLogisticK{1.0};
    double reactionParrySpeedWeight{0.5};
    double reactionSoulPressureSoulWeight{0.5};
    double baselinePhysicalDamage{10.0};
    double baselineSoulDamage{10.0};
    // Weak untrained physical fallbacks (fixed, no stat scaling).
    double untrainedParryChance{0.05};
    double untrainedEvadeChance{0.10};
    // Momentum flip streaks and consecutive-defense poise.
    double momentumFlipBonusPerStreak{0.05};
    int momentumFlipMaxStreak{5};
    double consecutiveDefenseBonusPerTurn{0.5};
    int consecutiveDefenseMaxTurns{5};
    // Intent reading: the observer's relevant attributes are weighted against
    // the target's ability to conceal their next move.
    double intentInsightWeight{0.35};
    double intentDivineSenseWeight{0.20};
    double intentDexterityWeight{0.20};
    double intentQiControlWeight{0.15};
    double intentEssenceWeight{0.10};
    double intentTargetDexterityWeight{0.45};
    double intentTargetSpeedWeight{0.25};
    double intentTargetPowerWeight{0.30};
    double intentInjuredConcealScale{0.70};
    double intentFleeingConcealScale{0.50};
    double intentDarkReadScale{0.50};
    // Ratio thresholds for hint tiers 1..4 (hidden below the first).
    std::vector<double> intentTierThresholds{0.55, 0.90, 1.30, 1.80};
};

struct DerivedStatBalance {
    double physicalHpBase{50.0};
    double physicalHpConstitution{8.0};
    double physicalHpStrength{2.0};
    double soulHpBase{40.0};
    double soulHpEssence{6.0};
    double soulHpDivineSense{3.0};
    double bodyDefenseConstitution{0.6};
    double bodyDefenseStrength{0.2};
    double soulDefenseDivineSense{0.7};
    double soulDefenseEssence{0.3};
    double attackSpeedDexterity{1.0};
    double attackSpeedInsight{0.1};
    double movementDexterity{0.5};
    double movementStrength{0.2};
    double qiPowerQiControl{1.0};
    double qiPowerRoot{0.2};
    double physicalStaminaMultiplier{10.0};
    double soulPowerDivineSenseWeight{0.8};
    double soulPowerEssenceWeight{0.2};
    double anatomyFloor{0.25};
};

struct FarmBalance {
    double plowHours{8.0};
    double plantHours{8.0};
    double waterHours{2.0};
    double fertilizeHours{3.0};
    double tendHours{3.0};
    double harvestHours{8.0};
    double clearHours{4.0};
    double minimumActionHours{1.0 / 6.0};
    double moistureDryPerDay{8.0};
    double rainMoisture{30.0};
    double stormMoisture{50.0};
    double snowMoisture{10.0};
    double moistureGrowthThreshold{25.0};
    double dryGrowthMultiplier{0.35};
    double wiltingMoisture{5.0};
    int neglectDaysToDeath{3};
    double baseFertility{55.0};
    double fertilityPerAmbient{10.0};
    double fertilityJitter{10.0};
    double fertilityConsumptionPerDay{0.4};
    double fertilizerCap{100.0};
    double weedGrowthPerDay{2.0};
    double weedWetBonus{1.0};
    double weedStormBonus{2.0};
    double heavyWeedThreshold{70.0};
    double tendWeedReduction{60.0};
    double tendPestReduction{50.0};
    double pestBaseChance{0.03};
    double pestWarmWetMultiplier{2.0};
    double pestGrowthPenalty{1.5};
    double seedReturnChancePerTend{0.05};
    double seedReturnChancePerFertility{0.10};
    double yieldTendBonus{0.05};
    double yieldTendCap{0.25};
    double hoeSpeedBonusPerPower{0.10};
    double hoeFertilityBonusPerPower{2.5};
    double batchConfirmationHours{8.0};
};

// Cooked-meat nourishment limits and validation anchors. Food benefit is
// scored as Qi recovery percent plus xpBenefitWeight * total granted XP;
// cooked meat must stay below maxCookedMeatBenefitOfPill of the same-tier
// alchemical pill reference.
struct FoodBalance {
    double nourishingHungerThreshold{5.0};
    bool pantrySpoilage{false};
    double maxCookedMeatBenefitOfPill{0.25};
    double xpBenefitWeight{0.5};
    std::vector<double> pillBenefitByTier{20.0, 35.0, 55.0, 90.0, 140.0};
};

struct AgingBalance {
    double physicalDebuffStartFraction{0.5};
    double physicalDebuffMaxPenalty{0.35};
    double physicalDebuffExponent{1.5};
};

struct BloodBalance {
    double noDebuffAbove{0.95};
    double moderateThreshold{0.40};
    double deathThreshold{0.20};
    double moderateMaxPenalty{0.35};
    double greatMaxPenalty{0.60};
    double referenceConstitution{10.0};
    double damageFactorMin{0.1};
    double damageFactorMax{5.0};
    double baseClotPerTick{0.5};
    double recoveryPerTick{0.2};
    double bleedProcConditionBelow{0.80};
    // Total demonic toxin load in a corpse at/above which harvesting it
    // yields demonic blood instead of generic blood.
    double demonicHarvestToxinThreshold{1.0};
};

struct AlchemyBalance {
    // Per-tier (0..4) permanent-gain caps tied to expected attribute curve.
    std::vector<double> attributeCapByTier{2.0, 6.0, 18.0, 54.0, 162.0};
    std::vector<double> maximumQiCapByTier{5.0, 20.0, 80.0, 320.0, 1280.0};
    std::vector<double> bodyTemperingCapByTier{10.0, 40.0, 160.0, 640.0, 2560.0};
    std::vector<double> bloodTemperingCapByTier{10.0, 40.0, 160.0, 640.0, 2560.0};
    std::vector<double> meridianCapByTier{0.5, 2.0, 8.0, 32.0, 128.0};
    std::vector<double> groupedGainByTier{0.5, 1.5, 4.5, 13.5, 40.5};
    double focusedMultiplier{1.4};
    double overcapToxinMultiplier{4.5};
    double overcapFallbackFraction{0.15};
    double multiTypeCureDiminish{0.25};
    double tierFor(const std::vector<double>& caps, int tier) const {
        if (caps.empty()) return 0.0;
        const int idx = tier < 0 ? 0 : (tier >= static_cast<int>(caps.size())
            ? static_cast<int>(caps.size()) - 1 : tier);
        return caps[static_cast<std::size_t>(idx)];
    }
};

struct BalanceConfig {
    CharacterBalance character;
    CultivationBalance cultivation;
    NeedsBalance needs;
    WorldBalance world;
    HazardBalance hazard;
    PerceptionBalance perception;
    TownBalance town;
    EquipmentBalance equipment;
    InjuryBalance injury;
    ActivityBalance activity;
    FarmBalance farm;
    AffinityBalance affinity;
    TechniqueBalance technique;
    ExchangeBalance exchange;
    CombatStyleBalance combatStyle;
    CombatBalance combat;
    DerivedStatBalance derived;
    MindBalance mind;
    SocialBalance social;
    TownSpaceBalance townSpace;
    SocietyBalance society;
    FoodBalance food;
    AgingBalance aging;
    BloodBalance blood;
    AlchemyBalance alchemy;

    bool load(const std::string& path, std::string& error);
};

} // namespace terra::config
