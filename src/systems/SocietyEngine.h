#pragma once

#include "core/Character.h"
#include "core/Society.h"
#include "registry/GameDataRegistry.h"

namespace terra::systems {

class SocietyEngine {
public:
    static bool recordTask(terra::core::SocialProfile& profile, const std::string& organizationId,
                           const terra::core::OrganizationTaskOutcome& outcome);
    static void recordRelationshipEvent(terra::core::SocialProfile& profile, const std::string& characterId,
                                       const std::string& namedState, const std::string& event);
    static bool isAffiliationKnown(const terra::core::OrganizationMembership& membership,
                                   bool witnessed, bool recordFound, double observerDiscover,
                                   double concealmentStrength);
    // Recomputes every membership's rank from contribution thresholds.
    static void refreshRanks(const registry::GameDataRegistry& data,
                             terra::core::Character& character);
};

} // namespace terra::systems
