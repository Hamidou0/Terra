#pragma once

#include <string>

namespace terra::core {

enum class InjurySeverity { Minor, Severe, Critical };

struct Injury {
    std::string id;
    std::string type;
    std::string anatomyNode;
    InjurySeverity severity{InjurySeverity::Minor};
    double healingHoursRemaining{0.0};
    double totalHealingHours{0.0};
    bool requiresTreatment{false};
    bool treated{false};
    std::string description;
};

inline const char* injurySeverityId(InjurySeverity severity) {
    switch (severity) {
    case InjurySeverity::Minor: return "minor";
    case InjurySeverity::Severe: return "severe";
    case InjurySeverity::Critical: return "critical";
    }
    return "minor";
}

inline InjurySeverity injurySeverityFromId(const std::string& id) {
    if (id == "severe") return InjurySeverity::Severe;
    if (id == "critical") return InjurySeverity::Critical;
    return InjurySeverity::Minor;
}

} // namespace terra::core
