#pragma once

#include "config/BalanceConfig.h"
#include "core/Character.h"
#include "core/Combat.h"
#include "core/Crafting.h"
#include "registry/GameDataRegistry.h"
#include "registry/ItemRegistry.h"

#include <string>
#include <unordered_map>
#include <vector>

namespace terra::systems {

enum class EquipmentEffectiveness { Unusable, Reduced, Full };

struct EquipmentEvaluation {
    EquipmentEffectiveness effectiveness{EquipmentEffectiveness::Full};
    double multiplier{1.0};
    std::string reason;
};

// Applies typed equipment requirements, weapon damage, armor mitigation, and
// durability to the shared character and combat models.
class EquipmentEngine {
public:
    EquipmentEngine(const registry::GameDataRegistry& data, const registry::ItemRegistry& items,
                    const config::BalanceConfig& balance);

    // Generated crafted items are resolved from their instance state. The
    // pointer must outlive the engine; GameSession binds its own state.
    void bindCraftingState(const core::CraftingState* crafting) { crafting_ = crafting; }
    const core::ItemDefinition* resolveItem(const std::string& identifier,
                                            const core::Character* character = nullptr) const;

    std::vector<std::string> slotsFor(const core::ItemDefinition& item) const;
    EquipmentEvaluation evaluate(const core::Character& character,
                                 const core::ItemDefinition& item) const;
    bool equip(core::Character& character, const std::string& slot, const std::string& itemId,
               std::string& error) const;
    bool unequip(core::Character& character, const std::string& slot, std::string& error) const;
    const core::ItemDefinition* equipped(const core::Character& character,
                                         const std::string& slot) const;
    double anatomyCondition(const core::Character& character,
                            const core::ItemDefinition& item) const;
    int repairCost(const core::Character& character, const std::string& itemId) const;
    bool repair(core::Character& character, const std::string& itemId, std::string& message) const;
    double effectiveWeaponPhysical(const core::Character& character,
                                   const core::ItemDefinition& item) const;
    double effectiveWeaponSoul(const core::Character& character,
                               const core::ItemDefinition& item) const;
    bool socketRune(core::Character& character, const std::string& itemId,
                    const std::string& runeItemId, std::string& message) const;
    bool unsocketRune(core::Character& character, const std::string& itemId, int runeIndex,
                      std::string& message) const;
    double runeDamage(const core::Character& character, const std::string& itemId) const;
    double runeSoulDamage(const core::Character& character, const std::string& itemId) const;
    double runePhysicalDefense(const core::Character& character, const std::string& itemId) const;
    double runeSoulDefense(const core::Character& character, const std::string& itemId) const;
    // Aggregated advanced rune effects across all equipped gear.
    double runeQiCostFactor(const core::Character& character) const;
    double runeSpeedBonus(const core::Character& character) const;

    core::CombatSkill applyWeapon(const core::Character& character, core::CombatSkill skill) const;
    void applyArmor(const core::Character& character, core::Combatant& combatant) const;
    void applyDurabilityLoss(core::Character& character, int loss) const;
    void applyDurabilityLoss(core::Character& character,
                             const std::unordered_map<std::string, int>& lossBySlot) const;

private:
    double itemStat(const core::ItemDefinition& item, const char* key) const;
    double weaponPhysical(const core::ItemDefinition& item) const;
    double weaponSoul(const core::ItemDefinition& item) const;

    const registry::GameDataRegistry& data_;
    const registry::ItemRegistry& items_;
    const config::BalanceConfig& balance_;
    const core::CraftingState* crafting_{nullptr};
    mutable std::unordered_map<std::string, core::ItemDefinition> instanceCache_;
};

} // namespace terra::systems
