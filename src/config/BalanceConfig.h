#pragma once

#include <string>
#include <unordered_map>

namespace terra::config {

// Every tunable coefficient used by the rules engines lives here and in
// data/balance.json. Implementation code must not grow new balance constants.
struct CharacterBalance {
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
};

struct CultivationBalance {
    double meditationBaseRate{0.001};
    double meditationAmbientScale{0.01};
    double meditationRootBaseline{0.5};
    double meditationRootDivisor{10.0};
    double meditationControlBaseline{0.5};
    double meditationControlDivisor{10.0};
    double passiveQiExperiencePerDay{0.0001};
    double passiveEssenceBaseline{1.0};
    double passiveEssenceDivisor{10.0};
    double qiRecoveryRootBase{0.02};
    double qiRecoveryRootValueScale{0.01};
    double qiRecoveryControlBaseline{0.5};
    double qiRecoveryControlDivisor{10.0};
    double combatRecoveryFactor{24.0};
    double breakthroughInsightBaseline{0.75};
    double breakthroughInsightDivisor{20.0};
    double breakthroughRootBaseline{0.75};
    double breakthroughRootDivisor{20.0};
    double breakthroughMinimumChance{0.01};
    double breakthroughMaximumChance{0.99};
    double failedBreakthroughMaxQiLossFraction{0.05};
    double attributeXpBasePerLevel{10.0};
    double attributeXpValueScale{10.0};
};

struct CombatBalance {
    double unarmedDamage{2.0};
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

struct BalanceConfig {
    CharacterBalance character;
    CultivationBalance cultivation;
    CombatBalance combat;
    DerivedStatBalance derived;

    bool load(const std::string& path, std::string& error);
};

} // namespace terra::config
