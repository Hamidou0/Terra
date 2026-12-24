#pragma once

#include "config/BalanceConfig.h"
#include "core/Character.h"
#include "core/Combat.h"
#include "registry/GameDataRegistry.h"

#include <string>
#include <unordered_map>

namespace terra::systems {

struct DerivedStats {
    double maximumPhysicalHp{};
    double maximumSoulHp{};
    // Summary defense values for sheets/perception; combat resolves defense
    // from the targeted node and its own armor coverage.
    double bodyDefense{};
    double soulDefense{};
    std::unordered_map<std::string, double> anatomyBodyDefense;
    std::unordered_map<std::string, double> anatomySoulDefense;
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
    // Optional item catalog so makeCombatant can apply weapon and movement
    // round-speed multipliers. Without it, combatant.speed stays base speed.
    void bindItems(const registry::ItemRegistry* items) { items_ = items; }

    DerivedStats compute(const core::Character& character) const;
    core::Combatant makeCombatant(core::Character& character, const std::string& name) const;
    // Live per-node defense values driven by node health-derived Constitution,
    // Strength output, allocation, and current condition.
    double nodeBodyDefense(const core::Character& character, const std::string& nodeId) const;
    double nodeSoulDefense(const core::Character& character, const std::string& nodeId) const;

private:
    const registry::GameDataRegistry& data_;
    const config::BalanceConfig& balance_;
    const registry::ItemRegistry* items_{nullptr};
};

} // namespace terra::systems
