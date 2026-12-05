#include "EquipmentEngine.h"

#include <algorithm>
#include <cmath>

namespace terra::systems {
namespace {
bool isEquipmentCategory(const std::string& category) {
    return category == "weapon" || category == "armor";
}
}

EquipmentEngine::EquipmentEngine(const registry::GameDataRegistry& data,
                                 const registry::ItemRegistry& items,
                                 const config::BalanceConfig& balance)
    : data_(data), items_(items), balance_(balance) {}

double EquipmentEngine::itemStat(const core::ItemDefinition& item, const char* key) const {
    const auto found = item.stats.find(key);
    return found == item.stats.end() ? 0.0 : found->second;
}

double EquipmentEngine::weaponPhysical(const core::ItemDefinition& item) const {
    return item.physicalDamage > 0.0 ? item.physicalDamage : itemStat(item, "physicalDamage");
}

double EquipmentEngine::weaponSoul(const core::ItemDefinition& item) const {
    return item.soulDamage > 0.0 ? item.soulDamage : itemStat(item, "soulDamage");
}

std::vector<std::string> EquipmentEngine::slotsFor(const core::ItemDefinition& item) const {
    if (!item.equipmentSlots.empty()) return item.equipmentSlots;
    if (item.category == "weapon") return {"main_hand"};
    if (item.category == "armor") return {"body"};
    return {};
}

EquipmentEvaluation EquipmentEngine::evaluate(const core::Character& character,
                                              const core::ItemDefinition& item) const {
    EquipmentEvaluation result;
    if (item.attributeRequirements.empty()) return result;
    bool missing = false;
    bool belowHalf = false;
    for (const auto& [attributeId, required] : item.attributeRequirements) {
        const double actual = core::effectiveAttributeValue(character, attributeId);
        if (actual + 1.0e-9 < required) missing = true;
        if (actual + 1.0e-9 < required * 0.5) belowHalf = true;
    }
    if (!missing) return result;
    if (item.magical || belowHalf) {
        result.effectiveness = EquipmentEffectiveness::Unusable;
        result.multiplier = 0.0;
        result.reason = item.magical
            ? "Magical item requirements are not met."
            : "A required attribute is below half its requirement.";
        return result;
    }
    result.effectiveness = EquipmentEffectiveness::Reduced;
    result.multiplier = 1.0 / 3.0;
    result.reason = "Physical requirements are partially unmet; item works at one-third strength.";
    return result;
}

bool EquipmentEngine::equip(core::Character& character, const std::string& slot,
                            const std::string& itemId, std::string& error) const {
    const auto found = items_.items().find(itemId);
    if (found == items_.items().end() || !isEquipmentCategory(found->second.category)) {
        error = "That item cannot be equipped.";
        return false;
    }
    const auto allowed = slotsFor(found->second);
    if (std::find(allowed.begin(), allowed.end(), slot) == allowed.end()) {
        error = "That slot is not valid for " + found->second.name + ".";
        return false;
    }
    int durability = 0;
    for (const auto& stack : character.inventory.stacks) {
        if (stack.itemId == itemId && stack.quantity > 0) {
            durability = stack.durability;
            break;
        }
    }
    if (durability <= 0) {
        error = found->second.name + " is broken and must be repaired before use.";
        return false;
    }
    for (const auto& [equippedSlot, equippedId] : character.inventory.equipmentSlots) {
        if (equippedSlot != slot && equippedId == itemId) {
            error = "That item is already equipped in " + equippedSlot + ".";
            return false;
        }
    }
    const auto occupied = character.inventory.equipmentSlots.find(slot);
    if (occupied != character.inventory.equipmentSlots.end() && occupied->second != itemId) {
        error = "That slot already holds " + occupied->second + "; unequip it or use Swap first.";
        return false;
    }
    if (evaluate(character, found->second).effectiveness == EquipmentEffectiveness::Unusable) {
        error = "The character cannot use " + found->second.name + ".";
        return false;
    }
    if (anatomyCondition(character, found->second) < balance_.injury.minimumLimbCondition) {
        error = found->second.name + " cannot be wielded: a required limb is too injured.";
        return false;
    }
    character.inventory.equipmentSlots[slot] = itemId;
    return true;
}

bool EquipmentEngine::unequip(core::Character& character, const std::string& slot,
                              std::string& error) const {
    const auto found = character.inventory.equipmentSlots.find(slot);
    if (found == character.inventory.equipmentSlots.end()) {
        error = "Nothing is equipped in that slot.";
        return false;
    }
    character.inventory.equipmentSlots.erase(found);
    return true;
}

const core::ItemDefinition* EquipmentEngine::equipped(const core::Character& character,
                                                      const std::string& slot) const {
    const auto found = character.inventory.equipmentSlots.find(slot);
    if (found == character.inventory.equipmentSlots.end()) return nullptr;
    const auto item = items_.items().find(found->second);
    return item == items_.items().end() ? nullptr : &item->second;
}

double EquipmentEngine::anatomyCondition(const core::Character& character,
                                         const core::ItemDefinition& item) const {
    if (item.requiredAnatomy.empty()) return 1.0;
    double condition = 1.0;
    for (const auto& nodeId : item.requiredAnatomy) {
        const auto node = character.anatomy.nodes.find(nodeId);
        if (node == character.anatomy.nodes.end()) return 0.0;
        const double maximum = std::max(0.001, node->second.maximumIntegrity);
        condition = std::min(condition,
            std::clamp(node->second.integrity / maximum, 0.0, 1.0));
    }
    return condition;
}

int EquipmentEngine::repairCost(const core::Character& character,
                                const std::string& itemId) const {
    const auto found = items_.items().find(itemId);
    if (found == items_.items().end()) return 0;
    int durability = 0;
    for (const auto& stack : character.inventory.stacks) {
        if (stack.itemId == itemId) { durability = stack.durability; break; }
    }
    const int missing = std::max(0, found->second.maximumDurability - durability);
    if (missing <= 0) return 0;
    const int perPoint = std::max(1, static_cast<int>(std::lround(
        std::max(balance_.equipment.repairMinimumCost,
            found->second.value / balance_.equipment.repairValueDivisor))));
    return missing * perPoint;
}

bool EquipmentEngine::repair(core::Character& character, const std::string& itemId,
                             std::string& message) const {
    const auto found = items_.items().find(itemId);
    if (found == items_.items().end()) {
        message = "That item is not registered.";
        return false;
    }
    const int cost = repairCost(character, itemId);
    if (cost <= 0) {
        message = found->second.name + " is already at full durability.";
        return false;
    }
    if (character.spiritStones < cost) {
        message = "Repair costs " + std::to_string(cost) + " spirit stones; not enough available.";
        return false;
    }
    for (auto& stack : character.inventory.stacks) {
        if (stack.itemId != itemId) continue;
        character.spiritStones -= cost;
        stack.durability = found->second.maximumDurability;
        message = "Repaired " + found->second.name + " for " + std::to_string(cost) +
            " spirit stones.";
        return true;
    }
    message = "That item is not in the inventory.";
    return false;
}

double EquipmentEngine::effectiveWeaponPhysical(const core::Character& character,
                                                const core::ItemDefinition& item) const {
    const auto evaluation = evaluate(character, item);
    if (evaluation.effectiveness == EquipmentEffectiveness::Unusable) return 0.0;
    double multiplier = evaluation.multiplier * anatomyCondition(character, item);
    if (!item.scalingAttribute.empty()) {
        multiplier *= 1.0 + std::max(0.0,
            core::effectiveAttributeValue(character, item.scalingAttribute)) * item.scalingPerPoint;
    }
    if (!item.elementId.empty()) {
        const auto affinity = character.affinities.find(item.elementId);
        if (affinity != character.affinities.end())
            multiplier *= 1.0 + std::max(0.0, affinity->second.currentValue) *
                balance_.affinity.techniqueDamagePerPoint;
    }
    return (weaponPhysical(item) + runeDamage(character, item.id)) * multiplier;
}

double EquipmentEngine::effectiveWeaponSoul(const core::Character& character,
                                            const core::ItemDefinition& item) const {
    const auto evaluation = evaluate(character, item);
    if (evaluation.effectiveness == EquipmentEffectiveness::Unusable) return 0.0;
    double multiplier = evaluation.multiplier * anatomyCondition(character, item);
    if (!item.scalingAttribute.empty()) {
        multiplier *= 1.0 + std::max(0.0,
            core::effectiveAttributeValue(character, item.scalingAttribute)) * item.scalingPerPoint;
    }
    if (!item.elementId.empty()) {
        const auto affinity = character.affinities.find(item.elementId);
        if (affinity != character.affinities.end())
            multiplier *= 1.0 + std::max(0.0, affinity->second.currentValue) *
                balance_.affinity.techniqueDamagePerPoint;
    }
    return (weaponSoul(item) + runeSoulDamage(character, item.id)) * multiplier;
}

double EquipmentEngine::runeDamage(const core::Character& character,
                                   const std::string& itemId) const {
    double total = 0.0;
    for (const auto& stack : character.inventory.stacks) {
        if (stack.itemId != itemId) continue;
        for (const auto& runeId : stack.runes) {
            const auto rune = items_.items().find(runeId);
            if (rune != items_.items().end()) total += itemStat(rune->second, "physicalDamage");
        }
        break;
    }
    return total;
}

double EquipmentEngine::runeSoulDamage(const core::Character& character,
                                       const std::string& itemId) const {
    double total = 0.0;
    for (const auto& stack : character.inventory.stacks) {
        if (stack.itemId != itemId) continue;
        for (const auto& runeId : stack.runes) {
            const auto rune = items_.items().find(runeId);
            if (rune != items_.items().end()) total += itemStat(rune->second, "soulDamage");
        }
        break;
    }
    return total;
}

double EquipmentEngine::runePhysicalDefense(const core::Character& character,
                                            const std::string& itemId) const {
    double total = 0.0;
    for (const auto& stack : character.inventory.stacks) {
        if (stack.itemId != itemId) continue;
        for (const auto& runeId : stack.runes) {
            const auto rune = items_.items().find(runeId);
            if (rune != items_.items().end()) total += itemStat(rune->second, "physicalDefense");
        }
        break;
    }
    return total;
}

double EquipmentEngine::runeSoulDefense(const core::Character& character,
                                        const std::string& itemId) const {
    double total = 0.0;
    for (const auto& stack : character.inventory.stacks) {
        if (stack.itemId != itemId) continue;
        for (const auto& runeId : stack.runes) {
            const auto rune = items_.items().find(runeId);
            if (rune != items_.items().end()) total += itemStat(rune->second, "soulDefense");
        }
        break;
    }
    return total;
}

bool EquipmentEngine::socketRune(core::Character& character, const std::string& itemId,
                                 const std::string& runeItemId, std::string& message) const {
    const auto item = items_.items().find(itemId);
    const auto rune = items_.items().find(runeItemId);
    if (item == items_.items().end() || rune == items_.items().end() ||
        rune->second.category != "rune") {
        message = "That rune or item is not valid.";
        return false;
    }
    core::InventoryStack* target = nullptr;
    for (auto& stack : character.inventory.stacks) {
        if (stack.itemId == itemId) { target = &stack; break; }
    }
    if (!target || item->second.runeSlots <= 0) {
        message = item->second.name + " has no rune sockets.";
        return false;
    }
    if (static_cast<int>(target->runes.size()) >= item->second.runeSlots) {
        message = item->second.name + " has no free rune sockets.";
        return false;
    }
    if (!character.inventory.remove(runeItemId, 1, rune->second.weight)) {
        message = "That rune is not in the inventory.";
        return false;
    }
    target->runes.push_back(runeItemId);
    message = "Socketed " + rune->second.name + " into " + item->second.name + ".";
    return true;
}

bool EquipmentEngine::unsocketRune(core::Character& character, const std::string& itemId,
                                   int runeIndex, std::string& message) const {
    for (auto& stack : character.inventory.stacks) {
        if (stack.itemId != itemId) continue;
        if (runeIndex < 0 || runeIndex >= static_cast<int>(stack.runes.size())) {
            message = "That rune socket is empty.";
            return false;
        }
        const std::string runeId = stack.runes[static_cast<std::size_t>(runeIndex)];
        const auto rune = items_.items().find(runeId);
        if (rune == items_.items().end() || !character.inventory.add(rune->second, 1)) {
            message = "The rune cannot be removed into the pack.";
            return false;
        }
        stack.runes.erase(stack.runes.begin() + runeIndex);
        message = "Removed " + rune->second.name + " from the socket.";
        return true;
    }
    message = "That item is not in the inventory.";
    return false;
}

core::CombatSkill EquipmentEngine::applyWeapon(const core::Character& character,
                                               core::CombatSkill skill) const {
    const auto* weapon = equipped(character, "main_hand");
    if (!weapon) return skill;
    const auto evaluation = evaluate(character, *weapon);
    if (evaluation.effectiveness == EquipmentEffectiveness::Unusable) return skill;
    const double condition = anatomyCondition(character, *weapon);
    if (condition < balance_.injury.minimumLimbCondition) {
        skill.anatomyUsable = false;
        skill.anatomyBlockReason = weapon->name + " cannot be wielded: a required limb is below " +
            std::to_string(static_cast<int>(balance_.injury.minimumLimbCondition * 100.0)) +
            "% integrity.";
        return skill;
    }
    skill.anatomyCondition = std::min(skill.anatomyCondition, condition);
    skill.physicalDamage += effectiveWeaponPhysical(character, *weapon);
    skill.soulDamage += effectiveWeaponSoul(character, *weapon);
    return skill;
}

void EquipmentEngine::applyArmor(const core::Character& character,
                                 core::Combatant& combatant) const {
    combatant.armorPhysicalReductionPercent = 0.0;
    combatant.armorPhysicalAbsorptionCap = 0.0;
    combatant.armorSoulReductionPercent = 0.0;
    combatant.armorSoulAbsorptionCap = 0.0;
    combatant.armorDurability = 0;
    combatant.armorMaximumDurability = 0;
    combatant.armorFlatPhysicalDefense = 0.0;
    combatant.armorFlatSoulDefense = 0.0;
    combatant.armorLayers.clear();

    for (const auto& [slot, itemId] : character.inventory.equipmentSlots) {
        const auto item = items_.items().find(itemId);
        if (item == items_.items().end() || item->second.category != "armor") continue;
        const auto evaluation = evaluate(character, item->second);
        if (evaluation.effectiveness == EquipmentEffectiveness::Unusable) continue;

        int durability = 0;
        for (const auto& stack : character.inventory.stacks) {
            if (stack.itemId == itemId) { durability = stack.durability; break; }
        }
        if (durability <= 0) continue;

        const double multiplier = evaluation.multiplier;
        const double physicalFlat = (itemStat(item->second, "physicalDefense") +
            runePhysicalDefense(character, itemId)) * multiplier;
        const double soulFlat = (itemStat(item->second, "soulDefense") +
            runeSoulDefense(character, itemId)) * multiplier;
        combatant.armorFlatPhysicalDefense += physicalFlat;
        combatant.armorFlatSoulDefense += soulFlat;
        combatant.armorPhysicalReductionPercent += item->second.physicalReductionPercent * multiplier;
        combatant.armorSoulReductionPercent += item->second.soulReductionPercent * multiplier;
        combatant.armorPhysicalAbsorptionCap += item->second.absorptionCap * multiplier;
        combatant.armorSoulAbsorptionCap += item->second.absorptionCap * multiplier;
        combatant.armorDurability = std::max(combatant.armorDurability, durability);
        combatant.armorMaximumDurability = std::max(combatant.armorMaximumDurability,
            item->second.maximumDurability);
        core::CombatArmorLayer layer;
        layer.slot = slot;
        layer.itemId = itemId;
        layer.durability = durability;
        layer.maximumDurability = item->second.maximumDurability;
        layer.physicalReductionPercent = item->second.physicalReductionPercent * multiplier;
        layer.physicalAbsorptionCap = item->second.absorptionCap * multiplier;
        layer.soulReductionPercent = item->second.soulReductionPercent * multiplier;
        layer.soulAbsorptionCap = item->second.absorptionCap * multiplier;
        layer.physicalFlatDefense = physicalFlat;
        layer.soulFlatDefense = soulFlat;
        combatant.armorLayers.push_back(std::move(layer));
    }
    combatant.armorPhysicalReductionPercent = std::clamp(
        combatant.armorPhysicalReductionPercent, 0.0, 0.95);
    combatant.armorSoulReductionPercent = std::clamp(
        combatant.armorSoulReductionPercent, 0.0, 0.95);
}

void EquipmentEngine::applyDurabilityLoss(core::Character& character, int loss) const {
    if (loss <= 0) return;
    std::unordered_map<std::string, int> bySlot{{"body", loss}};
    applyDurabilityLoss(character, bySlot);
}

void EquipmentEngine::applyDurabilityLoss(core::Character& character,
                                          const std::unordered_map<std::string, int>& lossBySlot) const {
    for (const auto& [slot, loss] : lossBySlot) {
        if (loss <= 0) continue;
        auto equipped = character.inventory.equipmentSlots.find(slot);
        if (equipped == character.inventory.equipmentSlots.end()) continue;
        const std::string itemId = equipped->second;
        for (auto& stack : character.inventory.stacks) {
            if (stack.itemId != itemId) continue;
            stack.durability = std::max(0, stack.durability - loss);
            if (stack.durability == 0) character.inventory.equipmentSlots.erase(equipped);
            break;
        }
    }
}

} // namespace terra::systems
