#pragma once

#include <string>
#include <unordered_map>
#include <vector>

namespace terra::core {

struct ItemDefinition {
    std::string id;
    std::string name;
    std::string category;
    std::string description;
    int stackLimit{1};
    double weight{};
    int value{};
    std::unordered_map<std::string, double> stats;
    // Typed breakthrough aid: reduces the next breakthrough's difficulty.
    double breakthroughDifficultyReduction{0.0};
    std::string grantedSkillId;
    std::string skillRole;
};

struct InventoryStack {
    std::string itemId;
    int quantity{};
    int durability{};
};

struct Inventory {
    double maximumWeight{100.0};
    double carriedWeight{0.0};
    std::vector<InventoryStack> stacks;
    std::unordered_map<std::string, std::string> equipmentSlots;

    double weight(const std::unordered_map<std::string, ItemDefinition>& catalog) const;
    bool add(const ItemDefinition& item, int quantity);
    bool remove(const std::string& itemId, int quantity, double unitWeight);
    bool equip(const std::string& slot, const std::string& itemId,
               const std::unordered_map<std::string, ItemDefinition>& catalog);
};

} // namespace terra::core
