#include "Inventory.h"

#include <algorithm>

namespace terra::core {

double Inventory::weight(const std::unordered_map<std::string, ItemDefinition>& catalog) const {
    double result = 0.0;
    for (const auto& stack : stacks) {
        const auto item = catalog.find(stack.itemId);
        if (item != catalog.end()) result += item->second.weight * stack.quantity;
    }
    return result;
}

bool Inventory::add(const ItemDefinition& item, int quantity) {
    if (quantity <= 0) return false;
    if (carriedWeight + item.weight * quantity > maximumWeight) return false;
    const bool durabilityItem = item.category == "weapon" || item.category == "armor";
    const int stackLimit = durabilityItem ? 1 : std::max(1, item.stackLimit);
    int remaining = quantity;
    for (auto& stack : stacks) {
        if (stack.itemId != item.id || stack.quantity >= stackLimit) continue;
        const int amount = std::min(remaining, stackLimit - stack.quantity);
        stack.quantity += amount;
        remaining -= amount;
        if (remaining == 0) return true;
    }
    while (remaining > 0) {
        const int amount = std::min(remaining, stackLimit);
        stacks.push_back({item.id, amount, std::max(1, item.maximumDurability)});
        remaining -= amount;
    }
    carriedWeight += item.weight * quantity;
    return true;
}

bool Inventory::addInstance(const ItemDefinition& item, const std::string& instanceId,
                            int durability) {
    if (instanceId.empty()) return false;
    if (carriedWeight + item.weight > maximumWeight) return false;
    for (const auto& stack : stacks)
        if (stack.instanceId == instanceId) return false;
    InventoryStack stack;
    stack.itemId = item.id;
    stack.quantity = 1;
    stack.durability = std::max(1, durability);
    stack.instanceId = instanceId;
    stacks.push_back(std::move(stack));
    carriedWeight += item.weight;
    return true;
}

bool Inventory::removeInstance(const std::string& instanceId, const std::string& itemId,
                               double unitWeight) {
    if (instanceId.empty()) return false;
    for (auto it = stacks.begin(); it != stacks.end(); ++it) {
        if (it->instanceId != instanceId || it->itemId != itemId) continue;
        stacks.erase(it);
        carriedWeight = std::max(0.0, carriedWeight - unitWeight);
        return true;
    }
    return false;
}

bool Inventory::remove(const std::string& itemId, int quantity, double unitWeight) {
    if (quantity <= 0) return false;
    int available = 0;
    for (const auto& stack : stacks) if (stack.itemId == itemId) available += stack.quantity;
    if (available < quantity) return false;
    int remaining = quantity;
    for (auto it = stacks.begin(); it != stacks.end() && remaining > 0;) {
        if (it->itemId != itemId) { ++it; continue; }
        const int amount = std::min(remaining, it->quantity);
        it->quantity -= amount;
        remaining -= amount;
        if (it->quantity == 0) it = stacks.erase(it); else ++it;
    }
    carriedWeight = std::max(0.0, carriedWeight - unitWeight * quantity);
    return true;
}

bool Inventory::equip(const std::string& slot, const std::string& itemId,
                      const std::unordered_map<std::string, ItemDefinition>& catalog) {
    const auto item = catalog.find(itemId);
    if (item == catalog.end() || (item->second.category != "armor" && item->second.category != "weapon")) return false;
    const bool owned = std::any_of(stacks.begin(), stacks.end(), [&itemId](const auto& stack) {
        return stack.itemId == itemId && stack.quantity > 0;
    });
    if (!owned) return false;
    equipmentSlots[slot] = itemId;
    return true;
}

} // namespace terra::core
