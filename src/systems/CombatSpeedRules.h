#pragma once

#include "config/BalanceConfig.h"
#include "core/Character.h"
#include "registry/GameDataRegistry.h"
#include "registry/ItemRegistry.h"

namespace terra::systems {

struct CombatSpeedBreakdown {
    double baseAttackSpeed{0.1};
    double weaponFactor{1.0};
    double movementFactor{1.0};
    double roundSpeed{0.1};
};

// Shared round-speed and extra-turn rules used by manual, auto, group, and
// debug combat. Weapon and movement multipliers apply once to derived attack
// speed; momentum and per-technique speed do not participate in extra turns.
class CombatSpeedRules {
public:
    static double weaponSpeedFactor(const core::Character& character,
                                    const registry::GameDataRegistry& data,
                                    const registry::ItemRegistry* items,
                                    const config::BalanceConfig& balance);

    static double movementRoundSpeedFactor(const core::Character& character,
                                           const registry::GameDataRegistry& data,
                                           const registry::ItemRegistry* items,
                                           const config::BalanceConfig& balance);

    static CombatSpeedBreakdown evaluate(const core::Character& character,
                                         const registry::GameDataRegistry& data,
                                         const registry::ItemRegistry* items,
                                         const config::BalanceConfig& balance,
                                         double baseAttackSpeed);

    // Extra attack rounds granted to the faster side. maxExtraTurns == 0 is
    // uncapped; values below 0 are treated as 0.
    static int extraTurnsForSpeeds(double fasterSpeed, double slowerSpeed,
                                   int maxExtraTurns);
};

} // namespace terra::systems
