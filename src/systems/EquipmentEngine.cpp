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
    const bool owned = std::any_of(character.inventory.stacks.begin(),
        character.inventory.stacks.end(), [&itemId](const auto& stack) {
            return stack.itemId == itemId && stack.quantity > 0;
        });
    if (!owned) {
        error = "The item is not in the inventory.";
        return false;
    }
    for (const auto& [equippedSlot, equippedId] : character.inventory.equipmentSlots) {
        if (equippedSlot != slot && equippedId == itemId) {
            error = "That item is already equipped in " + equippedSlot + ".";
            return false;
        }
    }
    if (evaluate(character, found->second).effectiveness == EquipmentEffectiveness::Unusable) {
        error = "The character cannot use " + found->second.name + ".";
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

core::CombatSkill EquipmentEngine::applyWeapon(const core::Character& character,
                                               core::CombatSkill skill) const {
    const auto* weapon = equipped(character, "main_hand");
    if (!weapon) return skill;
    const auto evaluation = evaluate(character, *weapon);
    if (evaluation.effectiveness == EquipmentEffectiveness::Unusable) return skill;
    skill.physicalDamage += weaponPhysical(*weapon) * evaluation.multiplier;
    skill.soulDamage += weaponSoul(*weapon) * evaluation.multiplier;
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

    for (const auto& [slot, itemId] : character.inventory.equipmentSlots) {
        (void)slot;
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
        combatant.bodyDefense += itemStat(item->second, "physicalDefense") * multiplier;
        combatant.soulDefense += itemStat(item->second, "soulDefense") * multiplier;
        combatant.armorPhysicalReductionPercent += item->second.physicalReductionPercent * multiplier;
        combatant.armorSoulReductionPercent += item->second.soulReductionPercent * multiplier;
        combatant.armorPhysicalAbsorptionCap += item->second.absorptionCap * multiplier;
        combatant.armorSoulAbsorptionCap += item->second.absorptionCap * multiplier;
        combatant.armorDurability = std::max(combatant.armorDurability, durability);
        combatant.armorMaximumDurability = std::max(combatant.armorMaximumDurability,
            item->second.maximumDurability);
    }
    combatant.armorPhysicalReductionPercent = std::clamp(
        combatant.armorPhysicalReductionPercent, 0.0, 0.95);
    combatant.armorSoulReductionPercent = std::clamp(
        combatant.armorSoulReductionPercent, 0.0, 0.95);
}

void EquipmentEngine::applyDurabilityLoss(core::Character& character, int loss) const {
    if (loss <= 0) return;
    auto slot = character.inventory.equipmentSlots.find("body");
    if (slot == character.inventory.equipmentSlots.end()) return;
    const std::string itemId = slot->second;
    for (auto& stack : character.inventory.stacks) {
        if (stack.itemId != itemId) continue;
        stack.durability = std::max(0, stack.durability - loss);
        if (stack.durability == 0) character.inventory.equipmentSlots.erase(slot);
        return;
    }
}

} // namespace terra::systems
