#pragma once

#include <imgui.h>
#include <string>

namespace terra::ui {

struct InitiativeSide {
    const char* name{};
    double speed{0.0};
    double momentum{0.0};
};

// Compact round/phase strip with both fighters' raw speed and momentum.
// fasterIndex: -1 unresolved, 0 left, 1 right.
void initiativeBar(const char* id, int round, const char* phase, int fasterIndex,
                   const InitiativeSide& left, const InitiativeSide& right);

struct CombatForecast {
    const char* leftName{};
    const char* rightName{};
    double leftSpeed{0.0};
    double rightSpeed{0.0};
    double leftMomentum{0.0};
    double rightMomentum{0.0};
    int fasterIndex{-1};
    int round{0};
    const char* phase{};
    bool hasTarget{false};
    const char* targetName{};
    double hitChance{0.0};
    double targetSpeedMultiplier{1.0};
};

// Right-hand forecast inspector: raw speed edge, momentum, pending strike, and
// the current target's hit/speed modifiers.
void combatForecastPanel(const char* id, const CombatForecast& forecast);

enum class CombatLogStyle {
    Normal,
    Failure,
    Header,
    VerboseTitle,
    VerboseBody
};

// Shared combat-log line rendering so Sparring and Debug Combat present
// verbose detail blocks with the same hierarchy and wrapping.
void combatLogLine(const std::string& text, CombatLogStyle style);

} // namespace terra::ui
