#include "systems/CharacterModifiers.h"

namespace terra::systems {

core::CharacterModifierParams modifierParams(const config::BalanceConfig& balance) {
    core::CharacterModifierParams params;
    params.agingStartFraction = balance.aging.physicalDebuffStartFraction;
    params.agingMaxPenalty = balance.aging.physicalDebuffMaxPenalty;
    params.agingExponent = balance.aging.physicalDebuffExponent;
    params.bloodNoDebuffAbove = balance.blood.noDebuffAbove;
    params.bloodModerateThreshold = balance.blood.moderateThreshold;
    params.bloodDeathThreshold = balance.blood.deathThreshold;
    params.bloodModerateMaxPenalty = balance.blood.moderateMaxPenalty;
    params.bloodGreatMaxPenalty = balance.blood.greatMaxPenalty;
    return params;
}

double agingFactor(const core::Character& character, const config::BalanceConfig& balance) {
    return core::agingPhysicalFactor(character, modifierParams(balance));
}

double bloodFactor(const core::Character& character, const config::BalanceConfig& balance) {
    return core::bloodAttributeFactor(character, modifierParams(balance));
}

double bloodFactorForPercent(double percent, const config::BalanceConfig& balance) {
    return core::bloodFactorFromPercent(percent, modifierParams(balance));
}

bool bloodLethal(double percent, const config::BalanceConfig& balance) {
    return percent < balance.blood.deathThreshold;
}

} // namespace terra::systems
