#pragma once

#include <string>
#include <vector>

namespace terra::core {

enum class OrganizationType { Clan, Sect, Guild, Other };

struct Relationship {
    std::string otherCharacterId;
    std::string namedState{"acquaintance"};
    std::vector<std::string> rememberedEvents;
};

struct OrganizationMembership {
    std::string organizationId;
    OrganizationType type{OrganizationType::Other};
    std::string rankId;
    double service{};
    double reputation{};
    double contribution{};
    double loyalty{};
    bool affiliationConcealed{false};
};

struct SocialProfile {
    std::vector<Relationship> relationships;
    std::vector<OrganizationMembership> memberships;
};

struct OrganizationTaskOutcome {
    double service{};
    double reputation{};
    double contribution{};
    double loyalty{};
    std::string eventDescription;
};

} // namespace terra::core
