#pragma once

#include "core/Society.h"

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
};

} // namespace terra::systems
