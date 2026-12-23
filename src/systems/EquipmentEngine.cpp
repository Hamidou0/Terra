#include "EquipmentEngine.h"

#include "systems/AnatomyOutput.h"

#include <algorithm>
#include <cctype>
#include <cmath>

namespace terra::systems {
namespace {
bool isEquipmentCategory(const std::string& category) {
    return category == "weapon" || category == "armor" || category == "tool";
}

bool stackMatches(const core::InventoryStack& stack, const std::string& identifier) {
    return stack.instanceId == identifier || stack.itemId == identifier;
}

bool containsWord(const std::string& text, const char* word) {
    return text.find(word) != std::string::npos;
}

// Weighted part-output profile for a weapon (plan v4 §3.2: one output model
// replaces the old scalingAttribute + anatomyCondition duplication).
struct WeaponProfile {
    std::unordered_map<std::string, double> strengthWeights;
    std::unordered_map<std::string, double> dexterityWeights;
    double strengthShare{0.5};
    double dexterityShare{0.5};
};

WeaponProfile weaponProfileFor(const core::ItemDefinition& item) {
    std::string key = item.combatStyleId + " " + item.name;
    std::transform(key.begin(), key.end(), key.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    if (containsWord(key, "bow") || containsWord(key, "crossbow"))
        return {{{"right_arm", 0.30}, {"torso", 0.30}, {"left_arm", 0.20},
                 {"left_leg", 0.10}, {"right_leg", 0.10}},
                {{"right_arm", 0.45}, {"left_arm", 0.20}, {"left_leg", 0.175},
                 {"right_leg", 0.175}},
                0.25, 0.75};
    if (containsWord(key, "spear") || containsWord(key, "polearm") ||
        containsWord(key, "lance") || containsWord(key, "halberd"))
        return {{{"right_arm", 0.30}, {"left_arm", 0.30}, {"torso", 0.25},
                 {"left_leg", 0.075}, {"right_leg", 0.075}},
                {{"right_arm", 0.25}, {"left_arm", 0.25}, {"torso", 0.20},
                 {"left_leg", 0.15}, {"right_leg", 0.15}},
                0.5, 0.5};
    if (containsWord(key, "dagger") || containsWord(key, "short"))
        return {{{"right_arm", 0.45}, {"left_arm", 0.20}, {"torso", 0.20},
                 {"left_leg", 0.075}, {"right_leg", 0.075}},
                {{"right_arm", 0.50}, {"left_arm", 0.30}, {"torso", 0.10},
                 {"left_leg", 0.05}, {"right_leg", 0.05}},
                0.3, 0.7};
    if (containsWord(key, "axe") || containsWord(key, "hammer") ||
        containsWord(key, "mace") || containsWord(key, "club"))
        return {{{"right_arm", 0.50}, {"left_arm", 0.20}, {"torso", 0.20},
                 {"left_leg", 0.05}, {"right_leg", 0.05}},
                {{"right_arm", 0.40}, {"left_arm", 0.20}, {"torso", 0.20},
                 {"left_leg", 0.10}, {"right_leg", 0.10}},
                0.8, 0.2};
    // Swords/blades and everything else: arm-led with torso/leg support.
    return {{{"right_arm", 0.45}, {"torso", 0.20}, {"left_arm", 0.10},
             {"left_leg", 0.125}, {"right_leg", 0.125}},
            {{"right_arm", 0.60}, {"left_arm", 0.10}, {"torso", 0.10},
             {"left_leg", 0.10}, {"right_leg", 0.10}},
            0.35, 0.65};
}
}

EquipmentEngine::EquipmentEngine(const registry::GameDataRegistry& data,
                                 const registry::ItemRegistry& items,
                                 const config::BalanceConfig& balance)
    : data_(data), items_(items), balance_(balance) {}

const core::ItemDefinition* EquipmentEngine::resolveItem(const std::string& identifier,
                                                          const core::Character* character) const {
    const auto direct = items_.items().find(identifier);
    if (direct != items_.items().end()) return &direct->second;
    const auto cached = instanceCache_.find(identifier);
    if (cached != instanceCache_.end()) return &cached->second;
    if (!crafting_) {
        if (character) {
            const auto* stack = character->inventory.stackFor(identifier);
            if (stack) {
                const auto templateItem = items_.items().find(stack->itemId);
                if (templateItem != items_.items().end()) return &templateItem->second;
            }
        }
        return nullptr;
    }
    for (const auto& crafted : crafting_->craftedItems) {
        if (crafted.instanceId != identifier) continue;
        const auto templateItem = items_.items().find(crafted.templateId);
        if (templateItem == items_.items().end()) return nullptr;
        core::ItemDefinition item = templateItem->second;
        item.id = crafted.instanceId;
        item.name = crafted.name;
        item.stats = crafted.stats;
        item.tier = crafted.tier;
        item.rarity = crafted.rarity;
        item.value = crafted.value;
        item.currency = crafted.currency;
        if (!crafted.attributeRequirements.empty())
            item.attributeRequirements = crafted.attributeRequirements;
        item.maximumDurability = std::max(1, crafted.maximumDurability);
        if (item.stats.contains("physicalDamage"))
            item.physicalDamage = item.stats.at("physicalDamage");
        if (item.stats.contains("soulDamage"))
            item.soulDamage = item.stats.at("soulDamage");
        if (item.stats.contains("physicalReductionPercent"))
            item.physicalReductionPercent = item.stats.at("physicalReductionPercent");
        if (item.stats.contains("absorptionCap"))
            item.absorptionCap = item.stats.at("absorptionCap");
        if (item.stats.contains("runeSlots"))
            item.runeSlots = std::max(0,
                static_cast<int>(std::round(item.stats.at("runeSlots"))));
        if (crafted.family == "armor") item.category = "armor";
        else if (crafted.family == "weapon") item.category = "weapon";
        const auto [it, inserted] = instanceCache_.emplace(identifier, std::move(item));
        (void)inserted;
        return &it->second;
    }
    if (character) {
        const auto* stack = character->inventory.stackFor(identifier);
        if (stack) {
            const auto templateItem = items_.items().find(stack->itemId);
            if (templateItem != items_.items().end()) return &templateItem->second;
        }
    }
    return nullptr;
}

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
    const int realmTier = data_.crafting().realmTierFor(character.cultivation.realmId);
    if (item.tier > realmTier + 1) {
        result.effectiveness = EquipmentEffectiveness::Unusable;
        result.multiplier = 0.0;
        result.reason = "The item's realm pressure overwhelms your cultivation.";
        return result;
    }
    if (item.tier > realmTier) {
        result.effectiveness = EquipmentEffectiveness::Reduced;
        result.multiplier = 0.33;
        result.reason = "A higher-realm item resists your control; effectiveness is sharply reduced.";
        return result;
    }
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
    const auto* found = resolveItem(itemId, &character);
    if (!found || !isEquipmentCategory(found->category)) {
        error = "That item cannot be equipped.";
        return false;
    }
    const auto allowed = slotsFor(*found);
    if (std::find(allowed.begin(), allowed.end(), slot) == allowed.end()) {
        error = "That slot is not valid for " + found->name + ".";
        return false;
    }
    int durability = 0;
    for (const auto& stack : character.inventory.stacks) {
        if (stackMatches(stack, itemId) && stack.quantity > 0) {
            durability = stack.durability;
            break;
        }
    }
    if (durability <= 0) {
        error = found->name + " is broken and must be repaired before use.";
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
    if (evaluate(character, *found).effectiveness == EquipmentEffectiveness::Unusable) {
        error = "The character cannot use " + found->name + ".";
        return false;
    }
    if (anatomyCondition(character, *found) < balance_.injury.minimumLimbCondition) {
        error = found->name + " cannot be wielded: a required limb is too injured.";
        return false;
    }
    character.inventory.equipmentSlots[slot] = itemId;
    if (slot == "back")
        character.inventory.maximumWeight += itemStat(*found, "carryCapacity");
    return true;
}

bool EquipmentEngine::unequip(core::Character& character, const std::string& slot,
                              std::string& error) const {
    const auto found = character.inventory.equipmentSlots.find(slot);
    if (found == character.inventory.equipmentSlots.end()) {
        error = "Nothing is equipped in that slot.";
        return false;
    }
    if (found->first == "back") {
        const auto* item = resolveItem(found->second, &character);
        const double capacity = item != nullptr ? itemStat(*item, "carryCapacity") : 0.0;
        character.inventory.maximumWeight =
            std::max(character.inventory.carriedWeight,
                character.inventory.maximumWeight - capacity);
    }
    character.inventory.equipmentSlots.erase(found);
    return true;
}

const core::ItemDefinition* EquipmentEngine::equipped(const core::Character& character,
                                                      const std::string& slot) const {
    const auto found = character.inventory.equipmentSlots.find(slot);
    if (found == character.inventory.equipmentSlots.end()) return nullptr;
    return resolveItem(found->second, &character);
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
    const auto* found = resolveItem(itemId, &character);
    if (!found) return 0;
    int durability = 0;
    for (const auto& stack : character.inventory.stacks) {
        if (stackMatches(stack, itemId)) { durability = stack.durability; break; }
    }
    const int missing = std::max(0, found->maximumDurability - durability);
    if (missing <= 0) return 0;
    const int perPoint = std::max(1, static_cast<int>(std::lround(
        std::max(balance_.equipment.repairMinimumCost,
            found->value / balance_.equipment.repairValueDivisor) *
        (1.0 + found->tier * 0.25))));
    return missing * perPoint;
}

bool EquipmentEngine::repair(core::Character& character, const std::string& itemId,
                             std::string& message) const {
    const auto* found = resolveItem(itemId, &character);
    if (!found) {
        message = "That item is not registered.";
        return false;
    }
    const int cost = repairCost(character, itemId);
    if (cost <= 0) {
        message = found->name + " is already at full durability.";
        return false;
    }
    const core::CurrencyAmount repairFee{cost, found->currency};
    if (!core::pay(character, repairFee)) {
        message = "Repair costs " + core::formatCurrency(repairFee) + "; not enough available.";
        return false;
    }
    for (auto& stack : character.inventory.stacks) {
        if (!stackMatches(stack, itemId)) continue;
        stack.durability = found->maximumDurability;
        message = "Repaired " + found->name + " for " + core::formatCurrency(repairFee) + ".";
        return true;
    }
    core::credit(character, repairFee);
    message = "That item is not in the inventory.";
    return false;
}

double EquipmentEngine::effectiveWeaponPhysical(const core::Character& character,
                                                const core::ItemDefinition& item) const {
    const auto evaluation = evaluate(character, item);
    if (evaluation.effectiveness == EquipmentEffectiveness::Unusable) return 0.0;
    double multiplier = evaluation.multiplier;
    {
        const auto profile = weaponProfileFor(item);
        const auto weighted =
            weightedOutput(character, profile.strengthWeights, profile.dexterityWeights);
        const double shareSum = profile.strengthShare + profile.dexterityShare;
        const double factor = shareSum > 0.0
            ? (profile.strengthShare / shareSum * weighted.strength +
               profile.dexterityShare / shareSum * weighted.dexterity) / 5.0
            : 1.0;
        multiplier *= std::max(0.0, factor);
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
    double multiplier = evaluation.multiplier;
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
        if (!stackMatches(stack, itemId)) continue;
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
        if (!stackMatches(stack, itemId)) continue;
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
        if (!stackMatches(stack, itemId)) continue;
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
        if (!stackMatches(stack, itemId)) continue;
        for (const auto& runeId : stack.runes) {
            const auto rune = items_.items().find(runeId);
            if (rune != items_.items().end()) total += itemStat(rune->second, "soulDefense");
        }
        break;
    }
    return total;
}

double EquipmentEngine::runeQiCostFactor(const core::Character& character) const {
    double reduction = 0.0;
    for (const auto& [slot, instanceId] : character.inventory.equipmentSlots) {
        (void)slot;
        const auto* stack = character.inventory.stackFor(instanceId);
        if (stack == nullptr) continue;
        for (const auto& runeId : stack->runes) {
            const auto rune = items_.items().find(runeId);
            if (rune != items_.items().end())
                reduction += std::max(0.0, rune->second.runeQiCostReduction);
        }
    }
    return std::clamp(1.0 - reduction, 0.5, 1.0);
}

double EquipmentEngine::runeSpeedBonus(const core::Character& character) const {
    double total = 0.0;
    for (const auto& [slot, instanceId] : character.inventory.equipmentSlots) {
        (void)slot;
        const auto* stack = character.inventory.stackFor(instanceId);
        if (stack == nullptr) continue;
        for (const auto& runeId : stack->runes) {
            const auto rune = items_.items().find(runeId);
            if (rune != items_.items().end())
                total += std::max(0.0, rune->second.runeSpeedBonus);
        }
    }
    return total;
}

bool EquipmentEngine::socketRune(core::Character& character, const std::string& itemId,
                                 const std::string& runeItemId, std::string& message) const {
    const auto* item = resolveItem(itemId, &character);
    const auto rune = items_.items().find(runeItemId);
    if (!item || rune == items_.items().end() ||
        rune->second.category != "rune") {
        message = "That rune or item is not valid.";
        return false;
    }
    core::InventoryStack* target = nullptr;
    for (auto& stack : character.inventory.stacks) {
        if (stackMatches(stack, itemId)) { target = &stack; break; }
    }
    if (!target || item->runeSlots <= 0) {
        message = item->name + " has no rune sockets.";
        return false;
    }
    if (static_cast<int>(target->runes.size()) >= item->runeSlots) {
        message = item->name + " has no free rune sockets.";
        return false;
    }
    if (!character.inventory.remove(runeItemId, 1, rune->second.weight)) {
        message = "That rune is not in the inventory.";
        return false;
    }
    target->runes.push_back(runeItemId);
    message = "Socketed " + rune->second.name + " into " + item->name + ".";
    return true;
}

bool EquipmentEngine::unsocketRune(core::Character& character, const std::string& itemId,
                                   int runeIndex, std::string& message) const {
    for (auto& stack : character.inventory.stacks) {
        if (!stackMatches(stack, itemId)) continue;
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
        const auto* item = resolveItem(itemId, &character);
        if (!item || item->category != "armor") continue;
        const auto evaluation = evaluate(character, *item);
        if (evaluation.effectiveness == EquipmentEffectiveness::Unusable) continue;

        int durability = 0;
        for (const auto& stack : character.inventory.stacks) {
            if (stackMatches(stack, itemId)) { durability = stack.durability; break; }
        }
        if (durability <= 0) continue;

        const double multiplier = evaluation.multiplier;
        const double physicalFlat = (itemStat(*item, "physicalDefense") +
            runePhysicalDefense(character, itemId)) * multiplier;
        const double soulFlat = (itemStat(*item, "soulDefense") +
            runeSoulDefense(character, itemId)) * multiplier;
        combatant.armorFlatPhysicalDefense += physicalFlat;
        combatant.armorFlatSoulDefense += soulFlat;
        combatant.armorPhysicalReductionPercent += item->physicalReductionPercent * multiplier;
        combatant.armorSoulReductionPercent += item->soulReductionPercent * multiplier;
        combatant.armorPhysicalAbsorptionCap += item->absorptionCap * multiplier;
        combatant.armorSoulAbsorptionCap += item->absorptionCap * multiplier;
        combatant.armorDurability = std::max(combatant.armorDurability, durability);
        combatant.armorMaximumDurability = std::max(combatant.armorMaximumDurability,
            item->maximumDurability);
        // Resolve per-anatomy coverage. Explicit item weights win; otherwise
        // use slot defaults and inherit coverage to protected children unless
        // the child has an explicit override.
        std::unordered_map<std::string, double> coverage = item->armorCoverage;
        if (coverage.empty()) {
            if (slot == "head") {
                coverage["head"] = 1.0;
            } else if (slot == "body") {
                coverage["torso"] = 1.0;
                coverage["left_arm"] = 0.5;
                coverage["right_arm"] = 0.5;
                coverage["left_leg"] = 0.5;
                coverage["right_leg"] = 0.5;
            } else if (slot == "legs" || slot == "feet" || slot == "boots") {
                coverage["left_leg"] = 1.0;
                coverage["right_leg"] = 1.0;
            } else if (slot == "arms" || slot == "hands") {
                coverage["left_arm"] = 1.0;
                coverage["right_arm"] = 1.0;
            } else if (slot == "accessory") {
                coverage["torso"] = 0.5;
                coverage["left_leg"] = 0.5;
                coverage["right_leg"] = 0.5;
            } else {
                coverage["torso"] = 1.0;
            }
        }
        for (const auto& definition : data_.anatomyNodes()) {
            if (definition.protectedBy.empty()) continue;
            if (coverage.contains(definition.id)) continue;
            const auto parent = coverage.find(definition.protectedBy);
            if (parent != coverage.end()) coverage[definition.id] = parent->second;
        }

        core::CombatArmorLayer layer;
        layer.slot = slot;
        layer.itemId = itemId;
        layer.durability = durability;
        layer.maximumDurability = item->maximumDurability;
        layer.physicalReductionPercent = item->physicalReductionPercent * multiplier;
        layer.physicalAbsorptionCap = item->absorptionCap * multiplier;
        layer.soulReductionPercent = item->soulReductionPercent * multiplier;
        layer.soulAbsorptionCap = item->absorptionCap * multiplier;
        layer.physicalFlatDefense = physicalFlat;
        layer.soulFlatDefense = soulFlat;
        layer.coverage = std::move(coverage);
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
            if (!stackMatches(stack, itemId)) continue;
            stack.durability = std::max(0, stack.durability - loss);
            if (stack.durability == 0) character.inventory.equipmentSlots.erase(equipped);
            break;
        }
    }
}

} // namespace terra::systems
