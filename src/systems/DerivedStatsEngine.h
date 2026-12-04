#pragma once

#include "config/BalanceConfig.h"
#include "core/Character.h"
#include "core/Combat.h"
#include "registry/GameDataRegistry.h"

#include <string>

namespace terra::systems {

struct DerivedStats {
    double maximumPhysicalHp{};
    double maximumSoulHp{};
    double bodyDefense{};
    double soulDefense{};
    double attackSpeed{};
    double movementSpeed{};
    double qiPower{};
    double soulPower{};
    double physicalStamina{};
    double qiRecoveryPerRound{};
    double anatomyEfficiency{1.0};
};

class DerivedStatsEngine {
public:
    DerivedStatsEngine(const registry::GameDataRegistry& data, const config::BalanceConfig& balance);

    DerivedStats compute(const core::Character& character) const;
    core::Combatant makeCombatant(core::Character& character, const std::string& name) const;

private:
    const registry::GameDataRegistry& data_;
    const config::BalanceConfig& balance_;
};

} // namespace terra::systems
