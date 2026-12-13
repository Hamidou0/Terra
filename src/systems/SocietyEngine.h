#pragma once

#include "config/BalanceConfig.h"
#include "core/Character.h"
#include "core/GameState.h"
#include "core/Rng.h"
#include "core/Society.h"
#include "registry/GameDataRegistry.h"

namespace terra::systems {

class SocietyEngine {
public:
    // Daily economy: wages flow from the town treasury to working NPCs, living
    // costs flow back, and workers restock their workplace shelves.
    struct EconomyReport {
        int wages{0};
        int taxes{0};
        int produced{0};
    };
    static EconomyReport advanceEconomy(core::GameState& state,
        const config::BalanceConfig& balance, const registry::GameDataRegistry& data);
    // Weekly organization pass: unaffiliated adults may join a local
    // organization, members accrue contribution and can be promoted, and
    // inter-organization relations drift. Returns the number of events.
    static int advanceOrganizations(core::GameState& state,
        const config::BalanceConfig& balance, const registry::GameDataRegistry& data,
        core::SeededRng& rng);
    static bool recordTask(terra::core::SocialProfile& profile, const std::string& organizationId,
                           const terra::core::OrganizationTaskOutcome& outcome);
    static void recordRelationshipEvent(terra::core::SocialProfile& profile, const std::string& characterId,
                                       const std::string& namedState, const std::string& event);
    // Adjusts affinity/familiarity and refreshes the derived named state.
    static void adjustRelationship(terra::core::SocialProfile& profile,
                                   const std::string& characterId, double affinityDelta,
                                   double familiarityDelta, long long day,
                                   const std::string& event,
                                   const std::string& stateHint = {});
    static bool isAffiliationKnown(const terra::core::OrganizationMembership& membership,
                                   bool witnessed, bool recordFound, double observerDiscover,
                                   double concealmentStrength);
    // Recomputes every membership's rank from contribution thresholds.
    static void refreshRanks(const registry::GameDataRegistry& data,
                             terra::core::Character& character);
};

} // namespace terra::systems
