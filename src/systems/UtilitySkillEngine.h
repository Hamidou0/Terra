#pragma once

#include "config/BalanceConfig.h"
#include "core/Character.h"
#include "registry/GameDataRegistry.h"

namespace terra::systems {

// Utility arts (Phase H): per-skill proficiency accumulated through use,
// plus the mechanical effects skills exert on prices, concealment,
// pacification, and activity interruption.
class UtilitySkillEngine {
public:
    UtilitySkillEngine(const registry::GameDataRegistry& data,
                       const config::BalanceConfig& balance);

    void award(core::Character& character, const std::string& skillId, double amount) const;
    int level(const core::Character& character, const std::string& skillId) const;
    // 0..0.20 buy-price discount from Charm proficiency (and sell bonus).
    double charmPriceFactor(const core::Character& character) const;
    // Stealth + Illusion proficiency, for detection/resistance checks.
    int concealmentLevel(const core::Character& character) const;
    double pacifyChance(const core::Character& character, int animalTier) const;
    // Multiplier on the configured per-hour interruption chance.
    double interruptionFactor(const core::Character& character) const;

private:
    const registry::GameDataRegistry& data_;
    const config::BalanceConfig& balance_;
};

} // namespace terra::systems
