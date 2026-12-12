#pragma once

#include "config/BalanceConfig.h"
#include "core/GameState.h"
#include "registry/GameDataRegistry.h"
#include "registry/ItemRegistry.h"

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
                  const registry::ItemRegistry& items,
                  const config::BalanceConfig& balance);

    MindDecision evaluate(const core::GameState& state, const core::Npc& npc,
                          long long day, int hour) const;

    // Autonomous-society plans: build a short intention chain for an intent and
    // return the action of the current step (advancing the plan). Survival
    // intents override a stale or unrelated plan.
    static core::NpcPlanState buildPlan(const core::Npc& npc, const std::string& intent,
                                        long long day, int hour, int maxSteps);
    static std::string nextPlanAction(core::Npc& npc, const std::string& fallbackIntent,
                                      long long day, int hour, int maxSteps);

    // Stable personality assignment from role/realm/workplace (see header).
    static std::string deriveDrive(const std::string& occupation, int realmTier,
                                   const std::string& workplaceServiceType,
                                   bool hasFamily);
    // Death ripple (Phase M3): grief for kin, inheritance to spouse/children.
    // Natural/exhaustion deaths only — player kills route loot to the pile.
    static void applyDeathRipple(core::GameState& state, const core::Npc& deceased,
                                 const registry::ItemRegistry& items);

private:
    const registry::GameDataRegistry& data_;
    const registry::ItemRegistry& items_;
    const config::BalanceConfig& balance_;
};

} // namespace terra::systems
