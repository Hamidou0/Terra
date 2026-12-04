#pragma once

#include "config/BalanceConfig.h"
#include "core/Character.h"
#include "core/Combat.h"
#include "registry/GameDataRegistry.h"

namespace terra::systems {

struct PerceptionProfile {
    int insight{0};
    int divineSense{0};
    bool outclassed{false};
    bool seeEnemyHp{false};
    bool seeExternalAnatomy{false};
    bool seeInternalAnatomy{false};
    bool seeTechniqueDetails{false};
    bool seeMagicalDetails{false};
};

// Insight reveals mundane detail; Divine Sense contributes to Qi/magic and
// internal anatomy. Much stronger opponents stay concealed regardless.
class PerceptionEngine {
public:
    PerceptionEngine(const registry::GameDataRegistry& data,
                     const config::BalanceConfig& balance);

    PerceptionProfile evaluate(const core::Character& observer,
                               double observerPower,
                               const core::Combatant& target) const;

private:
    const registry::GameDataRegistry& data_;
    const config::BalanceConfig& balance_;
};

} // namespace terra::systems
