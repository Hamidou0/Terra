#pragma once

#include <string>
#include <unordered_map>
#include <vector>

namespace terra::core {

enum class OrganizationType { Clan, Sect, Guild, Other };

struct Relationship {
    std::string otherCharacterId;
    // Derived social state. Kept separate from the event text so a gift or a
    // quarrel does not overwrite the underlying tie.
    std::string namedState{"acquaintance"};
    std::vector<std::string> rememberedEvents;
    // Accumulated sentiment (-100 hostile .. 100 devoted) and how well the two
    // people know one another (0..100).
    double affinity{0.0};
    double familiarity{0.0};
    long long lastInteractionDay{-1};
    std::string lastEvent;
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
    // Promotion and task history.
    std::vector<std::string> completedTaskIds;
    std::unordered_map<std::string, long long> taskCooldownDays;
    std::vector<std::string> promotionTaskIds;
    std::vector<std::string> promotionCompletedTaskIds;
    std::vector<std::string> rankHistory;
    long long lastPromotionDay{-1};
    long long lastTaskDay{-1};
    long long lastStipendDay{-1};
    // Rival scrutiny and exposure. Heat rises from visible service.
    double rivalHeat{0.0};
    bool affiliationExposed{false};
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
