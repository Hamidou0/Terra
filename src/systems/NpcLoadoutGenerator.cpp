#include "NpcLoadoutGenerator.h"

#include <algorithm>
#include <cmath>
#include <random>
#include <set>
#include <tuple>

namespace terra::systems {
namespace {

double goldRateFor(const ItemCatalog& catalog, const config::BalanceConfig& balance) {
    (void)catalog;
    return static_cast<double>(std::max(1, balance.exchange.goldPerSpiritStone));
}

std::string styleCategory(const registry::GameDataRegistry& data, const std::string& styleId) {
    if (styleId.empty()) return {};
    const auto* style = data.combatStyle(styleId);
    return style != nullptr ? style->category : std::string{};
}

bool isWeaponStyle(const registry::GameDataRegistry& data, const std::string& styleId) {
    return styleCategory(data, styleId) == "weapon";
}

bool anatomyUsable(const core::Character& actor, const registry::TechniqueDefinition& technique) {
    auto nodeUsable = [&actor](const std::string& nodeId) {
        if (nodeId.empty()) return true;
        const auto found = actor.anatomy.nodes.find(nodeId);
        if (found == actor.anatomy.nodes.end()) return false;
        const double maximum = std::max(0.001, found->second.maximumIntegrity);
        return found->second.integrity / maximum > 0.0;
    };
    if (!nodeUsable(technique.actuationNode)) return false;
    for (const auto& nodeId : technique.combatAnatomyNodes)
        if (!nodeUsable(nodeId)) return false;
    for (const auto& [nodeId, weight] : technique.strengthWeights) {
        (void)weight;
        if (!nodeUsable(nodeId)) return false;
    }
    for (const auto& [nodeId, weight] : technique.dexterityWeights) {
        (void)weight;
        if (!nodeUsable(nodeId)) return false;
    }
    return true;
}

bool requirementsMet(const core::Character& actor,
                     const registry::TechniqueDefinition& technique) {
    for (const auto& [attributeId, required] : technique.requirements.attributes) {
        const auto found = actor.attributes.find(attributeId);
        if (found == actor.attributes.end()) {
            if (required > 0.0) return false;
            continue;
        }
        if (found->second.value + 1.0e-9 < required) return false;
    }
    return true;
}

bool techniqueStyleCompatible(const registry::GameDataRegistry& data,
                              const registry::TechniqueDefinition& technique,
                              const std::string& weaponStyle, bool armed) {
    const std::string category = styleCategory(data, technique.combatStyleId);
    if (armed) {
        if (technique.requiresFreeHand) return false;
        if (technique.combatStyleId.empty()) return true;
        if (category == "weapon") return technique.combatStyleId == weaponStyle;
        // Bare-hand/unarmed styles need a free hand and are handled above.
        if (category == "unarmed") return false;
        return true; // elemental / non-weapon arts work alongside a weapon
    }
    // Unarmed: weapon styles cannot be used without a matching weapon.
    if (category == "weapon") return false;
    return true;
}

bool singleItemWeaponStyleCompatible(const registry::GameDataRegistry& data,
                                     const registry::TechniqueDefinition& technique,
                                     const std::string& weaponStyle) {
    return techniqueStyleCompatible(data, technique, weaponStyle, true);
}

bool itemAllowed(const PowerInfo& info, const registry::ItemBudgetDefinition& budget,
                 const std::string& forceMinBand = {}) {
    const int rank = powerBandRank(info.powerBand);
    if (rank < 0) return false;
    const std::string& minBand = !forceMinBand.empty() ? forceMinBand : budget.minBand;
    if (!minBand.empty() && rank < powerBandRank(minBand)) return false;
    if (!budget.maxBand.empty() && powerBandRank(budget.maxBand) >= 0 &&
        rank > powerBandRank(budget.maxBand))
        return false;
    if (!budget.bandWeights.empty()) {
        const auto found = budget.bandWeights.find(info.powerBand);
        if (found == budget.bandWeights.end() || !(found->second > 0.0)) return false;
    }
    return true;
}

double bandWeight(const PowerInfo& info, const registry::ItemBudgetDefinition& budget) {
    if (budget.bandWeights.empty()) return 1.0;
    const auto found = budget.bandWeights.find(info.powerBand);
    return found == budget.bandWeights.end() ? 0.0 : std::max(0.0, found->second);
}

std::string pickWeighted(std::mt19937_64& rng, const std::vector<std::string>& ids,
                         const std::vector<double>& weights) {
    double total = 0.0;
    for (const double weight : weights) total += weight;
    if (!(total > 0.0)) return {};
    std::uniform_real_distribution<double> dist(0.0, total);
    double roll = dist(rng);
    for (std::size_t i = 0; i < ids.size(); ++i) {
        roll -= weights[i];
        if (roll <= 0.0) return ids[i];
    }
    return ids.empty() ? std::string{} : ids.back();
}

} // namespace

NpcLoadoutGenerator::NpcLoadoutGenerator(const registry::GameDataRegistry& data,
                                         const registry::ItemRegistry& items,
                                         const ItemCatalog& catalog,
                                         const config::BalanceConfig& balance)
    : data_(data), items_(items), catalog_(catalog), balance_(balance) {}

std::string NpcLoadoutGenerator::defaultBudgetForEnemy(const std::string& kind,
                                                       int tier) const {
    if (kind == "beast" || kind == "prey") return {};
    if (kind == "bandit") {
        if (tier <= 0) return "mortal_bandit";
        if (tier == 1) return "destitute_qc_bandit";
        return "rogue_cultivator";
    }
    if (kind == "patrol" || kind == "guard") {
        return tier <= 1 ? "town_guard" : "elite_guard";
    }
    if (kind == "rogue_cultivator")
        return tier <= 1 ? "sect_disciple" : "rogue_cultivator";
    if (kind == "guardian") {
        if (tier <= 1) return "cave_guardian_low";
        if (tier == 2) return "cave_guardian_mid";
        return "ruin_guardian_high";
    }
    if (kind == "traveler") return "wanderer";
    if (kind == "merchant") {
        if (tier <= 0) return "mortal_merchant";
        if (tier == 1) return "wanderer";
        return "traveling_merchant";
    }
    if (tier <= 0) return "mortal_resident";
    if (tier == 1) return "town_guard";
    if (tier == 2) return "sect_disciple";
    return "sect_elder";
}

std::string NpcLoadoutGenerator::defaultBudgetForRole(const std::string& roleId,
                                                      int tier) const {
    if (roleId == "child") return {};
    if (roleId == "guard") return "town_guard";
    if (roleId == "teacher") return "teacher";
    if (roleId == "disciple") return "sect_disciple";
    if (roleId == "laborer") return "mortal_laborer";
    if (roleId == "merchant") return "mortal_merchant";
    if (roleId == "resident") return "mortal_resident";
    if (roleId == "elder") return "sect_elder";
    if (tier <= 0) return "mortal_resident";
    if (tier == 1) return "town_guard";
    return "sect_disciple";
}

std::string NpcLoadoutGenerator::budgetForEnemy(
        const registry::EnemyProfileDefinition& profile, int tier) const {
    if (!profile.itemBudgetId.empty()) {
        const auto* budget = data_.itemBudget(profile.itemBudgetId);
        if (budget != nullptr && tier >= budget->tierMin)
            return profile.itemBudgetId;
    }
    return defaultBudgetForEnemy(profile.kind, tier);
}

const registry::ItemBudgetDefinition* NpcLoadoutGenerator::resolveBudget(
        const std::string& budgetId, int actorTier) const {
    if (budgetId.empty()) return nullptr;
    const auto* budget = data_.itemBudget(budgetId);
    if (budget == nullptr) return nullptr;
    if (actorTier < budget->tierMin) return nullptr;
    return budget;
}

NpcLoadout NpcLoadoutGenerator::generate(const core::Character& actor,
                                         const NpcLoadoutRequest& request) const {
    NpcLoadout loadout;
    const auto* budgetPtr = resolveBudget(request.budgetId, request.tier);
    if (budgetPtr == nullptr) return loadout;
    const registry::ItemBudgetDefinition& budget = *budgetPtr;
    const double goldRate = goldRateFor(catalog_, balance_);
    const int effectiveTierMax = std::min(budget.tierMax, request.tier);
    if (effectiveTierMax < budget.tierMin) return loadout;

    const std::uint64_t seed = ItemCatalog::stableHash(
        request.seedKey + "|" + request.actorId + "|" + std::to_string(request.tier) +
        "|" + budget.id);
    std::mt19937_64 rng(seed);

    // Resolve explicit pinned item overrides first (weapons/armor).
    std::string pinnedWeapon;
    std::string pinnedArmor;
    for (const auto& itemId : request.explicitItemIds) {
        const auto* item = [&]() -> const core::ItemDefinition* {
            const auto found = items_.items().find(itemId);
            return found == items_.items().end() ? nullptr : &found->second;
        }();
        if (item == nullptr) continue;
        if (item->category == "weapon" && pinnedWeapon.empty()) pinnedWeapon = itemId;
        if (item->category == "armor" && pinnedArmor.empty()) pinnedArmor = itemId;
    }

    // 1. Decide weapon style and weapon.
    std::string weaponStyle;
    bool armed = false;
    bool guaranteeSatisfied = false;
    ItemPoolFilter weaponFilter = ItemCatalog::filterFromBudget(budget, goldRate);
    weaponFilter.tierMax = effectiveTierMax;
    weaponFilter.categories = {"weapon"};
    weaponFilter.requireShopEligible = true;
    weaponFilter.excludeUnique = true;

    if (!pinnedWeapon.empty()) {
        if (const auto found = items_.items().find(pinnedWeapon);
            found != items_.items().end()) {
            loadout.weaponItemId = pinnedWeapon;
            weaponStyle = found->second.combatStyleId;
            armed = !weaponStyle.empty();
        }
    }

    if (request.allowWeapon && budget.allowWeapon && loadout.weaponItemId.empty()) {
        // Prefer a weapon style named by explicit authored techniques.
        std::vector<std::string> explicitStyles;
        for (const auto& techniqueId : request.explicitTechniqueIds) {
            const auto* technique = data_.technique(techniqueId);
            if (technique == nullptr) continue;
            if (!isWeaponStyle(data_, technique->combatStyleId)) continue;
            if (std::find(explicitStyles.begin(), explicitStyles.end(),
                    technique->combatStyleId) == explicitStyles.end())
                explicitStyles.push_back(technique->combatStyleId);
        }
        // Map available budget weapons by style.
        const auto weaponCandidates = catalog_.candidates(weaponFilter);
        std::set<std::string> availableStyles;
        for (const auto* item : weaponCandidates)
            if (!item->combatStyleId.empty()) availableStyles.insert(item->combatStyleId);

        auto hasUsableOffense = [&](const std::string& style) {
            for (const auto& technique : data_.techniques()) {
                if (technique.role != "offense") continue;
                if (technique.tier < budget.tierMin || technique.tier > effectiveTierMax)
                    continue;
                const auto* info = catalog_.techniqueInfo(technique.id);
                if (info == nullptr || !itemAllowed(*info, budget)) continue;
                if (!requirementsMet(actor, technique) || !anatomyUsable(actor, technique))
                    continue;
                if (!singleItemWeaponStyleCompatible(data_, technique, style)) continue;
                return true;
            }
            return false;
        };

        std::string chosenStyle;
        for (const auto& style : explicitStyles) {
            if (availableStyles.count(style) && hasUsableOffense(style)) {
                chosenStyle = style;
                break;
            }
        }
        if (chosenStyle.empty()) {
            std::vector<std::string> styles(availableStyles.begin(), availableStyles.end());
            std::vector<double> weights(styles.size(), 1.0);
            for (std::size_t i = 0; i < styles.size(); ++i)
                if (hasUsableOffense(styles[i])) weights[i] = 2.0; else weights[i] = 0.5;
            chosenStyle = pickWeighted(rng, styles, weights);
            if (!chosenStyle.empty() && !hasUsableOffense(chosenStyle)) {
                // Try every style; if none has a budget-compatible offense art,
                // consider unarmed below instead of creating an unusable loadout.
                bool found = false;
                for (const auto& style : styles) {
                    if (hasUsableOffense(style)) { chosenStyle = style; found = true; break; }
                }
                if (!found) chosenStyle.clear();
            }
        }
        if (!chosenStyle.empty()) {
            weaponFilter.combatStyles = {chosenStyle};
            if (!budget.guaranteedBand.empty() && budget.guaranteedSlots > 0) {
                ItemPoolFilter guaranteed = weaponFilter;
                guaranteed.minBand = powerBandRank(budget.minBand) >
                    powerBandRank(budget.guaranteedBand) ? budget.minBand : budget.guaranteedBand;
                const auto picks = catalog_.select(guaranteed, 1, rng());
                if (!picks.empty()) {
                    loadout.weaponItemId = picks.front();
                    loadout.signatureItemIds.push_back(loadout.weaponItemId);
                    guaranteeSatisfied = true;
                }
            }
            if (loadout.weaponItemId.empty()) {
                const auto picks = catalog_.select(weaponFilter, 1, rng());
                if (!picks.empty()) loadout.weaponItemId = picks.front();
            }
            if (!loadout.weaponItemId.empty()) {
                weaponStyle = chosenStyle;
                armed = true;
            }
        }
    }

    // 2. Techniques: explicit compatible overrides first, then budget fill.
    std::set<std::string> selectedTechniques;
    auto techniqueCompatible = [&](const registry::TechniqueDefinition& technique) {
        if (!techniqueStyleCompatible(data_, technique, weaponStyle, armed)) return false;
        if (!anatomyUsable(actor, technique)) return false;
        return true;
    };
    if (request.allowTechniques && budget.techniqueCount > 0) {
        for (const auto& techniqueId : request.explicitTechniqueIds) {
            const auto* technique = data_.technique(techniqueId);
            if (technique == nullptr) continue;
            if (selectedTechniques.contains(techniqueId)) continue;
            if (technique->tier > effectiveTierMax) continue;
            if (!techniqueCompatible(*technique)) continue;
            if (!requirementsMet(actor, *technique) &&
                technique->role != "defense" && technique->role != "movement")
                continue;
            if (const auto* info = catalog_.techniqueInfo(techniqueId)) {
                if (!itemAllowed(*info, budget)) continue;
                if (budget.bandWeights.empty() || bandWeight(*info, budget) <= 0.0)
                    continue;
            }
            loadout.techniqueIds.push_back(techniqueId);
            selectedTechniques.insert(techniqueId);
            if (!budget.guaranteedBand.empty() && budget.guaranteedSlots > 0) {
                if (const auto* info = catalog_.techniqueInfo(techniqueId);
                    info != nullptr && info->isAtLeast(budget.guaranteedBand))
                    guaranteeSatisfied = true;
            }
        }

        auto collectTechniqueCandidates = [&](const std::vector<std::string>& roles,
                                              const std::string& forceMinBand) {
            std::vector<std::string> ids;
            std::vector<double> weights;
            for (const auto& technique : data_.techniques()) {
                if (selectedTechniques.contains(technique.id)) continue;
                if (std::find(roles.begin(), roles.end(), technique.role) == roles.end())
                    continue;
                if (technique.tier < budget.tierMin || technique.tier > effectiveTierMax)
                    continue;
                if (!techniqueCompatible(technique)) continue;
                if (!requirementsMet(actor, technique)) continue;
                const auto* info = catalog_.techniqueInfo(technique.id);
                if (info == nullptr || !itemAllowed(*info, budget, forceMinBand)) continue;
                const double weight = bandWeight(*info, budget);
                if (!(weight > 0.0)) continue;
                ids.push_back(technique.id);
                weights.push_back(weight);
            }
            return std::pair<std::vector<std::string>, std::vector<double>>{
                std::move(ids), std::move(weights)};
        };

        auto addTechnique = [&](const std::string& techniqueId) {
            if (techniqueId.empty() || selectedTechniques.contains(techniqueId)) return false;
            loadout.techniqueIds.push_back(techniqueId);
            selectedTechniques.insert(techniqueId);
            if (!budget.guaranteedBand.empty() && budget.guaranteedSlots > 0) {
                if (const auto* info = catalog_.techniqueInfo(techniqueId);
                    info != nullptr && info->isAtLeast(budget.guaranteedBand))
                    guaranteeSatisfied = true;
            }
            return true;
        };

        const bool hasOffense = std::any_of(loadout.techniqueIds.begin(),
            loadout.techniqueIds.end(), [&data = data_](const std::string& id) {
                const auto* technique = data.technique(id);
                return technique != nullptr && technique->role == "offense";
            });
        if (!hasOffense) {
            std::vector<std::string> roles{"offense"};
            bool picked = false;
            if (!budget.guaranteedBand.empty() && budget.guaranteedSlots > 0 &&
                !guaranteeSatisfied) {
                const std::string minBand = powerBandRank(budget.minBand) >
                    powerBandRank(budget.guaranteedBand) ? budget.minBand
                                                         : budget.guaranteedBand;
                auto [ids, weights] = collectTechniqueCandidates(roles, minBand);
                const std::string pick = pickWeighted(rng, ids, weights);
                if (!pick.empty()) picked = addTechnique(pick);
            }
            if (!picked) {
                auto [ids, weights] = collectTechniqueCandidates(roles, {});
                addTechnique(pickWeighted(rng, ids, weights));
            }
        }
        // Fill remaining slots: defense first, then any combat technique.
        std::vector<std::string> fillRoles{"defense"};
        while (static_cast<int>(loadout.techniqueIds.size()) < budget.techniqueCount) {
            auto [ids, weights] = collectTechniqueCandidates(fillRoles, {});
            if (ids.empty()) {
                if (fillRoles.size() == 1 && fillRoles.front() == "defense") {
                    fillRoles = {"offense", "defense"};
                    auto fallback = collectTechniqueCandidates(fillRoles, {});
                    ids = std::move(fallback.first);
                    weights = std::move(fallback.second);
                }
            }
            if (ids.empty()) break;
            const std::string pick = pickWeighted(rng, ids, weights);
            if (!addTechnique(pick)) break;
        }
    }

    // 3. Armor.
    if (!pinnedArmor.empty()) {
        loadout.armorItemId = pinnedArmor;
    } else if (request.allowArmor && budget.allowArmor) {
        ItemPoolFilter armorFilter = ItemCatalog::filterFromBudget(budget, goldRate);
        armorFilter.tierMax = effectiveTierMax;
        armorFilter.categories = {"armor"};
        armorFilter.combatStyles.clear();
        armorFilter.requireShopEligible = true;
        armorFilter.excludeUnique = true;
        const auto picks = catalog_.select(armorFilter, 1, rng());
        if (!picks.empty()) loadout.armorItemId = picks.front();
    }

    // 4. Uniform profile (optional): deterministic catalog pick from the shared
    // budget, never overwriting a pinned signature weapon or armor.
    if (!request.uniformProfileId.empty()) {
        if (const auto* uniform = data_.uniformProfile(request.uniformProfileId)) {
            ItemPoolFilter filter;
            if (const auto* uniformBudget = resolveBudget(uniform->itemBudgetId, request.tier)) {
                filter = ItemCatalog::filterFromBudget(*uniformBudget, goldRate);
            } else {
                filter.tierMin = 0;
                filter.tierMax = effectiveTierMax;
            }
            filter.tierMax = std::min(filter.tierMax, effectiveTierMax);
            if (!uniform->categories.empty()) filter.categories = uniform->categories;
            if (filter.categories.empty()) filter.categories = {"armor"};
            filter.requiredTags = uniform->requiredTags;
            for (const auto& excluded : uniform->excludedIds) filter.excludedIds.push_back(excluded);
            filter.requireShopEligible = true;
            filter.excludeUnique = true;
            filter.goldPerSpiritStone = goldRate;
            const auto picks = catalog_.select(filter, std::max(1, uniform->count), rng());
            for (const auto& pick : picks) {
                if (pick == loadout.weaponItemId || pick == loadout.armorItemId) continue;
                loadout.uniformItemId = pick;
                break;
            }
        }
    }
    return loadout;
}

bool NpcLoadoutGenerator::applyLoadout(core::Character& actor,
                                       const NpcLoadout& loadout,
                                       bool replaceEquipped) const {
    bool changed = false;
    auto addAndEquip = [&](const std::string& itemId, const std::string& preferredSlot) {
        if (itemId.empty()) return false;
        const auto found = items_.items().find(itemId);
        if (found == items_.items().end()) return false;
        const auto& item = found->second;
        // Already equipped?
        for (const auto& [slot, equippedId] : actor.inventory.equipmentSlots) {
            (void)slot;
            if (equippedId == itemId) return false;
            if (const core::InventoryStack* stack = actor.inventory.stackFor(equippedId);
                stack != nullptr && stack->itemId == itemId)
                return false;
        }
        bool alreadyOwned = false;
        for (const auto& stack : actor.inventory.stacks)
            if (stack.itemId == itemId) alreadyOwned = true;
        if (!alreadyOwned) {
            actor.inventory.maximumWeight += item.weight + 1.0;
            if (!actor.inventory.add(item, 1)) return false;
            actor.inventory.maximumWeight -= item.weight + 1.0;
        }
        std::string slot = preferredSlot;
        if (slot.empty()) {
            if (const auto it = actor.inventory.equipmentSlots.find(preferredSlot);
                it == actor.inventory.equipmentSlots.end() && !item.equipmentSlots.empty())
                slot = item.equipmentSlots.front();
        }
        if (slot.empty() && !item.equipmentSlots.empty()) slot = item.equipmentSlots.front();
        if (slot.empty()) return false;
        if (actor.inventory.equipmentSlots.contains(slot) && !replaceEquipped) return false;
        for (const auto& stack : actor.inventory.stacks) {
            if (stack.itemId != itemId) continue;
            actor.inventory.equipmentSlots[slot] =
                !stack.instanceId.empty() ? stack.instanceId : stack.itemId;
            return true;
        }
        return false;
    };

    if (addAndEquip(loadout.weaponItemId, "main_hand")) changed = true;
    if (!loadout.armorItemId.empty()) {
        const auto armorIt = items_.items().find(loadout.armorItemId);
        const std::string slot = armorIt != items_.items().end() &&
                !armorIt->second.equipmentSlots.empty()
            ? armorIt->second.equipmentSlots.front() : std::string{};
        if (addAndEquip(loadout.armorItemId, slot)) changed = true;
    }
    if (!loadout.uniformItemId.empty()) {
        const auto uniformIt = items_.items().find(loadout.uniformItemId);
        const std::string slot = uniformIt != items_.items().end() &&
                !uniformIt->second.equipmentSlots.empty()
            ? uniformIt->second.equipmentSlots.front() : std::string{};
        if (addAndEquip(loadout.uniformItemId, slot)) changed = true;
    }
    for (const auto& techniqueId : loadout.techniqueIds) {
        if (std::find(actor.learnedCombatSkills.begin(), actor.learnedCombatSkills.end(),
                techniqueId) == actor.learnedCombatSkills.end()) {
            actor.learnedCombatSkills.push_back(techniqueId);
            changed = true;
        }
        if (const auto* technique = data_.technique(techniqueId)) {
            if (!technique->combatStyleId.empty()) {
                auto& style = actor.combatStyles[technique->combatStyleId];
                if (style.styleId.empty()) style.styleId = technique->combatStyleId;
                if (style.level < 1) style.level = 1;
            }
        }
    }
    if (!loadout.weaponItemId.empty()) {
        if (const auto found = items_.items().find(loadout.weaponItemId);
            found != items_.items().end() && !found->second.combatStyleId.empty()) {
            auto& style = actor.combatStyles[found->second.combatStyleId];
            if (style.styleId.empty()) style.styleId = found->second.combatStyleId;
            if (style.level < 1) style.level = 1;
        }
    }
    return changed;
}

} // namespace terra::systems
