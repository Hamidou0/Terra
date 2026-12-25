#pragma once

#include "config/BalanceConfig.h"
#include "core/Character.h"

namespace terra::systems {

// Single modifier pipeline helpers (blood/toxin plan §3.2): needs x aging
// (physical only) x blood (all attributes), applied exactly once by
// core::effectiveAttributeValue / weightedOutput. These wrap the core
// inline formulas with balance.json values.
core::CharacterModifierParams modifierParams(const config::BalanceConfig& balance);
double agingFactor(const core::Character& character, const config::BalanceConfig& balance);
double bloodFactor(const core::Character& character, const config::BalanceConfig& balance);
double bloodFactorForPercent(double percent, const config::BalanceConfig& balance);
bool bloodLethal(double percent, const config::BalanceConfig& balance);

} // namespace terra::systems
