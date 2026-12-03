#include "SocietyEngine.h"

#include <algorithm>

namespace terra::systems {

bool SocietyEngine::recordTask(terra::core::SocialProfile& profile, const std::string& organizationId,
                               const terra::core::OrganizationTaskOutcome& outcome) {
    const auto found = std::find_if(profile.memberships.begin(), profile.memberships.end(),
        [&organizationId](const auto& item) { return item.organizationId == organizationId; });
    if (found == profile.memberships.end()) return false;
    found->service = std::max(0.0, found->service + outcome.service);
    found->reputation = std::max(0.0, found->reputation + outcome.reputation);
    found->contribution = std::max(0.0, found->contribution + outcome.contribution);
    found->loyalty = std::max(0.0, found->loyalty + outcome.loyalty);
    return true;
}

void SocietyEngine::recordRelationshipEvent(terra::core::SocialProfile& profile,
                                             const std::string& characterId,
                                             const std::string& namedState,
                                             const std::string& event) {
    auto found = std::find_if(profile.relationships.begin(), profile.relationships.end(),
        [&characterId](const auto& relation) { return relation.otherCharacterId == characterId; });
    if (found == profile.relationships.end()) {
        profile.relationships.push_back({characterId, namedState, {event}});
        return;
    }
    found->namedState = namedState;
    found->rememberedEvents.push_back(event);
}

bool SocietyEngine::isAffiliationKnown(const terra::core::OrganizationMembership& membership,
                                      bool witnessed, bool recordFound, double observerDiscover,
                                      double concealmentStrength) {
    if (witnessed || recordFound) return true;
    return observerDiscover > concealmentStrength && !membership.affiliationConcealed;
}

} // namespace terra::systems
