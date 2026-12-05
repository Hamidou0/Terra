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

std::string Inventory::newInstanceId(const std::string& itemId) {
    return itemId + "#" + std::to_string(nextInstanceSerial++);
}

const InventoryStack* Inventory::stackFor(const std::string& identifier) const {
    for (const auto& stack : stacks) {
        if (stack.instanceId == identifier || stack.itemId == identifier)
            return &stack;
    }
    return nullptr;
}

InventoryStack* Inventory::stackFor(const std::string& identifier) {
    for (auto& stack : stacks) {
        if (stack.instanceId == identifier || stack.itemId == identifier)
            return &stack;
    }
    return nullptr;
}

bool Inventory::add(const ItemDefinition& item, int quantity) {
    if (quantity <= 0) return false;
    if (carriedWeight + item.weight * quantity > maximumWeight) return false;
    const bool durabilityItem = item.category == "weapon" || item.category == "armor";
    const bool requiresInstance = durabilityItem || item.stackLimit <= 1;
    const int stackLimit = durabilityItem ? 1 : std::max(1, item.stackLimit);
    int remaining = quantity;
    if (!requiresInstance) {
        for (auto& stack : stacks) {
            if (!stack.instanceId.empty() || stack.itemId != item.id ||
                stack.quantity >= stackLimit)
                continue;
            const int amount = std::min(remaining, stackLimit - stack.quantity);
            stack.quantity += amount;
            remaining -= amount;
            if (remaining == 0) {
                carriedWeight += item.weight * quantity;
                return true;
            }
        }
    }
    while (remaining > 0) {
        const int amount = requiresInstance ? 1 : std::min(remaining, stackLimit);
        InventoryStack stack;
        stack.itemId = item.id;
        stack.quantity = amount;
        stack.durability = std::max(1, item.maximumDurability);
        if (requiresInstance) stack.instanceId = newInstanceId(item.id);
        stacks.push_back(std::move(stack));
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
    for (const auto& stack : stacks)
        if (stack.itemId == itemId) available += stack.quantity;
    if (available < quantity) return false;
    int remaining = quantity;
    // Prefer ordinary stackable piles before consuming instance-bearing
    // stacks, but allow explicit item-level consumption such as eating a
    // crafted pill or using a non-stackable consumable.
    for (int pass = 0; pass < 2 && remaining > 0; ++pass) {
        for (auto it = stacks.begin(); it != stacks.end() && remaining > 0;) {
            const bool instance = !it->instanceId.empty();
            if (it->itemId != itemId || (pass == 0 && instance) || (pass == 1 && !instance)) {
                ++it;
                continue;
            }
            const int amount = std::min(remaining, it->quantity);
            it->quantity -= amount;
            remaining -= amount;
            if (it->quantity == 0) it = stacks.erase(it); else ++it;
        }
    }
    carriedWeight = std::max(0.0, carriedWeight - unitWeight * quantity);
    return true;
}

bool Inventory::equip(const std::string& slot, const std::string& identifier,
                      const std::unordered_map<std::string, ItemDefinition>& catalog) {
    const InventoryStack* target = stackFor(identifier);
    if (!target || target->quantity <= 0) return false;
    const auto item = catalog.find(target->itemId);
    if (item == catalog.end() ||
        (item->second.category != "armor" && item->second.category != "weapon"))
        return false;
    equipmentSlots[slot] = identifier;
    return true;
}

} // namespace terra::core
