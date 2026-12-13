#pragma once

#include "config/BalanceConfig.h"
#include "core/GameState.h"
#include "core/Rng.h"
#include "registry/GameDataRegistry.h"

#include <string>

namespace terra::systems {

// Lightweight social web for NPCs. Pairing is venue- and affinity-aware;
// encounters adjust relationships, gossip changes opinions, and mentorship and
// courtship grow out of repeated ties.
class NpcSocialEngine {
public:
    struct Result {
        bool occurred{false};
        bool notable{false};
        std::string description;
    };

    // Off-duty leisure destination: a building id in the NPC's town, or home.
    static std::string leisureVenue(const core::Npc& npc,
                                    const registry::TownDefinition& town,
                                    int hour, long long day);

    // Best partner in the same venue/town, or nullptr.
    static core::Npc* choosePartner(core::GameState& state, core::Npc& npc,
                                    long long day);

    static Result socialize(core::GameState& state, core::Npc& first,
                            core::Npc& second, const config::BalanceConfig& balance,
                            long long day);

    // Monthly courtship: singles with mutual affinity may court and marry.
    static int advanceCourtship(core::GameState& state, long long day,
                                core::SeededRng& rng);

    // Monthly mentorship assignment for younger/lower-realm NPCs.
    static int assignMentors(core::GameState& state, long long day,
                             core::SeededRng& rng);
    // Weekly arena exhibition between two capable NPCs in the current town.
    static int advancePublicBout(core::GameState& state, long long day,
                                 core::SeededRng& rng);
};

} // namespace terra::systems
