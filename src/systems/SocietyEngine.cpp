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

void SocietyEngine::refreshRanks(const registry::GameDataRegistry& data,
                                 terra::core::Character& character) {
    for (auto& membership : character.society.memberships) {
        const registry::OrganizationDefinition* organization = nullptr;
        for (const auto& candidate : data.organizations())
            if (candidate.id == membership.organizationId) organization = &candidate;
        if (organization == nullptr) continue;
        std::string bestRank = membership.rankId;
        double bestMinimum = -1.0;
        for (const auto& rank : organization->ranks) {
            if (rank.minimumContribution <= membership.contribution &&
                rank.minimumContribution > bestMinimum) {
                bestMinimum = rank.minimumContribution;
                bestRank = rank.id;
            }
        }
        if (!bestRank.empty()) membership.rankId = bestRank;
    }
}

bool SocietyEngine::isAffiliationKnown(const terra::core::OrganizationMembership& membership,
                                      bool witnessed, bool recordFound, double observerDiscover,
                                      double concealmentStrength) {
    if (witnessed || recordFound) return true;
    // Concealment raises the bar; overwhelming perception still sees through.
    const double threshold = membership.affiliationConcealed
        ? concealmentStrength * 2.0 : concealmentStrength;
    return observerDiscover > threshold;
}

} // namespace terra::systems
