#pragma once

#include <string>
#include <unordered_map>
#include <vector>
#include "core/Cultivation.h"
#include "core/Inventory.h"

namespace terra::core {

struct AttributeState {
    std::string id;
    std::string name;
    double value{};
    std::string potentialGrade;
    double experience{};
};

struct AffinityState {
    std::string elementId;
    std::string grade;
    double currentValue{};
    double experience{};
    double learningSpeed{1.0};
    double resistance{1.0};
    double comprehension{1.0};
};

struct SpiritualRootState {
    std::string grade;
    double currentValue{};
    bool neutral{true};
    std::vector<std::string> elementalLeanings;
};

struct Character {
    std::string name{"New Cultivator"};
    std::string raceId;
    std::string raceName;
    std::string subraceId;
    std::string subraceName;
    std::string backgroundId;
    std::string backgroundName;
    int age{18};
    int rerollsRemaining{3};
    std::unordered_map<std::string, AttributeState> attributes;
    std::unordered_map<std::string, AffinityState> affinities;
    SpiritualRootState spiritualRoot;
    CultivationState cultivation;
    Inventory inventory;
    std::vector<std::string> learnedCombatSkills;
};

} // namespace terra::core
