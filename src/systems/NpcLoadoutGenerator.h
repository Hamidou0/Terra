#pragma once

#include "config/BalanceConfig.h"
#include "core/Character.h"
#include "registry/GameDataRegistry.h"
#include "registry/ItemCatalogData.h"
#include "registry/ItemRegistry.h"
#include "systems/ItemCatalog.h"

#include <string>
#include <vector>

namespace terra::systems {

struct NpcLoadoutRequest {
    std::string actorId;
    std::string seedKey;
    int tier{0};
    std::string budgetId;
    std::vector<std::string> explicitTechniqueIds;
    std::vector<std::string> explicitItemIds;
    bool allowWeapon{true};
    bool allowArmor{true};
    bool allowTechniques{true};
    std::string uniformProfileId;
};

struct NpcLoadout {
    std::string weaponItemId;
    std::string armorItemId;
    std::string uniformItemId;
    std::vector<std::string> techniqueIds;
    // Budget-picked signature item ids (the actual gear that satisfied the
    // budget's guaranteed rare+ slot). Used for persistent loadout snapshots
    // and signature loot drops.
    std::vector<std::string> signatureItemIds;
};

// Shared deterministic NPC equipment/technique loadout generator. Used by
// enemy profiles, background populace NPCs and named town NPC creation so all
// actors obey the same tier/band/style/anatomy/requirement budgets.
class NpcLoadoutGenerator {
public:
    NpcLoadoutGenerator(const registry::GameDataRegistry& data,
                        const registry::ItemRegistry& items,
                        const ItemCatalog& catalog,
                        const config::BalanceConfig& balance);

    std::string defaultBudgetForEnemy(const std::string& kind, int tier) const;
    std::string defaultBudgetForRole(const std::string& roleId, int tier) const;
    std::string budgetForEnemy(const registry::EnemyProfileDefinition& profile, int tier) const;
    const registry::ItemBudgetDefinition* resolveBudget(const std::string& budgetId,
                                                        int actorTier) const;

    NpcLoadout generate(const core::Character& actor,
                        const NpcLoadoutRequest& request) const;
    // Adds selected items to the actor's inventory, equips the weapon/armor and
    // records learned techniques plus usable style entries.
    bool applyLoadout(core::Character& actor, const NpcLoadout& loadout,
                      bool replaceEquipped = false) const;

private:
    const registry::GameDataRegistry& data_;
    const registry::ItemRegistry& items_;
    const ItemCatalog& catalog_;
    const config::BalanceConfig& balance_;
};

} // namespace terra::systems
