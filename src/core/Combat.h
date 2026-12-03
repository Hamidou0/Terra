#pragma once

#include <string>

namespace terra::core {

struct Combatant {
    std::string name;
    double physicalHp{100.0};
    double maximumPhysicalHp{100.0};
    double soulHp{100.0};
    double maximumSoulHp{100.0};
    double bodyDefense{5.0};
    double soulDefense{5.0};
    double strength{5.0};
    double speed{5.0};
    double physicalStamina{100.0};
    double currentQi{10.0};
    bool alive{true};
};

enum class CombatAction { Attack, Defend, Evade, Parry, QuickDefense, Endure, Flee };

struct CombatResult {
    std::string message;
    double physicalDamage{};
    double soulDamage{};
    bool combatEnded{};
    bool playerEscaped{};
};

} // namespace terra::core
