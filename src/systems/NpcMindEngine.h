#pragma once

#include "config/BalanceConfig.h"
#include "core/GameState.h"
#include "registry/GameDataRegistry.h"

#include <string>

namespace terra::systems {

struct MindDecision {
    std::string intent; // eat, sleep, treat, work, teach, serve, guard, cultivate, socialize, rest
    double score{0.0};
};

// Needs-driven NPC minds (Phase M): utility scoring over drives/needs.
// Pure decisions only — GameSession applies the chosen action's effects.
class NpcMindEngine {
public:
    NpcMindEngine(const registry::GameDataRegistry& data,
                  const config::BalanceConfig& balance);

    MindDecision evaluate(const core::GameState& state, const core::Npc& npc,
                          long long day, int hour) const;

    // Stable personality assignment from role/realm/workplace (see header).
    static std::string deriveDrive(const std::string& occupation, int realmTier,
                                   const std::string& workplaceServiceType,
                                   bool hasFamily);

private:
    const registry::GameDataRegistry& data_;
    const config::BalanceConfig& balance_;
};

} // namespace terra::systems
