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

// Non-physical afflictions: soul injuries, sickness, toxins/venom, and
// curses. Kinds: "soul", "sickness", "toxin", "curse". hoursRemaining < 0
// means permanent until cured (curses). cureTag matches item/clinic cures:
// "soul_elixir", "detox", "heavenly_medicine", "clinic".
struct Ailment {
    std::string id;
    std::string kind;
    InjurySeverity severity{InjurySeverity::Minor};
    double hoursRemaining{0.0};
    double totalHours{0.0};
    std::string source;
    std::string cureTag;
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
