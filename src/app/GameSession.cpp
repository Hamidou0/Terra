#include "GameSession.h"

#include "systems/AnatomyOutput.h"
#include "systems/BodySpeed.h"
#include "systems/CombatSpeedRules.h"
#include "systems/InformationEngine.h"
#include "systems/LootEngine.h"
#include "systems/NpcSimulationEngine.h"
#include "systems/NpcSocialEngine.h"
#include "systems/OrganizationSystem.h"
#include "systems/IngredientPool.h"
#include "systems/KitSystem.h"
#include "systems/MarketEngine.h"
#include "systems/SocietyEngine.h"
#include "systems/SaveManager.h"
#include "GameSessionInternal.h"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <unordered_map>
#include <map>
#include <cmath>
#include <exception>
#include <filesystem>
#include <fstream>
#include <functional>
#include <random>
#include <set>
#include <utility>

namespace terra::app {
namespace {

void propertyFarmGridSize(const registry::PropertyDefinition& property,
                          int& width, int& height) {
    if (property.landSize == "small") {
        width = 4;
        height = 3;
    } else if (property.landSize == "large") {
        width = 8;
        height = 5;
    } else {
        width = 6;
        height = 4;
    }
}

std::string farmCommandTargetId(const core::Command& command) {
    return !command.buildingId.empty() ? command.buildingId : command.actorId;
}

}

GameSession::GameSession(const registry::GameDataRegistry& data, const registry::ItemRegistry& items,
                         const config::BalanceConfig& balance)
    : data_(data), items_(items), balance_(balance),
      catalog_(data, items, &balance),
      loadoutGenerator_(data, items, catalog_, balance),
      cultivation_(data, balance), combat_(balance), derived_(data, balance),
      progression_(data, balance), techniqueProgression_(data, items, balance),
      combatStyleEngine_(data, items, balance),
      affinityProgression_(data, balance), activityEngine_(data, items, balance, &catalog_),
      farmSystem_(data, items, balance),
      equipmentEngine_(data, items, balance), injuryEngine_(data, balance),
      bloodEngine_(data, balance), consumableEngine_(data, balance),
      needsEngine_(balance), perceptionEngine_(data, balance),
      townEngine_(data, items, balance),
      townPulseEngine_(data, items, balance),
      infiltrationEngine_(data, balance),
      utilityEngine_(data, balance),
      mindEngine_(data, items, balance),
      questEngine_(data, items, balance),
      craftingEngine_(data.crafting()),
      craftingKnowledge_(data.crafting()),
      savePath_(defaultSavePath()) {
    equipmentEngine_.bindCraftingState(&state_.crafting);
    rng_.state = state_.rngState;
    cultivation_.bindRng(&rng_);
    derived_.bindItems(&items_);
    combat_.bindRng(&rng_);
    techniqueProgression_.bindRng(&rng_);
    activityEngine_.bindRng(&rng_);
}

const systems::PowerInfo* GameSession::itemPowerInfo(const std::string& itemId) const {
    return catalog_.itemInfo(itemId);
}

std::string GameSession::itemPowerSummary(const std::string& itemId) const {
    const auto* info = catalog_.itemInfo(itemId);
    const auto itemIt = items_.items().find(itemId);
    if (info == nullptr || itemIt == items_.items().end()) return {};
    std::string tierName = "Tier " + std::to_string(info->realmTier);
    if (const auto* tier = data_.crafting().materialTier(info->realmTier))
        if (!tier->name.empty()) tierName = tier->name;
    std::string band = info->powerBand;
    if (!band.empty()) band[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(band[0])));
    char ratioText[32];
    std::snprintf(ratioText, sizeof(ratioText), "%.2f", info->ratio);
    return band + " \xC2\xB7 " + tierName + " " + info->powerClass +
        " (" + ratioText + "x class average)";
}

std::optional<core::ItemDefinition> GameSession::itemDefinitionForStack(
        const std::string& itemId, const std::string& instanceId) const {
    const auto base = items_.items().find(itemId);
    if (base == items_.items().end()) return std::nullopt;
    if (instanceId.empty()) return base->second;
    const auto* crafted = craftedItem(instanceId);
    if (crafted == nullptr) return base->second;
    core::ItemDefinition view = base->second;
    view.name = crafted->name.empty() ? view.name : crafted->name;
    if (crafted->value > 0) view.value = crafted->value;
    view.tier = crafted->tier;
    view.rarity = crafted->rarity;
    for (const auto& [key, value] : crafted->stats) view.stats[key] = value;
    auto stat = [&view](const char* key) {
        const auto found = view.stats.find(key);
        return found == view.stats.end() ? 0.0 : found->second;
    };
    if (stat("physicalDamage") > 0.0) view.physicalDamage = stat("physicalDamage");
    if (stat("soulDamage") > 0.0) view.soulDamage = stat("soulDamage");
    if (stat("physicalReductionPercent") > 0.0)
        view.physicalReductionPercent = stat("physicalReductionPercent");
    if (stat("soulReductionPercent") > 0.0)
        view.soulReductionPercent = stat("soulReductionPercent");
    if (stat("absorptionCap") > 0.0) view.absorptionCap = stat("absorptionCap");
    if (stat("toolPower") > 0.0) view.toolPower = stat("toolPower");
    return view;
}

std::optional<systems::PowerInfo> GameSession::powerInfoForStack(
        const std::string& itemId, const std::string& instanceId) const {
    if (instanceId.empty()) {
        if (const auto* info = catalog_.itemInfo(itemId)) return *info;
        return std::nullopt;
    }
    const auto view = itemDefinitionForStack(itemId, instanceId);
    if (!view) return std::nullopt;
    return catalog_.evaluateItem(*view);
}

std::string GameSession::itemPowerSummaryForStack(const std::string& itemId,
                                                  const std::string& instanceId) const {
    if (instanceId.empty()) return itemPowerSummary(itemId);
    const auto info = powerInfoForStack(itemId, instanceId);
    const auto view = itemDefinitionForStack(itemId, instanceId);
    if (!info || !view) return {};
    std::string tierName = "Tier " + std::to_string(info->realmTier);
    if (const auto* tier = data_.crafting().materialTier(info->realmTier))
        if (!tier->name.empty()) tierName = tier->name;
    std::string band = info->powerBand;
    if (!band.empty()) band[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(band[0])));
    char ratioText[32];
    std::snprintf(ratioText, sizeof(ratioText), "%.2f", info->ratio);
    return band + " \xC2\xB7 " + tierName + " " + info->powerClass +
        " (" + ratioText + "x class average)";
}

std::string GameSession::techniquePowerSummary(const std::string& techniqueId) const {
    const auto* info = catalog_.techniqueInfo(techniqueId);
    if (info == nullptr) return {};
    std::string band = info->powerBand;
    if (!band.empty()) band[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(band[0])));
    char ratioText[32];
    std::snprintf(ratioText, sizeof(ratioText), "%.2f", info->ratio);
    return band + " \xC2\xB7 " + info->powerClass + " (" + ratioText + "x class average)";
}

const core::NpcObservationState* GameSession::npcObservation(
        const std::string& actorId) const {
    const auto found = state_.npcObservations.find(actorId);
    return found == state_.npcObservations.end() ? nullptr : &found->second;
}

int GameSession::npcLoadoutRevision(const std::string& actorId) const {
    const auto found = state_.npcLoadoutStates.find(actorId);
    return found == state_.npcLoadoutStates.end() ? 0 : found->second.revision;
}

bool GameSession::npcObservationStale(const std::string& actorId) const {
    const auto* observation = npcObservation(actorId);
    if (observation == nullptr) return false;
    return observation->revision < npcLoadoutRevision(actorId);
}

bool GameSession::buildNpcObservation(const std::string& actorId, std::string& name,
                                      double& difficulty, double& targetScore,
                                      std::vector<systems::ObservationFact>& facts,
                                      systems::PerceptionProfile& profile,
                                      int& revision) {
    revision = npcLoadoutRevision(actorId);
    core::Character targetCopy;
    std::string occupation;
    int realmTier = 0;
    if (actorId.rfind("bg:", 0) == 0) {
        const auto background = findBackgroundNpc(actorId);
        if (!background.has_value() || state_.backgroundNpcDead[background->townId].contains(actorId))
            return false;
        name = background->name;
        occupation = background->occupation;
        realmTier = background->realmTier;
        targetCopy = materializeBackgroundOpponent(*background);
    } else {
        const auto npc = std::find_if(state_.world.npcs.begin(), state_.world.npcs.end(),
            [&actorId](const core::Npc& entry) { return entry.persistentId == actorId; });
        if (npc == state_.world.npcs.end() || !npc->alive) return false;
        name = npc->character.name;
        occupation = npc->occupation;
        realmTier = std::max(0, npc->realmTier);
        targetCopy = npc->character;
    }
    targetScore = perceptionEngine_.discoverScore(targetCopy);
    difficulty = 20.0 + static_cast<double>(std::max(0, realmTier)) * 15.0;
    core::Character observerCopy = character();
    const auto targetCombatant = derived_.makeCombatant(targetCopy, name);
    const auto observerCombatant = derived_.makeCombatant(observerCopy, observerCopy.name);
    profile = perceptionEngine_.evaluate(character(), observerCombatant.powerRating,
                                         targetCombatant);

    std::vector<systems::ObservationFact> mundane;
    std::vector<systems::ObservationFact> detailed;
    std::vector<systems::ObservationFact> esoteric;

    // Visible/equipped gear.
    for (const auto& [slot, equipped] : targetCopy.inventory.equipmentSlots) {
        if (equipped.empty()) continue;
        std::string itemId = equipped;
        for (const auto& stack : targetCopy.inventory.stacks) {
            if (stack.itemId == equipped || (!stack.instanceId.empty() &&
                    stack.instanceId == equipped)) {
                itemId = stack.itemId;
                break;
            }
        }
        const auto itemFound = items_.items().find(itemId);
        if (itemFound == items_.items().end()) continue;
        const auto& item = itemFound->second;
        std::string visible = "wears " + item.name;
        if (!item.category.empty()) visible += " (" + item.category + ")";
        systems::ObservationFact visibleFact;
        visibleFact.text = visible;
        visibleFact.channel = systems::ObservationChannel::Mundane;
        visibleFact.itemId = itemId;
        mundane.push_back(std::move(visibleFact));
        const auto* info = catalog_.itemInfo(itemId);
        std::string band = info != nullptr ? info->powerBand : item.rarity;
        std::string tierName = "tier " + std::to_string(item.tier);
        if (const auto* tier = data_.crafting().materialTier(item.tier))
            if (!tier->name.empty()) tierName = tier->name;
        systems::ObservationFact detail;
        detail.text = "equipment: " + item.name + " [" + band + ", " + tierName +
            ", slot " + slot + "]";
        detail.channel = systems::ObservationChannel::Detailed;
        detail.itemId = itemId;
        detailed.push_back(std::move(detail));
        if (item.magical || item.tier >= 1 ||
            (info != nullptr && (info->powerBand == "rare" ||
                                 info->powerBand == "legendary"))) {
            systems::ObservationFact magic;
            magic.text = "qi traces run through " + item.name +
                (item.magical ? " (magical)" : " (spirit-forged)");
            magic.channel = systems::ObservationChannel::Esoteric;
            magic.itemId = itemId;
            magic.needsMagicalDetails = true;
            esoteric.push_back(std::move(magic));
        }
    }

    // Fighting styles (visible stance + exact ranks).
    for (const auto& [styleId, styleState] : targetCopy.combatStyles) {
        if (styleState.level <= 0 && styleState.styleId.empty()) continue;
        const auto* styleDef = data_.combatStyle(styleId);
        const std::string styleName = styleDef ? styleDef->name : styleId;
        systems::ObservationFact visible;
        visible.text = "moves with " + styleName + " habits";
        visible.channel = systems::ObservationChannel::Mundane;
        mundane.push_back(std::move(visible));
        systems::ObservationFact detail;
        detail.text = "style: " + styleName + " level " + std::to_string(styleState.level);
        detail.channel = systems::ObservationChannel::Detailed;
        detailed.push_back(std::move(detail));
    }

    // Learned techniques.
    for (const auto& techniqueId : targetCopy.learnedCombatSkills) {
        std::string techniqueName = techniqueId;
        std::string band;
        bool custom = false;
        bool flawed = false;
        if (const auto* technique = data_.technique(techniqueId)) {
            techniqueName = technique->name;
            if (const auto* info = catalog_.techniqueInfo(techniqueId))
                band = info->powerBand;
        } else {
            for (const auto& customTech : targetCopy.customTechniques)
                if (customTech.id == techniqueId) {
                    techniqueName = customTech.name;
                    custom = true;
                    break;
                }
        }
        if (const auto mastery = targetCopy.techniqueMastery.find(techniqueId);
            mastery != targetCopy.techniqueMastery.end() && mastery->second.flawRevealed)
            flawed = true;
        systems::ObservationFact detail;
        detail.text = "technique: " + techniqueName +
            (band.empty() ? (custom ? " [signature art]" : "") : " [" + band + "]");
        detail.channel = systems::ObservationChannel::Detailed;
        detail.techniqueId = techniqueId;
        detail.needsTechniqueDetails = true;
        detailed.push_back(std::move(detail));
        if (custom || flawed) {
            systems::ObservationFact esotericFact;
            esotericFact.text = custom
                ? "the form of " + techniqueName + " carries a personal qi signature"
                : techniqueName + " shows a hidden flaw in its circulation";
            esotericFact.channel = systems::ObservationChannel::Esoteric;
            esotericFact.techniqueId = techniqueId;
            esotericFact.needsTechniqueDetails = true;
            esotericFact.needsMagicalDetails = true;
            esoteric.push_back(std::move(esotericFact));
        }
    }

    // Coarse visible facts last so tier-1 clues prefer concrete gear/style.
    std::string realmName = targetCopy.cultivation.realmId;
    for (const auto& realm : data_.realms())
        if (realm.id == targetCopy.cultivation.realmId) realmName = realm.name;
    if (!occupation.empty()) {
        systems::ObservationFact fact;
        fact.text = "works as " + occupation;
        fact.channel = systems::ObservationChannel::Mundane;
        mundane.push_back(std::move(fact));
    }
    {
        systems::ObservationFact fact;
        fact.text = "cultivation sits around tier " + std::to_string(realmTier);
        fact.channel = systems::ObservationChannel::Mundane;
        mundane.push_back(std::move(fact));
    }
    {
        systems::ObservationFact fact;
        fact.text = "realm: " + realmName + " (tier " + std::to_string(realmTier) + ")";
        fact.channel = systems::ObservationChannel::Detailed;
        detailed.push_back(std::move(fact));
    }
    facts.clear();
    facts.insert(facts.end(), mundane.begin(), mundane.end());
    facts.insert(facts.end(), detailed.begin(), detailed.end());
    facts.insert(facts.end(), esoteric.begin(), esoteric.end());
    if (facts.empty()) {
        systems::ObservationFact fact;
        fact.text = "no notable gear or trained arts are visible";
        fact.channel = systems::ObservationChannel::Mundane;
        facts.push_back(std::move(fact));
    }
    return true;
}

double GameSession::itemNormalizedValue(const std::string& itemId,
                                        const std::string& instanceId) const {
    const auto view = itemDefinitionForStack(itemId, instanceId);
    if (!view) return 0.0;
    // Use the same tier-price-power normalization as catalog selection.
    const auto evaluation = catalog_.normalizedValue(*view,
        catalog_.defaultGoldPerSpiritStone());
    if (std::isfinite(evaluation) && evaluation > 0.0) return evaluation;
    return 0.0;
}

bool GameSession::marketAuctionAvailable(const std::string& townId) const {
    const auto* town = townEngine_.town(townId);
    if (town == nullptr) return false;
    for (const auto& building : town->buildings) {
        if (building.serviceType == "auction_house") return true;
        if (building.serviceType == "market" || building.serviceType == "spirit_market")
            return true;
    }
    return false;
}

bool GameSession::fulfilBuyOrder(const std::string& townId, const std::string& orderId,
                                 const std::string& itemId, int quantity,
                                 std::string& message) {
    const bool ok = systems::MarketEngine::fulfilBuyOrder(state_, items_, townId, orderId,
        itemId, quantity, message);
    if (ok) recordEvent(core::DomainEventType::Custom, message);
    return ok;
}

bool GameSession::createAuctionListing(const std::string& townId, const std::string& itemId,
                                       int quantity, int minimumBid, int durationDays,
                                       std::string& message) {
    if (!marketAuctionAvailable(townId)) {
        message = "This town has no auction service.";
        return false;
    }
    const bool ok = systems::MarketEngine::createAuction(state_, items_, townId, itemId,
        quantity, minimumBid, durationDays, message);
    if (ok) recordEvent(core::DomainEventType::Custom, message);
    return ok;
}

bool GameSession::placeAuctionBid(const std::string& listingId, int bid,
                                  std::string& message) {
    const bool ok = systems::MarketEngine::placeAuctionBid(state_, items_, listingId, bid,
        "player", message);
    if (ok) recordEvent(core::DomainEventType::Custom, message);
    return ok;
}

bool GameSession::dispatchCaravan(const std::string& originTownId,
                                  const std::string& destinationTownId,
                                  std::string& message) {
    const bool ok = systems::MarketEngine::dispatchCaravan(state_, data_, items_, catalog_,
        originTownId, destinationTownId, message);
    if (ok) recordEvent(core::DomainEventType::World, message);
    return ok;
}

systems::EncounterOutcome GameSession::resolveGroupEncounter(
        const systems::EncounterSetup& setup) {
    systems::EncounterEngine engine(data_, items_, balance_);
    const int lockTurns = character().cultivation.pendingActionLockTurns;
    auto outcome = engine.resolve(character(), setup);
    // Group fights consume the same regression action lock as duel bouts:
    // one locked turn per round fought (at least one exchange).
    if (lockTurns > 0)
        character().cultivation.pendingActionLockTurns =
            std::max(0, lockTurns - std::max(1, outcome.rounds));
    return outcome;
}

void GameSession::ensureNpcLoadoutSnapshot(core::Npc& npc) {
    if (state_.npcLoadoutStates.contains(npc.persistentId)) return;
    core::NpcLoadoutState snapshot;
    snapshot.actorId = npc.persistentId;
    snapshot.generatedDay = state_.world.day;
    snapshot.revision = 0;
    // Find authored budget/uniform and treat all currently equipped pieces as
    // pinned legacy gear so old saves are never silently rerolled.
    for (const auto& town : data_.towns()) {
        if (town.id != npc.settlementId) continue;
        for (const auto& definition : town.npcs) {
            if (definition.id != npc.persistentId) continue;
            snapshot.budgetId = definition.itemBudgetId;
            snapshot.uniformProfileId = definition.uniformProfileId;
        }
    }
    for (const auto& [slot, equipped] : npc.character.inventory.equipmentSlots) {
        (void)slot;
        if (equipped.empty()) continue;
        std::string itemId = equipped;
        for (const auto& stack : npc.character.inventory.stacks) {
            if (stack.itemId == equipped || (!stack.instanceId.empty() &&
                    stack.instanceId == equipped)) {
                itemId = stack.itemId;
                break;
            }
        }
        if (!items_.items().contains(itemId)) continue;
        if (std::find(snapshot.pinnedItemIds.begin(), snapshot.pinnedItemIds.end(), itemId) ==
            snapshot.pinnedItemIds.end())
            snapshot.pinnedItemIds.push_back(itemId);
    }
    state_.npcLoadoutStates[npc.persistentId] = std::move(snapshot);
}

bool GameSession::upgradeNpcLoadout(const std::string& actorId, const std::string& reason) {
    auto npcIt = std::find_if(state_.world.npcs.begin(), state_.world.npcs.end(),
        [&actorId](const core::Npc& npc) { return npc.persistentId == actorId; });
    if (npcIt == state_.world.npcs.end() || !npcIt->alive) return false;
    auto& npc = *npcIt;
    ensureNpcLoadoutSnapshot(npc);
    auto snapshotIt = state_.npcLoadoutStates.find(npc.persistentId);
    if (snapshotIt == state_.npcLoadoutStates.end()) return false;
    auto snapshot = snapshotIt->second;
    if (snapshot.budgetId.empty() || data_.itemBudget(snapshot.budgetId) == nullptr) return false;
    systems::NpcLoadoutRequest request;
    request.actorId = npc.persistentId;
    request.seedKey = "upgrade|" + npc.persistentId + "|" + reason + "|" +
        std::to_string(snapshot.revision + 1);
    request.tier = std::max(0, npc.realmTier);
    request.budgetId = snapshot.budgetId;
    request.uniformProfileId = snapshot.uniformProfileId;
    request.explicitItemIds = snapshot.pinnedItemIds;
    for (const auto& signature : snapshot.signatureItemIds)
        if (std::find(request.explicitItemIds.begin(), request.explicitItemIds.end(),
                signature) == request.explicitItemIds.end())
            request.explicitItemIds.push_back(signature);
    const auto loadout = loadoutGenerator_.generate(npc.character, request);
    if (loadout.weaponItemId.empty() && loadout.armorItemId.empty() &&
        loadout.uniformItemId.empty() && loadout.techniqueIds.empty())
        return false;
    loadoutGenerator_.applyLoadout(npc.character, loadout, true);
    ++snapshot.revision;
    snapshot.generatedDay = state_.world.day;
    snapshot.seed = systems::ItemCatalog::stableHash(request.seedKey);
    for (const auto& signature : loadout.signatureItemIds)
        if (std::find(snapshot.signatureItemIds.begin(), snapshot.signatureItemIds.end(),
                signature) == snapshot.signatureItemIds.end())
            snapshot.signatureItemIds.push_back(signature);
    snapshotIt->second = snapshot;
    if (npc.settlementId == state_.currentTownId) {
        recordEvent(core::DomainEventType::World, npc.character.name +
            " updates their gear after " + reason + ".");
    }
    return true;
}

void GameSession::refreshNpcProgression() {
    for (auto& npc : state_.world.npcs) {
        if (!npc.alive) continue;
        int realmTier = 0;
        for (std::size_t i = 0; i < data_.realms().size(); ++i)
            if (data_.realms()[i].id == npc.character.cultivation.realmId)
                realmTier = static_cast<int>(i);
        if (realmTier > npc.realmTier) {
            npc.realmTier = realmTier;
            if (!upgradeNpcLoadout(npc.persistentId, "realm breakthrough")) {
                // Even without a budget-derived upgrade, a realm change makes
                // prior observations stale under the same revision contract.
                ensureNpcLoadoutSnapshot(npc);
                auto& snapshot = state_.npcLoadoutStates[npc.persistentId];
                snapshot.generatedDay = state_.world.day;
                ++snapshot.revision;
            }
        }
    }
}

void GameSession::grantPromotionKits(const std::string& organizationId,
                                     const std::string& previousRankId,
                                     const std::string& newRankId) {
    const auto* organization = systems::OrganizationSystem::findOrganization(
        data_, organizationId);
    if (organization == nullptr || previousRankId == newRankId) return;
    const int previousIndex = systems::OrganizationSystem::rankIndex(*organization, previousRankId);
    const int newIndex = systems::OrganizationSystem::rankIndex(*organization, newRankId);
    if (newIndex <= previousIndex && previousIndex >= 0) return;
    for (int index = std::max(0, previousIndex + 1); index <= newIndex; ++index) {
        const auto& rank = organization->ranks[static_cast<std::size_t>(index)];
        if (state_.grantedPromotionKits.contains(organizationId + "|" +
                state_.character.name + "|" + rank.id))
            continue;
        for (const auto& kitId : rank.promotionKitIds) {
            const std::string seedKey = "promotion|" + organizationId + "|" +
                state_.character.name + "|" + rank.id;
            const auto items = systems::KitSystem::resolveById(data_, catalog_, kitId, seedKey);
            for (const auto& itemId : items) {
                const auto found = items_.items().find(itemId);
                if (found == items_.items().end()) continue;
                character().inventory.add(found->second, 1);
            }
        }
        state_.grantedPromotionKits.insert(organizationId + "|" +
            state_.character.name + "|" + rank.id);
    }
}

void GameSession::resetTransientRunState() {
    rng_.state = state_.rngState;
    lastNpcLocationHour_ = -1;
    lastMindHour_ = -1;
    lastStarvationEventDay_ = -1;
    lootSaltCounter_ = 0;
    duelSerial_ = 0;
    sleepDeprivationCheckHours_ = 0.0;
    events_.clear();
    unreadWorldEvents_ = 0;
    status_.clear();
    sparringSetup_ = SparringSetup{};
    sparringBoutActive_ = false;
    activityInterruptRequested_ = false;
    activityInterruptReason_.clear();
    clinicTimeSkip_ = false;
    traveling_ = false;
    presentPropertyId_.clear();
    townWalk_.cancel();
    townWalkNotice_.clear();
    townSlotCacheKey_.clear();
    townSlotCache_.clear();
    worldRegionCacheKey_.clear();
    worldRegionCache_ = {};
    localAreaCacheKey_.clear();
    localAreaCache_ = {};
    wildernessAreaCacheKey_.clear();
    wildernessAreaCache_ = {};
    clearWildernessReveal();
    defeatedWildernessActors_.clear();
    attackApproach_ = AttackApproachState{};
    pendingBattle_ = PendingBattle{};
    wildernessMotion_ = systems::WildernessMotion{};
    progression_.beginCombatEncounter();
    ++sessionGeneration_;
}

void GameSession::resetForNewGame() {
    state_ = core::GameState{};
    resetTransientRunState();
}

void GameSession::beginNewGame(core::Character character, const std::string& worldTemplateId,
                               bool masterMode, bool hardcoreMode) {
    state_ = core::GameState{};
    resetTransientRunState();
    state_.hasCharacter = true;
    state_.masterMode = masterMode;
    state_.hardcoreMode = hardcoreMode && !masterMode;
    state_.worldTemplateId = worldTemplateId;
    state_.crafting.evaluatorVersion = data_.crafting().balance().evaluatorVersion;
    state_.character = std::move(character);
    core::syncGoldCoinsToInventory(state_.character);
    for (auto& method : state_.character.cultivation.methods) {
        if (method.talentMultiplier <= 0.0) {
            const auto* definition = data_.method(method.id);
            method.talentMultiplier = systems::methodTalentFallback(
                balance_, definition ? definition->grade : "C");
        }
    }
    if (state_.character.cultivation.lastBreakthroughQiCost <= 0.0)
        state_.character.cultivation.lastBreakthroughQiCost = balance_.cultivation.startingBreakthroughQiCost;
    systems::refreshEffectiveMaximumQi(state_.character);
    state_.character.cultivation.qiRecoveryPerDay =
        cultivation_.calculateQiRecoveryPerDay(state_.character);
    ensureTownContent();
    if (const auto* town = townEngine_.town(state_.currentTownId); town != nullptr) {
        auto& space = systems::TownMapEngine::space(state_, town->id);
        const auto spawn = systems::TownMapEngine::townSpawnCell(*town);
        space.playerGridX = spawn.x;
        space.playerGridY = spawn.y;
    }
    ensureTravelSkills();
    updateNpcLocations();
    needsEngine_.refreshCondition(state_.character);
    for (auto& npc : state_.world.npcs) needsEngine_.refreshCondition(npc.character);
    refreshCarryCapacity();
    state_.checkpoint = {true, state_.character, state_.crafting};
    recordEncounteredMaterials();
    recordEvent(core::DomainEventType::CharacterCreated,
        state_.character.name + " begins a new journey as a " + state_.character.subraceName + ".");
}

void GameSession::recordEvent(core::DomainEventType type, const std::string& message) {
    events_.push_back({state_.world.day, type, message});
    if (type == core::DomainEventType::World) {
        ++unreadWorldEvents_;
        // Mirror world happenings into the persisted chronicle so the town
        // digest survives the transient event log.
        recordChronicle("world", message, 1);
    }
    if (events_.size() > 200) events_.erase(events_.begin(), events_.begin() + 50);
}

namespace {
double effectiveAttribute(const core::Character& character, const std::string& id) {
    return core::effectiveAttributeValue(character, id);
}

int materialQuantity(double quantity) {
    const double rounded = std::round(quantity);
    return std::abs(quantity - rounded) < 1e-6 ? static_cast<int>(rounded) : 0;
}

bool containsString(const std::vector<std::string>& values, const std::string& value) {
    return std::find(values.begin(), values.end(), value) != values.end();
}

double rarityMultiplier(const std::string& rarity) {
    if (rarity == "legendary") return 2.2;
    if (rarity == "precious") return 1.7;
    if (rarity == "rare") return 1.35;
    if (rarity == "uncommon") return 1.15;
    return 1.0;
}

int rarityRank(const std::string& rarity) {
    if (rarity == "legendary") return 5;
    if (rarity == "precious") return 4;
    if (rarity == "rare") return 3;
    if (rarity == "uncommon") return 2;
    return 1;
}

std::vector<std::string> inferCraftingDomains(const std::string& occupation) {
    std::string lower = occupation;
    std::transform(lower.begin(), lower.end(), lower.begin(),
        [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    if (lower.find("alchem") != std::string::npos ||
        lower.find("apothecary") != std::string::npos ||
        lower.find("herbal") != std::string::npos)
        return {"alchemy"};
    if (lower.find("smith") != std::string::npos ||
        lower.find("armorer") != std::string::npos ||
        lower.find("forge") != std::string::npos)
        return {"forging"};
    return {};
}
} // namespace

core::CraftResult GameSession::craft(core::CraftRequest request) {
    if (state_.crafting.evaluatorVersion <= 0)
        state_.crafting.evaluatorVersion = data_.crafting().balance().evaluatorVersion;
    const CraftStation station = resolveCraftStation(request.domain);
    if (!station.available) {
        core::CraftResult refused;
        refused.valid = false;
        refused.error = request.domain == "forging"
            ? "No forge available. Find a weaponsmith or spirit forge, or build a forge workshop."
            : "No alchemy bench available. Find an alchemist, or build an alchemy lab at a property.";
        return refused;
    }
    const auto* schematic = request.freeCraft
        ? nullptr : data_.crafting().schematic(request.schematicId);
    const int schematicTier = schematic ? schematic->tier : 0;
    if (station.tier < schematicTier) {
        core::CraftResult refused;
        refused.valid = false;
        refused.error = station.source + " (tier " + std::to_string(station.tier) +
            ") cannot handle tier-" + std::to_string(schematicTier) + " schematics.";
        return refused;
    }
    // A better station than the recipe needs widens the workable bands.
    const double ease = std::clamp((station.tier - schematicTier) * 0.05, 0.0, 0.25);
    request.plan.scores.accuracy = std::clamp(request.plan.scores.accuracy + ease, 0.0, 1.0);
    request.plan.scores.timing = std::clamp(request.plan.scores.timing + ease, 0.0, 1.0);
    request.plan.scores.stability = std::clamp(request.plan.scores.stability + ease, 0.0, 1.0);
    request.plan.scores.qiBinding = std::clamp(request.plan.scores.qiBinding + ease, 0.0, 1.0);
    core::CraftResult result = craftingEngine_.evaluate(request);
    if (!result.valid) return result;
    applyStationQuality(result, station);

    auto& knowledge = state_.crafting.knowledge;
    if (result.freeCraft && result.item.unidentified) {
        const bool identified =
            containsString(knowledge.identifiedTemplates, result.matchedSchematicId) ||
            containsString(knowledge.discoveredSchematics, result.matchedSchematicId) ||
            containsString(data_.crafting().balance().starterSchematicIds,
                result.matchedSchematicId);
        if (identified) {
            result.item.unidentified = false;
            result.item.name = result.item.baseName;
            result.unknown = false;
        }
    }
    if (!result.freeCraft) {
        result.item.unidentified = false;
        result.item.name = result.item.baseName;
        result.unknown = false;
    }

    const double craftingDivineSense = effectiveAttribute(character(), "divine_sense");
    for (const auto& lot : request.lots) {
        if (const auto* material = data_.crafting().material(lot.materialId))
            craftingKnowledge_.encounterMaterial(state_.crafting.knowledge, *material,
                craftingDivineSense);
    }
    core::Inventory backup = state_.character.inventory;
    std::vector<std::pair<std::string, int>> consumed;
    for (const auto& lot : request.lots) {
        const int quantity = materialQuantity(lot.quantity);
        if (quantity <= 0) {
            result.valid = false;
            result.error = "Crafting material quantities must be positive whole numbers";
            return result;
        }
        int available = 0;
        for (const auto& stack : state_.character.inventory.stacks)
            if (stack.itemId == lot.materialId) available += stack.quantity;
        if (available < quantity) {
            result.valid = false;
            result.error = "Not enough " + lot.materialId + " in inventory";
            return result;
        }
        consumed.emplace_back(lot.materialId, quantity);
    }
    for (const auto& [itemId, quantity] : consumed) {
        const auto item = items_.items().find(itemId);
        if (item == items_.items().end() ||
            !state_.character.inventory.remove(itemId, quantity, item->second.weight)) {
            state_.character.inventory = std::move(backup);
            result.valid = false;
            result.error = "Unable to consume crafting materials";
            return result;
        }
    }

    const auto templateIt = items_.items().find(result.item.templateId);
    if (templateIt == items_.items().end()) {
        state_.character.inventory = std::move(backup);
        result.valid = false;
        result.error = "Crafted output template is missing: " + result.item.templateId;
        return result;
    }
    core::ItemDefinition output = templateIt->second;
    output.maximumDurability = std::max(1, result.item.maximumDurability > 0
        ? result.item.maximumDurability : output.maximumDurability);
    output.tier = result.item.tier;
    output.rarity = result.item.rarity;
    if (!result.item.attributeRequirements.empty())
        output.attributeRequirements = result.item.attributeRequirements;
    for (const auto& [key, value] : result.item.stats) output.stats[key] = value;
    if (result.item.stats.contains("physicalDamage"))
        output.physicalDamage = result.item.stats.at("physicalDamage");
    if (result.item.stats.contains("soulDamage"))
        output.soulDamage = result.item.stats.at("soulDamage");
    if (result.item.stats.contains("maximumDurability"))
        output.maximumDurability = std::max(1,
            static_cast<int>(std::round(result.item.stats.at("maximumDurability"))));
    if (result.item.stats.contains("runeSlots"))
        output.runeSlots = std::max(0,
            static_cast<int>(std::round(result.item.stats.at("runeSlots"))));
    if (result.item.stats.contains("physicalDefense"))
        output.stats["physicalDefense"] = result.item.stats.at("physicalDefense");
    if (result.item.stats.contains("physicalReductionPercent"))
        output.physicalReductionPercent = result.item.stats.at("physicalReductionPercent");
    if (result.item.stats.contains("absorptionCap"))
        output.absorptionCap = result.item.stats.at("absorptionCap");

    const auto* tierDefinition = data_.crafting().materialTier(result.item.tier);
    const double pricePower = tierDefinition ? tierDefinition->pricePower : 1.0;
    output.value = std::max(1, static_cast<int>(std::lround(
        static_cast<double>(output.value) * pricePower *
        rarityMultiplier(result.item.rarity))));
    result.item.value = output.value;
    result.item.maximumDurability = output.maximumDurability;
    result.item.durability = result.item.maximumDurability;
    const auto* family = data_.crafting().outputFamily(result.item.family);
    const bool stackable = family && family->stackable && !result.item.unidentified;
    bool stacked = false;
    if (stackable) {
        for (const auto& existing : state_.crafting.craftedItems) {
            if (existing.fingerprint != result.item.fingerprint ||
                existing.family != result.item.family) continue;
            for (auto& stack : state_.character.inventory.stacks) {
                if (stack.instanceId != existing.instanceId) continue;
                stack.quantity += 1;
                state_.character.inventory.carriedWeight += output.weight;
                result.item = existing;
                stacked = true;
                break;
            }
            if (stacked) break;
        }
    }
    if (!stacked) {
        // Ensure a generated instance ID is unique even when the same
        // deterministic inputs are crafted more than once.
        std::string instanceId = result.item.instanceId;
        bool duplicate = false;
        for (const auto& item : state_.crafting.craftedItems)
            if (item.instanceId == instanceId) duplicate = true;
        if (duplicate) {
            instanceId = result.item.instanceId + "_" +
                std::to_string(state_.crafting.nextInstanceNumber++);
            result.item.instanceId = instanceId;
        }
        if (!state_.character.inventory.addInstance(output, instanceId, result.item.durability)) {
            state_.character.inventory = std::move(backup);
            result.valid = false;
            result.error = "Inventory is too full to hold the crafted item";
            return result;
        }
        state_.crafting.craftedItems.push_back(result.item);
    }

    for (const auto& byproduct : result.byproducts) {
        const auto byproductItem = items_.items().find(byproduct);
        if (byproductItem != items_.items().end())
            state_.character.inventory.add(byproductItem->second, 1);
    }

    const std::string knowledgeSchematic = !result.matchedSchematicId.empty()
        ? result.matchedSchematicId : request.schematicId;
    if (!request.freeCraft)
        craftingKnowledge_.discoverSchematic(knowledge, request.schematicId);
    else if (result.success && !result.matchedSchematicId.empty() &&
             result.matchedSchematicId != "free_craft_failed")
        craftingKnowledge_.discoverSchematic(knowledge, result.matchedSchematicId);
    const double focus = (request.plan.scores.accuracy + request.plan.scores.timing +
        request.plan.scores.stability) / 3.0;
    if (result.success && !request.freeCraft) {
        craftingKnowledge_.recordSuccess(knowledge, request.schematicId, focus, result.fit);
        const int crafts = ++knowledge.recipeCrafts[request.schematicId];
        const int level = std::min(data_.crafting().balance().recipeEvolutionMaximumLevel,
            crafts / std::max(1, data_.crafting().balance().recipeEvolutionCrafts));
        knowledge.recipeLevels[request.schematicId] = std::max(0, level);
    }
    // Insight-heavy cultivators can diagnose how far each process amount was
    // from the recipe's target. Divine Sense supplies the spiritual half.
    const int insightValue = static_cast<int>(std::floor(effectiveAttribute(character(), "insight")));
    const int divineSenseValue = static_cast<int>(std::floor(
        effectiveAttribute(character(), "divine_sense")));
    if (!request.freeCraft && result.success &&
        insightValue >= data_.crafting().balance().insightFeedbackMinimum &&
        divineSenseValue >= data_.crafting().balance().divineSenseFeedbackMinimum) {
        if (const auto* schematic = data_.crafting().schematic(request.schematicId)) {
            for (const auto& [processId, range] : schematic->targetOperationAmounts) {
                double actual = 0.0;
                for (std::size_t index = 0; index < request.plan.operations.size(); ++index) {
                    if (request.plan.operations[index] != processId) continue;
                    actual = index < request.plan.operationAmounts.size()
                        ? request.plan.operationAmounts[index]
                        : (data_.crafting().process(processId)
                            ? data_.crafting().process(processId)->defaultAmount : 0.0);
                    break;
                }
                if (actual < range.minimum) {
                    result.feedback.push_back(processId + ": " + std::to_string(
                        static_cast<int>(std::lround(actual))) + " is " + std::to_string(
                        static_cast<int>(std::lround(range.minimum - actual))) +
                        " below the target range");
                } else if (actual > range.maximum) {
                    result.feedback.push_back(processId + ": " + std::to_string(
                        static_cast<int>(std::lround(actual))) + " is " + std::to_string(
                        static_cast<int>(std::lround(actual - range.maximum))) +
                        " above the target range");
                } else {
                    result.feedback.push_back(processId + ": within target range");
                }
            }
        }
    }
    core::ExperimentRecord record;
    record.schematicId = knowledgeSchematic;
    record.family = result.family;
    record.fingerprint = result.fingerprint;
    record.success = result.success;
    record.explanation = result.success ? result.outcome : result.failureReason;
    record.byproducts = result.byproducts;
    record.defects = result.defects;
    craftingKnowledge_.recordExperiment(knowledge, record);

    double hours = 0.0;
    for (const auto& operation : request.plan.operations) {
        const auto* process = data_.crafting().process(operation);
        if (process) hours += process->timeHours;
    }
    if (hours > 0.0) advanceHours(physicalDurationHours(hours));
    recordEvent(core::DomainEventType::Item,
        result.success ? "Crafted " + result.item.name
                       : "Crafting failed: " + result.failureReason);
    return result;
}

core::CraftResult GameSession::previewCraft(const core::CraftRequest& request) const {
    return craftingEngine_.preview(request);
}

bool GameSession::consumeCraftingMaterials(const std::vector<core::MaterialLot>& lots,
                                           std::string& message) {
    for (const auto& lot : lots) {
        const int quantity = materialQuantity(lot.quantity);
        if (quantity <= 0) continue;
        int available = 0;
        for (const auto& stack : state_.character.inventory.stacks)
            if (stack.itemId == lot.materialId) available += stack.quantity;
        if (available < quantity) {
            message = "Not enough " + lot.materialId + " to lose.";
            return false;
        }
    }
    const core::Inventory backup = state_.character.inventory;
    for (const auto& lot : lots) {
        const int quantity = materialQuantity(lot.quantity);
        if (quantity <= 0) continue;
        const auto item = items_.items().find(lot.materialId);
        if (item == items_.items().end() ||
            !state_.character.inventory.remove(lot.materialId, quantity, item->second.weight)) {
            state_.character.inventory = backup;
            message = "Unable to consume crafting materials.";
            return false;
        }
    }
    message = "The failed batch ruins the selected materials.";
    return true;
}

const core::Npc* GameSession::npc(const std::string& persistentId) const {
    for (const auto& entry : state_.world.npcs)
        if (entry.persistentId == persistentId) return &entry;
    return nullptr;
}

std::string GameSession::craftingDomainForItem(const core::CraftedItemInstance& item) const {
    if (!item.matchedSchematicId.empty()) {
        if (const auto* schematic = data_.crafting().schematic(item.matchedSchematicId))
            return schematic->requiredSkill;
    }
    if (item.family == "pill" || item.family == "tonic" || item.family == "powder" ||
        item.family == "rune" || item.family == "byproduct")
        return "alchemy";
    return "forging";
}

int GameSession::appraisalFee(const core::CraftedItemInstance& item) const {
    double difficulty = 10.0;
    if (const auto* schematic = data_.crafting().schematic(item.matchedSchematicId))
        difficulty = schematic->difficulty;
    const auto& balance = data_.crafting().balance();
    return std::max(1, static_cast<int>(std::lround(
        balance.appraisalBaseFee + difficulty * balance.appraisalFeePerDifficulty)));
}

std::string GameSession::craftingDomainForMaterial(const std::string& category) const {
    if (category == "ore" || category == "metal" || category == "mineral" ||
        category == "byproduct" || category == "hide" || category == "shell" ||
        category == "antler" || category == "feather")
        return "forging";
    return "alchemy";
}

int GameSession::appraisalFeeForMaterial(const std::string& materialId) const {
    const auto* material = data_.crafting().material(materialId);
    if (!material) return 0;
    const auto& balance = data_.crafting().balance();
    double normalized = material->potency * 4.0;
    if (const auto found = items_.items().find(materialId);
        found != items_.items().end()) {
        const double pricePower = std::max(1.0, data_.crafting().pricePower(material->tier));
        normalized = static_cast<double>(found->second.value) / pricePower;
    }
    return std::max(1, static_cast<int>(std::lround(
        balance.appraisalMaterialBaseFee +
        static_cast<double>(material->tier) * balance.appraisalMaterialFeePerTier +
        normalized * balance.appraisalMaterialValueFraction)));
}

bool GameSession::isMaterialFullyIdentified(const std::string& materialId) const {
    const auto* material = data_.crafting().material(materialId);
    if (!material || !isMaterialKnown(materialId)) return false;
    const auto& observed = state_.crafting.knowledge.observedMaterialTraits;
    for (const auto& [traitId, value] : material->traits) {
        (void)value;
        if (std::find(observed.begin(), observed.end(), materialId + ":" + traitId) ==
            observed.end())
            return false;
    }
    return true;
}

bool GameSession::isMaterialKnown(const std::string& materialId) const {
    return craftingKnowledge_.knowsMaterial(state_.crafting.knowledge, materialId);
}

std::string GameSession::materialDisplayName(const std::string& materialId) const {
    const auto* material = data_.crafting().material(materialId);
    if (!material) return {};
    if (isMaterialKnown(materialId)) return material->name;
    std::string category = material->category.empty() ? "material" : material->category;
    if (!category.empty())
        category[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(category[0])));
    return "Unknown " + category;
}

void GameSession::recordEncounteredMaterials() {
    const double divineSense = effectiveAttribute(character(), "divine_sense");
    for (const auto& stack : state_.character.inventory.stacks) {
        const auto* material = data_.crafting().material(stack.itemId);
        if (material && stack.quantity > 0)
            craftingKnowledge_.encounterMaterial(state_.crafting.knowledge, *material, divineSense);
    }
}

int GameSession::realmTier() const {
    return data_.crafting().realmTierFor(state_.character.cultivation.realmId);
}

bool GameSession::beginKnowledgeStudy(const std::string& listId, const std::string& materialId,
                                      const std::string& teacherId, std::string& message) {
    if (state_.activity.active) {
        message = "Stop the current activity before beginning study.";
        return false;
    }
    const registry::KnowledgeListDefinition* list = data_.crafting().knowledgeList(listId);
    if (!list && !materialId.empty()) {
        if (const auto* material = data_.crafting().material(materialId))
            list = data_.crafting().knowledgeListForMaterial(*material);
    }
    if (!list) {
        message = "That material knowledge is not recorded.";
        return false;
    }
    const double divineSense = effectiveAttribute(character(), "divine_sense");
    const int realmGapForStudy = std::max(0, list->minimumTier - realmTier());
    if (realmGapForStudy > 0 && divineSense + 1.0e-9 < list->hiddenTraitDivineSense) {
        message = "This knowledge is beyond your cultivation and Divine Sense. "
            "Raise your realm or Divine Sense before attempting it.";
        return false;
    }
    std::string targetId;
    double baseHours = list->baseStudyHours;
    if (!materialId.empty()) {
        const auto* material = data_.crafting().material(materialId);
        if (!material) {
            message = "That material is not recorded.";
            return false;
        }
        if (isMaterialKnown(materialId)) {
            message = "You already know " + material->name + ".";
            return false;
        }
        const bool held = std::any_of(state_.character.inventory.stacks.begin(),
            state_.character.inventory.stacks.end(), [&materialId](const auto& stack) {
                return stack.itemId == materialId && stack.quantity > 0;
            });
        if (!held) {
            message = "You need a sample of that material to study it.";
            return false;
        }
        baseHours = std::max(24.0, list->baseStudyHours * 0.35);
        targetId = "material:" + materialId;
    } else {
        if (craftingKnowledge_.knowsKnowledgeList(state_.crafting.knowledge, listId)) {
            message = "You have already learned " + list->name + ".";
            return false;
        }
        if (!teacherId.empty()) {
            const core::Npc* teacher = npc(teacherId);
            if (!teacher || !teacher->alive || teacher->settlementId != state_.currentTownId ||
                teacher->currentLocationId != teacher->workplaceId) {
                message = "That teacher is not available at their workshop.";
                return false;
            }
            if (!containsString(teacher->teachingKnowledgeLists, listId)) {
                message = teacher->character.name + " does not teach " + list->name + ".";
                return false;
            }
            baseHours *= 0.7;
            targetId = "list:" + listId;
        } else {
            const core::ItemDefinition* book = nullptr;
            for (const auto& [itemId, item] : items_.items()) {
                (void)itemId;
                if (std::find(item.knowledgeListIds.begin(), item.knowledgeListIds.end(),
                        listId) != item.knowledgeListIds.end() &&
                    std::any_of(state_.character.inventory.stacks.begin(),
                        state_.character.inventory.stacks.end(), [&itemId](const auto& stack) {
                            return stack.itemId == itemId && stack.quantity > 0;
                        })) {
                    book = &item;
                    break;
                }
            }
            if (!book) {
                message = "You need a codex or a teacher for " + list->name + ".";
                return false;
            }
            if (book->studyHours > 0.0) baseHours = std::min(baseHours, book->studyHours);
            targetId = "list:" + listId;
        }
    }
    const double insight = effectiveAttribute(character(), "insight");
    const double comprehension = std::clamp(std::pow(
        list->requiredInsight / std::max(1.0, insight), 1.5), 0.15, 12.0);
    const double aboveRealm = std::pow(1.8, static_cast<double>(realmGapForStudy));
    const int totalHours = std::max(1, static_cast<int>(std::lround(
        baseHours * comprehension * aboveRealm)));
    std::string error;
    if (!activityEngine_.start(state_.activity, character(), core::ActivityKind::MaterialStudy,
        targetId, totalHours, error)) {
        message = error;
        return false;
    }
    message = "Began studying " + list->name + " for " + std::to_string(totalHours) + " hours.";
    recordEvent(core::DomainEventType::Training, message);
    return true;
}

void GameSession::finishKnowledgeStudy(const std::string& targetId) {
    const double divineSense = effectiveAttribute(character(), "divine_sense");
    if (targetId.rfind("material:", 0) == 0) {
        const std::string materialId = targetId.substr(9);
        if (const auto* material = data_.crafting().material(materialId)) {
            craftingKnowledge_.observeMaterial(state_.crafting.knowledge, *material, divineSense);
            recordEvent(core::DomainEventType::Training,
                "Studied " + material->name + " and learned its properties.");
        }
        return;
    }
    if (targetId.rfind("list:", 0) == 0) {
        const std::string listId = targetId.substr(5);
        const auto* list = data_.crafting().knowledgeList(listId);
        craftingKnowledge_.learnKnowledgeList(state_.crafting.knowledge, listId, divineSense);
        if (list)
            recordEvent(core::DomainEventType::Training,
                "Mastered " + list->name + ".");
    }
}

const core::CraftedItemInstance* GameSession::craftedItem(const std::string& instanceId) const {
    for (const auto& item : state_.crafting.craftedItems)
        if (item.instanceId == instanceId) return &item;
    return nullptr;
}

core::CommandResult GameSession::execute(const core::Command& command) {
    core::CommandResult result;
    if (!state_.hasCharacter && command.type != core::CommandType::Load &&
        command.type != core::CommandType::Save) {
        result.message = "No character is loaded.";
        return result;
    }
    // Reconcile gold before running the command (so setup code that assigns
    // goldCoins directly still sees its coins in the pack) and afterwards (so
    // commands that add/remove the gold_coin stack directly update the purse).
    if (state_.hasCharacter) core::syncGoldCoinsToInventory(state_.character);
    struct GoldCoinCommandSync {
        core::GameState& state;
        ~GoldCoinCommandSync() {
            if (state.hasCharacter) core::syncGoldCoinsFromInventory(state.character);
        }
    } goldCoinSync{state_};
    // Raising to act on something else ends a walk in progress. Saving keeps
    // it running; loading replaces the transient state below.
    const bool keepsWalk = command.type == core::CommandType::WalkInTown ||
        command.type == core::CommandType::EnterBuilding ||
        command.type == core::CommandType::AdvanceActivity ||
        command.type == core::CommandType::Save ||
        command.type == core::CommandType::Load;
    if (!keepsWalk) {
        cancelTownWalk();
        cancelPendingAttackApproach();
    }
    if (state_.jailedUntilDay > 0 && state_.world.day >= state_.jailedUntilDay) {
        state_.jailedUntilDay = 0;
        state_.jailTownId.clear();
    }
    if (sparringBoutActive_) {
        switch (command.type) {
        case core::CommandType::LeaveLocation:
        case core::CommandType::LeaveLocalArea:
        case core::CommandType::LeaveBuilding:
        case core::CommandType::TravelToTown:
        case core::CommandType::TravelToLocation:
        case core::CommandType::EnterWorldCell:
        case core::CommandType::EnterBuilding:
        case core::CommandType::EnterHiddenSite:
        case core::CommandType::ChangeLocalLayer:
        case core::CommandType::UseTeleportFormation:
            result.message = "You cannot leave while a bout is in progress.";
            return result;
        default:
            break;
        }
    }
    if (state_.jailedUntilDay > state_.world.day &&
        command.type != core::CommandType::AdvanceDay &&
        command.type != core::CommandType::Save &&
        command.type != core::CommandType::Load) {
        result.message = "You are held in the town jail until day " +
            std::to_string(state_.jailedUntilDay) + ". Rest the days away.";
        return result;
    }
    // Town alarms fade over days.
    for (auto& [townId, space] : state_.townSpace) {
        if (space.alarmLevel > 0 && space.alarmUntilDay > 0 &&
            state_.world.day > space.alarmUntilDay) {
            space.alarmLevel = std::max(0, space.alarmLevel - 1);
            space.alarmUntilDay = space.alarmLevel > 0
                ? state_.world.day + balance_.townSpace.alarmDecayDays : 0;
            (void)townId;
        }
    }
    if (state_.hasCharacter) needsEngine_.refreshCondition(state_.character);
    switch (command.type) {
        case core::CommandType::Meditate: {
            const auto meditation = cultivation_.meditate(character(), character().cultivation,
                command.amount, currentAmbientDensity(), currentElementalFactor());
            result.success = meditation.success;
            result.message = meditation.message;
            if (meditation.success) {
                advanceHours(command.amount);
                awardEnvironmentAttunement(command.amount);
                recordEvent(core::DomainEventType::Meditation,
                    "Meditated for " + std::to_string(command.amount) + " hours; Qi +" +
                    std::to_string(meditation.qiGained) + ", max Qi +" +
                    std::to_string(meditation.maximumQiGained) + ".");
            }
            return result;
        }
        case core::CommandType::AttemptBreakthrough: {
            const auto breakthrough = cultivation_.attemptBreakthrough(character(), character().cultivation);
            result.success = breakthrough.success;
            result.message = breakthrough.message;
            if (breakthrough.success) {
                needsEngine_.refreshCondition(state_.character);
                questEngine_.recordRealm(state_, character().cultivation.realmId);
                recordEvent(core::DomainEventType::Breakthrough, breakthrough.message);
            }
            return result;
        }
        case core::CommandType::BreakthroughChoice: {
            const auto encounter = cultivation_.advanceBreakthroughEncounter(character(),
                character().cultivation, command.encounterChoice);
            result.success = encounter.success;
            result.message = encounter.message;
            if (encounter.success) {
                needsEngine_.refreshCondition(state_.character);
                questEngine_.recordRealm(state_, character().cultivation.realmId);
                recordEvent(core::DomainEventType::Breakthrough, encounter.message);
            }
            return result;
        }
        case core::CommandType::SwitchMethod: {
            result.success = cultivation_.switchActiveMethod(character(), command.targetId);
            result.message = result.success ? "Active cultivation method changed."
                                            : "That method is not in the character's grimoire.";
            if (result.success)
                recordEvent(core::DomainEventType::MethodChanged, command.targetId.empty()
                    ? "Stopped active cultivation." : "Began cultivating " + command.targetId + ".");
            return result;
        }
        case core::CommandType::AdvanceDay: {
            // Step the day hour by hour so an active job or forced sleep
            // advances exactly like the world clock instead of passing 24
            // hours in one lump.
            const double startClock =
                static_cast<double>(state_.world.day) * 24.0 + state_.hoursIntoDay;
            for (int hour = 0; hour < 24; ++hour) {
                if (state_.activity.active) {
                    core::Command advance;
                    advance.type = core::CommandType::AdvanceActivity;
                    advance.amount = 1.0;
                    execute(advance);
                } else {
                    advanceHours(1.0);
                }
            }
            // An interrupted activity can leave the day a quantum short;
            // AdvanceDay always passes a full 24 hours of clock time.
            const auto clockNow = [this] {
                return static_cast<double>(state_.world.day) * 24.0 +
                    state_.hoursIntoDay;
            };
            for (int guard = 0; guard < 48 && clockNow() - startClock < 24.0 - 1.0e-6;
                 ++guard)
                advanceHours(std::min(1.0, 24.0 - (clockNow() - startClock)));
            result.success = true;
            result.message = "One day passes; the world continues moving.";
            return result;
        }
        case core::CommandType::StudyManual: {
            {
                auto customStack = std::find_if(character().inventory.stacks.begin(),
                    character().inventory.stacks.end(),
                    [&command](const core::InventoryStack& stack) {
                        return stack.instanceId == command.targetId &&
                            !stack.customTechniqueId.empty();
                    });
                if (customStack != character().inventory.stacks.end()) {
                    if (!techniqueProgression_.resolveTechnique(character(),
                            customStack->customTechniqueId) &&
                        customStack->customTechnique) {
                        character().customTechniques.push_back(*customStack->customTechnique);
                    }
                    const auto resolved = techniqueProgression_.resolveTechnique(character(),
                        customStack->customTechniqueId);
                    if (!resolved) {
                        result.message = "That manual's technique is lost.";
                        return result;
                    }
                    if (std::find(character().learnedCombatSkills.begin(),
                            character().learnedCombatSkills.end(), resolved->id) !=
                        character().learnedCombatSkills.end()) {
                        result.message = "That technique is already learned.";
                        return result;
                    }
                    character().learnedCombatSkills.push_back(resolved->id);
                    core::TechniqueMasteryState mastery;
                    mastery.techniqueId = resolved->id;
                    mastery.rank = std::max(1, resolved->rank);
                    mastery.sourceRank = mastery.rank;
                    character().techniqueMastery.emplace(resolved->id, std::move(mastery));
                    character().inventory.stacks.erase(customStack);
                    result.success = true;
                    result.message = "Studied the written manual and learned " +
                        resolved->name + ".";
                    recordEvent(core::DomainEventType::Item, result.message);
                    return result;
                }
            }
            const auto item = items_.items().find(command.targetId);
            if (item == items_.items().end() || item->second.grantedSkillId.empty()) {
                result.message = "That item is not a readable manual.";
                return result;
            }
            const bool owned = std::any_of(character().inventory.stacks.begin(), character().inventory.stacks.end(),
                [&command](const auto& stack) { return stack.itemId == command.targetId && stack.quantity > 0; });
            if (!owned) {
                result.message = "The manual is not in the character's inventory.";
                return result;
            }
            const auto& skillId = item->second.grantedSkillId;
            if (std::find(character().learnedCombatSkills.begin(), character().learnedCombatSkills.end(), skillId) !=
                character().learnedCombatSkills.end()) {
                std::string advancement;
                result.success = techniqueProgression_.studyManualAdvancement(character(),
                    skillId, advancement);
                result.message = advancement;
                if (result.success)
                    recordEvent(core::DomainEventType::Item, result.message);
                return result;
            }
            if (const auto* technique = data_.technique(skillId)) {
                std::string styleReason;
                if (!combatStyleEngine_.canLearnTechnique(character(), *technique, styleReason)) {
                    result.message = styleReason;
                    return result;
                }
            }
            character().learnedCombatSkills.push_back(skillId);
            if (const auto* technique = data_.technique(skillId)) {
                core::TechniqueMasteryState mastery;
                mastery.techniqueId = skillId;
                mastery.rank = std::max(1, technique->rank);
                mastery.sourceRank = mastery.rank;
                character().techniqueMastery.emplace(skillId, std::move(mastery));
            }
            const std::string qualityNote = techniqueProgression_.applyManualSourceQuality(
                character(), skillId,
                item->second.sourceQuality.empty() ? "Common" : item->second.sourceQuality);
            result.success = true;
            result.message = "Studied " + item->second.name + " and learned " + skillId + "." +
                qualityNote;
            recordEvent(core::DomainEventType::Item, result.message);
            return result;
        }
        case core::CommandType::LearnCombatTechnique: {
            const auto* technique = data_.technique(command.targetId);
            if (!technique) {
                result.message = "Unknown combat technique.";
                return result;
            }
            if (std::find(character().learnedCombatSkills.begin(), character().learnedCombatSkills.end(),
                technique->id) != character().learnedCombatSkills.end()) {
                result.message = "That technique is already learned.";
                return result;
            }
            const auto* town = townEngine_.town(state_.currentTownId);
            if (!town) {
                result.message = "You are not in a town.";
                return result;
            }
            const auto npc = std::find_if(state_.world.npcs.begin(), state_.world.npcs.end(),
                [&command](const auto& entry) { return entry.persistentId == command.actorId; });
            if (npc == state_.world.npcs.end() || !npc->alive ||
                npc->settlementId != state_.currentTownId ||
                !townEngine_.npcWorking(state_, *npc)) {
                result.message = "That trainer is unavailable.";
                return result;
            }
            std::string styleReason;
            if (!combatStyleEngine_.canLearnTechnique(character(), *technique, styleReason)) {
                result.message = styleReason;
                return result;
            }
            if (technique->combatStyleId.empty()) {
                const auto* npcDefinition = townEngine_.townNpc(*town, command.actorId);
                const auto offer = npcDefinition
                    ? std::find_if(npcDefinition->techniqueOffers.begin(),
                          npcDefinition->techniqueOffers.end(),
                          [&technique](const registry::TechniqueOfferDefinition& entry) {
                              return entry.techniqueId == technique->id;
                          })
                    : std::vector<registry::TechniqueOfferDefinition>::const_iterator{};
                if (!npcDefinition || offer == npcDefinition->techniqueOffers.end()) {
                    result.message = npc->character.name + " does not offer that technique.";
                    return result;
                }
                if (!technique->requirements.attributes.empty()) {
                    for (const auto& [attributeId, required] : technique->requirements.attributes) {
                        if (effectiveAttribute(character(), attributeId) + 1.0e-9 < required) {
                            result.message = "Your attributes do not meet the technique's requirements.";
                            return result;
                        }
                    }
                }
                const int favor = state_.npcFavor[command.actorId];
                if (favor < offer->minimumFavor) {
                    result.message = npc->character.name +
                        " does not know you well enough to teach that technique (favor " +
                        std::to_string(favor) + "/" + std::to_string(offer->minimumFavor) + ").";
                    return result;
                }
                if (!core::pay(character(), {offer->price, offer->currency})) {
                    result.message = "You need " + std::to_string(offer->price) + " " +
                        std::string(core::currencyName(offer->currency)) + " for that lesson.";
                    return result;
                }
                state_.npcFavor[command.actorId] += balance_.town.favorPerLesson;
                character().learnedCombatSkills.push_back(technique->id);
                core::TechniqueMasteryState mastery;
                mastery.techniqueId = technique->id;
                mastery.rank = std::max(1, technique->rank);
                character().techniqueMastery.emplace(technique->id, std::move(mastery));
                result.success = true;
                result.message = "Learned " + technique->name + " from " + npc->character.name +
                    (offer->price > 0 || offer->minimumFavor > 0
                        ? " for " + core::formatCurrency({offer->price, offer->currency}) + "."
                        : ".");
                recordEvent(core::DomainEventType::Training, result.message);
                return result;
            }
            if (technique->combatStyleId.empty()) {
                result.message = "That technique has no combat style.";
                return result;
            }
            const int trainerLevel = trainerStyleLevel(command.actorId, technique->combatStyleId);
            if (trainerLevel < technique->requiredStyleLevel) {
                result.message = "This trainer cannot teach that technique yet.";
                return result;
            }
            const bool trainerKnowsTechnique = std::find(
                npc->character.learnedCombatSkills.begin(),
                npc->character.learnedCombatSkills.end(), technique->id) !=
                npc->character.learnedCombatSkills.end();
            if (!trainerKnowsTechnique) {
                result.message = npc->character.name + " does not know that technique.";
                return result;
            }
            const auto* style = data_.combatStyle(technique->combatStyleId);
            int cost = 0;
            core::Currency lessonCurrency = core::Currency::Gold;
            if (const auto* offer = trainerOffer(command.actorId, technique->combatStyleId)) {
                lessonCurrency = offer->lessonCurrency;
                cost = offer->baseLessonCost;
                const auto overrideCost = offer->techniqueLessonCosts.find(technique->id);
                if (overrideCost != offer->techniqueLessonCosts.end()) cost = overrideCost->second;
            } else if (style) {
                for (const auto& unlock : style->unlocks) {
                    if (unlock.techniqueId == technique->id) {
                        cost = unlock.learnCost;
                        break;
                    }
                }
            }
            if (!technique->requirements.attributes.empty()) {
                for (const auto& [attributeId, required] : technique->requirements.attributes) {
                    if (effectiveAttribute(character(), attributeId) + 1.0e-9 < required) {
                        result.message = "Your attributes do not meet the technique's requirements.";
                        return result;
                    }
                }
            }
            if (core::purse(character(), lessonCurrency) < cost) {
                result.message = "You need " + std::to_string(cost) + " " +
                    std::string(core::currencyName(lessonCurrency)) + " for that lesson.";
                return result;
            }
            core::pay(character(), {cost, lessonCurrency});
            state_.npcFavor[command.actorId] += balance_.town.favorPerLesson;
            character().learnedCombatSkills.push_back(technique->id);
            core::TechniqueMasteryState mastery;
            mastery.techniqueId = technique->id;
            mastery.rank = std::max(1, technique->rank);
            character().techniqueMastery.emplace(technique->id, std::move(mastery));
            result.success = true;
            result.message = "Learned " + technique->name + " from " + npc->character.name +
                (cost > 0 ? " for " + core::formatCurrency({cost, lessonCurrency}) + "." : ".");
            recordEvent(core::DomainEventType::Training, result.message);
            return result;
        }
        case core::CommandType::CreateTechnique:
        case core::CommandType::DeriveTechnique: {
            systems::TechniqueCreationSpec spec;
            spec.name = command.customName;
            spec.role = command.type == core::CommandType::CreateTechnique &&
                    !command.targetId.empty() ? command.targetId : "offense";
            spec.elementId = command.specElementId;
            spec.combatStyleId = command.specStyleId;
            spec.physicalDamage = command.specPhysical;
            spec.soulDamage = command.specSoul;
            spec.physicalDefense = command.specPhysicalDefense;
            spec.soulDefense = command.specSoulDefense;
            spec.speed = command.specSpeed;
            spec.qiCost = command.specQiCost;
            spec.staminaCost = command.specStaminaCost;
            std::string message;
            result.success = command.type == core::CommandType::CreateTechnique
                ? techniqueProgression_.createTechnique(character(), spec, message)
                : techniqueProgression_.deriveTechnique(character(), command.targetId, spec,
                    message);
            result.message = message;
            if (result.success) recordEvent(core::DomainEventType::Training, message);
            return result;
        }
        case core::CommandType::WriteTechniqueManual: {
            const auto custom = std::find_if(character().customTechniques.begin(),
                character().customTechniques.end(),
                [&command](const core::CustomTechniqueState& entry) {
                    return entry.id == command.targetId;
                });
            if (custom == character().customTechniques.end()) {
                result.message = "You have no such custom technique to write down.";
                return result;
            }
            const auto itemIt = items_.items().find("custom_technique_manual");
            if (itemIt == items_.items().end() ||
                !character().inventory.add(itemIt->second, 1)) {
                result.message = "The pack cannot hold another manual.";
                return result;
            }
            for (auto it = character().inventory.stacks.rbegin();
                 it != character().inventory.stacks.rend(); ++it) {
                if (it->itemId == "custom_technique_manual" &&
                    it->customTechniqueId.empty()) {
                    it->customTechniqueId = command.targetId;
                    it->customTechnique = *custom;
                    break;
                }
            }
            result.success = true;
            result.message = "Wrote a manual for " + custom->name + ".";
            recordEvent(core::DomainEventType::Item, result.message);
            return result;
        }
        case core::CommandType::LearnMethod: {
            const auto* definition = data_.method(command.targetId);
            if (!definition) {
                result.message = "Unknown cultivation method.";
                return result;
            }
            const auto itemIt = items_.items().find(command.actorId);
            if (itemIt != items_.items().end() && !itemIt->second.grantedMethodId.empty()) {
                if (itemIt->second.grantedMethodId != definition->id) {
                    result.message = "That manual teaches a different method.";
                    return result;
                }
                const auto stack = std::find_if(character().inventory.stacks.begin(),
                    character().inventory.stacks.end(),
                    [&command](const core::InventoryStack& entry) {
                        return entry.itemId == command.actorId && entry.quantity > 0;
                    });
                if (stack == character().inventory.stacks.end()) {
                    result.message = "The manual is not in the inventory.";
                    return result;
                }
                const std::string quality = itemIt->second.sourceQuality.empty()
                    ? "Common" : itemIt->second.sourceQuality;
                std::string message;
                result.success = cultivation_.learnMethod(character(), *definition, quality,
                    message);
                result.message = message;
                if (result.success) {
                    if (--stack->quantity <= 0)
                        character().inventory.stacks.erase(stack);
                    recordEvent(core::DomainEventType::Training, message);
                }
                return result;
            }
            const auto* town = townEngine_.town(state_.currentTownId);
            const auto* npcDefinition = town ? townEngine_.townNpc(*town, command.actorId)
                : nullptr;
            const auto npc = std::find_if(state_.world.npcs.begin(), state_.world.npcs.end(),
                [&command](const core::Npc& entry) {
                    return entry.persistentId == command.actorId;
                });
            if (!town || !npcDefinition || npc == state_.world.npcs.end() || !npc->alive ||
                npc->settlementId != state_.currentTownId ||
                !townEngine_.npcWorking(state_, *npc)) {
                result.message = "That teacher is unavailable.";
                return result;
            }
            const auto offer = std::find_if(npcDefinition->methodOffers.begin(),
                npcDefinition->methodOffers.end(),
                [&definition](const registry::MethodOfferDefinition& entry) {
                    return entry.methodId == definition->id;
                });
            if (offer == npcDefinition->methodOffers.end()) {
                result.message = npc->character.name + " does not offer that method.";
                return result;
            }
            const int favor = state_.npcFavor[command.actorId];
            if (favor < offer->minimumFavor) {
                result.message = npc->character.name +
                    " does not know you well enough to entrust that method (favor " +
                    std::to_string(favor) + "/" + std::to_string(offer->minimumFavor) + ").";
                return result;
            }
            if (!core::pay(character(), {offer->price, offer->currency})) {
                result.message = "You need " +
                    std::to_string(offer->price) + " " +
                    std::string(core::currencyName(offer->currency)) + " for that lesson.";
                return result;
            }
            std::string message;
            result.success = cultivation_.learnMethod(character(), *definition, offer->quality,
                message);
            if (!result.success) {
                core::credit(character(), {offer->price, offer->currency});
                result.message = message;
                return result;
            }
            state_.npcFavor[command.actorId] += balance_.town.favorPerLesson;
            result.message = message;
            recordEvent(core::DomainEventType::Training, message);
            return result;
        }
        case core::CommandType::AddItem: {
            const auto item = items_.items().find(command.targetId);
            const int quantity = std::max(1, static_cast<int>(command.amount));
            if (item == items_.items().end() || !character().inventory.add(item->second, quantity)) {
                result.message = "The item could not be added to the pack.";
                return result;
            }
            if (const auto* material = data_.crafting().material(item->first))
                craftingKnowledge_.encounterMaterial(state_.crafting.knowledge, *material,
                    effectiveAttribute(character(), "divine_sense"));
            result.success = true;
            result.message = "Added " + item->second.name + ".";
            recordEvent(core::DomainEventType::Item, result.message);
            return result;
        }
        case core::CommandType::RemoveItem: {
            const core::InventoryStack* target = character().inventory.stackFor(command.targetId);
            if (!target) {
                result.message = "The item could not be removed.";
                return result;
            }
            const auto item = items_.items().find(target->itemId);
            if (item == items_.items().end()) {
                result.message = "The item could not be removed.";
                return result;
            }
            const int quantity = std::max(1, static_cast<int>(command.amount));
            const bool removed = target->instanceId.empty()
                ? character().inventory.remove(target->itemId, quantity, item->second.weight)
                : character().inventory.removeInstance(target->instanceId, target->itemId,
                    item->second.weight);
            if (!removed) {
                result.message = "The item could not be removed.";
                return result;
            }
            result.success = true;
            result.message = "Removed " + std::to_string(quantity) + " x " +
                item->second.name + ".";
            recordEvent(core::DomainEventType::Item, result.message);
            return result;
        }
        case core::CommandType::UseBreakthroughItem: {
            const auto item = items_.items().find(command.targetId);
            if (item != items_.items().end() && !item->second.rootMutation.empty()) {
                auto& root = character().spiritualRoot;
                if (item->second.rootMutation == "add_leaning") {
                    if (item->second.elementId.empty() ||
                        std::find(root.elementalLeanings.begin(), root.elementalLeanings.end(),
                            item->second.elementId) != root.elementalLeanings.end()) {
                        result.message = "Your Spiritual Root already leans that way.";
                        return result;
                    }
                }
                if (!character().inventory.remove(command.targetId, 1, item->second.weight)) {
                    result.message = "The item is not in the character's inventory.";
                    return result;
                }
                const double backlashChance = std::min(0.5,
                    0.05 + 0.03 * character().rootMutationCount);
                if (std::bernoulli_distribution(backlashChance)(rng_)) {
                    core::Injury backlash;
                    backlash.id = "root_mutation_backlash";
                    backlash.type = "root_mutation_backlash";
                    backlash.anatomyNode = "central_dantian";
                    backlash.severity = core::InjurySeverity::Minor;
                    backlash.healingHoursRemaining = balance_.injury.minorHealingHours;
                    backlash.totalHealingHours = balance_.injury.minorHealingHours;
                    backlash.description = "The Spiritual Root rebelled against forced change.";
                    character().injuries.push_back(std::move(backlash));
                    result.message = "The elixir burns through your meridians; backlash injures you. ";
                }
                if (item->second.rootMutation == "value_up") {
                    root.currentValue = std::min(
                        balance_.character.spiritualRootValueMaximum,
                        root.currentValue + item->second.rootMutationValue);
                } else if (item->second.rootMutation == "grade_up") {
                    const int rank = data_.gradeRank(root.grade);
                    if (rank >= 0 && static_cast<std::size_t>(rank + 1) < data_.grades().size())
                        root.grade = data_.grades()[static_cast<std::size_t>(rank + 1)].id;
                } else if (item->second.rootMutation == "add_leaning") {
                    root.elementalLeanings.push_back(item->second.elementId);
                    root.neutral = false;
                }
                if (item->second.meridianQualityGain > 0.0) {
                    const double qualityGain = consumableEngine_.applyMeridianGain(
                        character(), item->second.meridianQualityGain, item->second.tier);
                    if (qualityGain > 0.0)
                        result.message += " Meridian quality +" +
                            std::to_string(qualityGain) + ".";
                }
                ++character().rootMutationCount;
                result.success = true;
                result.message += "Used " + item->second.name +
                    "; Spiritual Root is now grade " + root.grade + ", value " +
                    std::to_string(root.currentValue) + ".";
                recordEvent(core::DomainEventType::Item, result.message);
                return result;
            }
            if (item != items_.items().end() && item->second.meridianQualityGain > 0.0) {
                if (!character().inventory.remove(command.targetId, 1, item->second.weight)) {
                    result.message = "The item is not in the character's inventory.";
                    return result;
                }
                const double gained = consumableEngine_.applyMeridianGain(
                    character(), item->second.meridianQualityGain, item->second.tier);
                result.success = true;
                result.message = "Used " + item->second.name + "; Meridian quality +" +
                    std::to_string(gained) + ".";
                recordEvent(core::DomainEventType::Item, result.message);
                return result;
            }
            if (item == items_.items().end() || item->second.breakthroughDifficultyReduction <= 0.0) {
                result.message = "That item does not aid breakthroughs.";
                return result;
            }
            if (!character().inventory.remove(command.targetId, 1, item->second.weight)) {
                result.message = "The item is not in the character's inventory.";
                return result;
            }
            character().cultivation.pendingBreakthroughReduction =
                std::min(balance_.cultivation.maximumPendingBreakthroughReduction,
                    character().cultivation.pendingBreakthroughReduction +
                        item->second.breakthroughDifficultyReduction);
            result.success = true;
            result.message = "Used " + item->second.name + "; the next breakthrough is " +
                std::to_string(item->second.breakthroughDifficultyReduction) + " difficulty easier.";
            recordEvent(core::DomainEventType::Item, result.message);
            return result;
        }
        case core::CommandType::TrainTechnique: {
            const auto* technique = data_.technique(command.targetId);
            if (!technique || technique->role != "training") {
                result.message = "That technique cannot be used for deliberate training.";
                return result;
            }
            if (std::find(character().learnedCombatSkills.begin(), character().learnedCombatSkills.end(),
                command.targetId) == character().learnedCombatSkills.end()) {
                result.message = "The character has not learned " + technique->name + ".";
                return result;
            }
            const double hours = command.amount;
            if (!std::isfinite(hours) || hours <= 0.0 || hours != std::floor(hours)) {
                result.message = "Choose a positive whole-hour training duration.";
                return result;
            }
            const auto training = progression_.trainTechnique(character(), command.targetId, hours);
            result.success = training.success;
            result.message = training.message;
            if (training.success) {
                advanceHours(hours);
                recordEvent(core::DomainEventType::Training, training.message);
            }
            return result;
        }
        case core::CommandType::StudyAffinity: {
            const auto* element = data_.element(command.targetId);
            if (!element) {
                result.message = "That element is not registered.";
                return result;
            }
            const double hours = command.amount;
            if (!std::isfinite(hours) || hours <= 0.0 || hours != std::floor(hours)) {
                result.message = "Choose a positive whole-hour study duration.";
                return result;
            }
            const auto study = affinityProgression_.study(character(), command.targetId, hours);
            result.success = study.success;
            result.message = study.message;
            if (study.success) {
                advanceHours(hours);
                recordEvent(core::DomainEventType::AffinityStudy, study.message);
            }
            return result;
        }
        case core::CommandType::BeginActivity: {
            if (state_.activity.active) {
                result.message = "Stop the current activity before starting another.";
                return result;
            }
            if (!command.buildingId.empty() &&
                state_.ownedProperties.contains(command.buildingId) &&
                !state_.currentLocationId.empty()) {
                result.message = "Return to town before using your property.";
                return result;
            }
            const int hours = static_cast<int>(std::floor(command.amount));
            std::string gatherLuckNote;
            if (command.activityKind == core::ActivityKind::Gather) {
                if (command.locationId.empty() || command.locationId != state_.currentLocationId) {
                    result.message = "Travel to that spot first, then gather there.";
                    return result;
                }
                const std::string encounter =
                    resolveTravelEncounter(state_.currentTownId, 0.5);
                if (encounter.find("mauls") != std::string::npos ||
                    encounter.find("ambush") != std::string::npos) {
                    result.message = encounter + " Gathering is off.";
                    return result;
                }
                gatherLuckNote = maybeRevealSiteByLuck(command.locationId);
            }
            if (command.activityKind == core::ActivityKind::Activity) {
                if (!isActivityOfferedAt(command.targetId, command.buildingId, command.actorId,
                        command.locationId)) {
                    result.message = "That activity is not offered here. Find the relevant building or NPC.";
                    return result;
                }
                const auto activity = std::find_if(data_.activities().begin(),
                    data_.activities().end(), [&command](const auto& entry) {
                        return entry.id == command.targetId;
                    });
                if (activity != data_.activities().end() && activity->isJob()) {
                    if (activity->jobType == "contract") {
                        result.message = "Apply for this position at the workplace instead.";
                        return result;
                    }
                    if (dailyJobWorkedToday(activity->id, command.buildingId)) {
                        result.message = "You have already worked this job today.";
                        return result;
                    }
                }
                if (command.buildingId.empty() && data_.location(command.locationId) != nullptr &&
                    state_.currentLocationId != command.locationId) {
                    result.message = "Travel to that place first, then take work there.";
                    return result;
                }
                const auto* town = townEngine_.town(state_.currentTownId);
                if (town && activity != data_.activities().end()) {
                    const auto* building = townEngine_.townBuilding(*town, command.buildingId);
                    if (building && building->serviceType == "town_hall" &&
                        activity->personalOnly) {
                        result.message = "That is a personal job; speak to the employer directly.";
                        return result;
                    }
                    const auto tier = std::find_if(data_.townTiers().begin(),
                        data_.townTiers().end(), [town](const auto& entry) {
                            return entry.id == town->tierId;
                        });
                    if (tier != data_.townTiers().end() &&
                        activity->minimumTownTier > static_cast<int>(std::distance(
                            data_.townTiers().begin(), tier))) {
                        result.message = "That work is not available at this town's tier.";
                        return result;
                    }
                }
                if (town && !command.buildingId.empty() &&
                    !state_.ownedProperties.contains(command.buildingId)) {
                    std::string availability;
                    if (!townEngine_.serviceAvailable(state_, *town, command.buildingId,
                        availability)) {
                        result.message = availability.empty()
                            ? "That service is currently unavailable." : availability;
                        return result;
                    }
                }
                if (!command.actorId.empty()) {
                    const auto npc = std::find_if(state_.world.npcs.begin(), state_.world.npcs.end(),
                        [&command](const auto& entry) {
                            return entry.persistentId == command.actorId;
                        });
                    if (npc == state_.world.npcs.end() || !townEngine_.npcWorking(state_, *npc)) {
                        result.message = "That NPC is currently unavailable.";
                        return result;
                    }
                }
            }
            int trainingCap = 0;
            core::Currency trainingCurrency = core::Currency::Gold;
            int trainingCostPerHour = 0;
            if (command.activityKind == core::ActivityKind::CombatStyleTraining) {
                const auto trainer = std::find_if(state_.world.npcs.begin(), state_.world.npcs.end(),
                    [&command](const auto& entry) {
                        return entry.persistentId == command.actorId;
                    });
                if (trainer == state_.world.npcs.end() || !trainer->alive ||
                    trainer->settlementId != state_.currentTownId ||
                    !townEngine_.npcWorking(state_, *trainer)) {
                    result.message = "That trainer is unavailable.";
                    return result;
                }
                const int cap = trainerStyleLevel(command.actorId, command.targetId);
                if (cap <= 0) {
                    result.message = "That trainer does not teach this combat style.";
                    return result;
                }
                if (combatStyleEngine_.levelFor(character(), command.targetId) >= cap) {
                    result.message = "This instructor has already taught you all they can in that style.";
                    return result;
                }
                if (const auto* offer = trainerOffer(command.actorId, command.targetId)) {
                    trainingCurrency = offer->trainingCurrency;
                    trainingCostPerHour = offer->trainingCostPerHour;
                    double discount = 0.0;
                    for (const auto& membership : character().society.memberships) {
                        const auto* organization =
                            systems::OrganizationSystem::findOrganization(data_,
                                membership.organizationId);
                        if (organization == nullptr) continue;
                        const auto* rank = systems::OrganizationSystem::findRank(
                            *organization, membership.rankId);
                        if (rank != nullptr)
                            discount = std::max(discount, rank->trainingDiscount);
                    }
                    if (discount > 0.0 && trainingCostPerHour > 0)
                        trainingCostPerHour = std::max(1, static_cast<int>(std::ceil(
                            trainingCostPerHour * (1.0 - std::clamp(discount, 0.0, 0.75)))));
                    if (offer->trainingCostPerHour > 0 &&
                        core::purse(character(), offer->trainingCurrency) <
                            trainingCostPerHour) {
                        result.message = "Not enough " +
                            std::string(core::currencyName(offer->trainingCurrency)) +
                            " for training.";
                        return result;
                    }
                }
                trainingCap = cap;
            }
            TrainingFacilityInfo trainingInfo;
            if (command.activityKind == core::ActivityKind::Activity) {
                trainingInfo = trainingFacilityInfo(command.targetId, command.buildingId,
                    command.locationId);
                if (trainingInfo.training && trainingInfo.costPerHour > 0 &&
                    core::purse(character(), trainingInfo.currency) <
                        trainingInfo.costPerHour) {
                    result.message = "You cannot afford the " +
                        std::string(core::currencyName(trainingInfo.currency)) +
                        " training fee at " + trainingInfo.name + ".";
                    return result;
                }
            } else if (command.activityKind == core::ActivityKind::TechniqueTraining) {
                trainingInfo.training = true;
                trainingInfo.name = "Open ground";
                trainingInfo.xpMultiplier = 0.75;
                if (!command.buildingId.empty()) {
                    if (const auto ownedIt = state_.ownedProperties.find(command.buildingId);
                        ownedIt != state_.ownedProperties.end()) {
                        const int grade = ownedIt->second.readyFacilityGrade(
                            "training_room", state_.world.day);
                        if (grade > 0) {
                            const auto* facility = data_.facility("training_room");
                            trainingInfo.facility = true;
                            const auto* property = data_.property(command.buildingId);
                            trainingInfo.name = (property ? property->name : std::string{"Home"}) +
                                " - Training Room";
                            trainingInfo.xpMultiplier = 1.0 + (facility
                                ? facility->trainingBonusPerGrade : 0.2) * grade;
                            trainingInfo.costPerHour = facility
                                ? facility->trainingCostPerHour : 0;
                            trainingInfo.currency = facility
                                ? facility->currency : core::Currency::Gold;
                        }
                    } else if (const auto* town = townEngine_.town(state_.currentTownId)) {
                        if (const auto* building = townEngine_.townBuilding(*town,
                                command.buildingId);
                            building != nullptr && building->serviceType == "training_arena") {
                            int tierIndex = 0;
                            for (const auto& tier : data_.townTiers()) {
                                if (tier.id == town->tierId) break;
                                ++tierIndex;
                            }
                            trainingInfo.facility = true;
                            trainingInfo.name = building->name;
                            trainingInfo.costPerHour = 2 + tierIndex;
                            trainingInfo.xpMultiplier = 1.10 + 0.05 * tierIndex;
                        }
                    }
                }
                if (!command.actorId.empty()) {
                    const auto teacherIt = std::find_if(state_.world.npcs.begin(),
                        state_.world.npcs.end(), [&command](const auto& entry) {
                            return entry.persistentId == command.actorId;
                        });
                    if (teacherIt != state_.world.npcs.end() && teacherIt->alive &&
                        teacherIt->settlementId == state_.currentTownId &&
                        townEngine_.npcWorking(state_, *teacherIt) &&
                        (command.buildingId.empty() ||
                         teacherIt->workplaceId == command.buildingId)) {
                        trainingInfo.xpMultiplier *= 1.25;
                        trainingInfo.name += " with " + teacherIt->character.name;
                    }
                }
                if (trainingInfo.costPerHour > 0 &&
                    core::purse(character(), trainingInfo.currency) <
                        trainingInfo.costPerHour) {
                    result.message = "You cannot afford the training fee at " +
                        trainingInfo.name + ".";
                    return result;
                }
            }
            std::string activityError;
            if (!activityEngine_.start(state_.activity, character(), command.activityKind,
                command.targetId, hours, activityError)) {
                result.message = activityError;
                return result;
            }
            state_.activity.locationId = command.locationId.empty()
                ? state_.currentTownId : command.locationId;
            state_.activity.buildingId = command.buildingId;
            state_.activity.actorId = command.actorId;
            state_.activity.trainingCap = trainingCap;
            state_.activity.trainingCurrency = trainingCurrency;
            state_.activity.trainingCostPerHour = trainingCostPerHour;
            if (trainingInfo.training) {
                state_.activity.trainingCostPerHour = trainingInfo.costPerHour;
                state_.activity.trainingCurrency = trainingInfo.currency;
                state_.activity.trainingXpMultiplier = trainingInfo.xpMultiplier;
            }
            if (command.activityKind == core::ActivityKind::Sleep) {
                state_.activity.sleepRecoveryMultiplier =
                    balance_.needs.outdoorSleepRecoveryMultiplier;
                if (state_.ownedProperties.contains(command.buildingId))
                    state_.activity.sleepRecoveryMultiplier =
                        propertyBedQuality(command.buildingId);
            }
            if (command.activityKind == core::ActivityKind::Activity)
                state_.activity.payMultiplier = townPulseEngine_.jobPayMultiplier(
                    state_, state_.activity.locationId, command.targetId);
            if (command.activityKind == core::ActivityKind::Activity) {
                const auto* started = activityDefinition(command.targetId);
                if (started != nullptr && started->isJob() &&
                    started->jobType == "daily") {
                    const std::string place = command.buildingId.empty()
                        ? (state_.currentLocationId.empty() ? state_.currentTownId
                                                            : state_.currentLocationId)
                        : command.buildingId;
                    state_.dailyJobLastWorked[state_.currentTownId + ":" + place + ":" +
                        command.targetId] = state_.world.day;
                }
            }
            if (command.activityKind == core::ActivityKind::Gather) {
                const std::string key = command.targetId + "@" +
                    std::to_string(state_.world.day);
                const auto harvested = state_.nodeHarvests.find(key);
                const int hoursToday = harvested == state_.nodeHarvests.end()
                    ? 0 : harvested->second;
                state_.activity.gatherDepletionFactor = 1.0 / (1.0 + 0.5 * hoursToday);
                const auto hive = state_.hiveLevels.find(command.locationId);
                state_.activity.hiveLevel = hive == state_.hiveLevels.end() ? 1 : hive->second;
                state_.activity.gatherYieldMultiplier = 1.0;
                {
                    const std::string weather = weatherKindFor(state_.currentTownId);
                    const std::size_t sep = command.targetId.find('|');
                    const std::string itemId = sep == std::string::npos
                        ? command.targetId : command.targetId.substr(sep + 1);
                    const auto defIt = items_.items().find(itemId);
                    if ((weather == "rain" || weather == "storm") && itemId == "fresh_fish")
                        state_.activity.gatherYieldMultiplier = weather == "storm" ? 1.75 : 1.5;
                    else if (weather == "snow" && defIt != items_.items().end() &&
                             defIt->second.category == "ingredient")
                        state_.activity.gatherYieldMultiplier = 0.5;
                }
            }
            result.success = true;
            result.message = "Began " + std::string(core::activityKindId(command.activityKind)) +
                " for " + std::to_string(hours) + " hours." + gatherLuckNote;
            if (trainingInfo.training) {
                result.message += " Training at " + trainingInfo.name + " (x" +
                    std::to_string(trainingInfo.xpMultiplier).substr(0, 4) + " XP";
                if (trainingInfo.costPerHour > 0)
                    result.message += ", " + std::to_string(trainingInfo.costPerHour) + " " +
                        core::currencyName(trainingInfo.currency) + "/h";
                result.message += ").";
            }
            recordEvent(core::DomainEventType::Training, result.message);
            return result;
        }
        case core::CommandType::AdvanceActivity: {
            if (!state_.activity.active) {
                result.message = "No activity is in progress.";
                return result;
            }
            const int remaining = activityEngine_.remainingHours(character(), state_.activity);
            double requested = command.amount > 0.0 ? command.amount
                : static_cast<double>(remaining);
            double toSimulate = remaining > 0 ? std::min(requested, static_cast<double>(remaining))
                : requested;
            int advanced = 0;
            const std::string activityActorId = state_.activity.actorId;
            const std::string activityTargetId = state_.activity.targetId;
            const core::ActivityKind activityKind = state_.activity.kind;
            std::string lastMessage = state_.activity.lastMessage;
            bool interrupted = false;
            std::string interruptionReason;
            const double interruptionChance = std::clamp(
                balance_.activity.interruptionChancePerHour *
                    utilityEngine_.interruptionFactor(character()),
                0.0, 1.0);
            const auto* trainingActivity = activityDefinition(activityTargetId);
            const bool trainingFeeApplies = state_.activity.trainingCostPerHour > 0 &&
                (activityKind == core::ActivityKind::CombatStyleTraining ||
                 (activityKind == core::ActivityKind::Activity &&
                  trainingActivity != nullptr &&
                  trainingActivity->category == "training"));
            constexpr double kTick = 1.0 / 6.0;
            hazardActivityInterrupted_ = false;
            hazardInterruptedCompleted_ = 0;
            hazardInterruptedTotal_ = 0;
            const auto handleHazardInterrupt = [&]() {
                if (!hazardActivityInterrupted_) return false;
                hazardActivityInterrupted_ = false;
                interrupted = true;
                interruptionReason = activityInterruptReason_.empty()
                    ? std::string{"Hazardous terrain forces you to stop."}
                    : activityInterruptReason_;
                activityInterruptRequested_ = false;
                activityInterruptReason_.clear();
                return true;
            };
            double simulated = 0.0;
            while (state_.activity.active && simulated < toSimulate - 1.0e-9) {
                if (activityInterruptRequested_) {
                    interrupted = true;
                    interruptionReason = activityInterruptReason_;
                    activityInterruptRequested_ = false;
                    activityInterruptReason_.clear();
                    break;
                }
                const double quantum = std::min(kTick, toSimulate - simulated);
                const bool hourCrosses =
                    state_.activity.fractionalHours + quantum >= 1.0 - 1.0e-9;
                if (!hourCrosses) {
                    state_.activity.fractionalHours += quantum;
                    advanceHours(quantum, false);
                    simulated += quantum;
                    if (handleHazardInterrupt()) break;
                    continue;
                }
                if (interruptionChance > 0.0 &&
                    std::bernoulli_distribution(interruptionChance)(rng_)) {
                    interrupted = true;
                    interruptionReason = "A world event interrupts the activity.";
                    // The interrupted quantum still elapses on the clock.
                    advanceHours(quantum, false);
                    simulated += quantum;
                    break;
                }
                // Sleep deprivation can turn this hour into an involuntary nap.
                // The nap replaces the current activity and is advanced here so
                // the clock, needs, and activity progress stay in step.
                if (state_.activity.kind != core::ActivityKind::Sleep &&
                    maybeBeginSleepDeprivationNap(1.0)) {
                    advanceHours(quantum, false);
                    const auto napStep = activityEngine_.advanceHour(character(),
                        state_.activity, currentAmbientDensity(), currentElementalFactor());
                    for (const auto& yield : napStep.gathered)
                        addGatheredLoot(yield.itemId, yield.quantity, "Gathered resources");
                    lastMessage = "Sleep deprivation forced a one-hour nap.";
                    ++advanced;
                    state_.activity.lastMessage = lastMessage;
                    break;
                }
                const core::CurrencyAmount trainingFee{state_.activity.trainingCostPerHour,
                    state_.activity.trainingCurrency};
                if (trainingFeeApplies && trainingFee.amount > 0) {
                    if (!core::pay(character(), trainingFee)) {
                        state_.activity.active = false;
                        result.message = "Training stopped: not enough " +
                            std::string(core::currencyName(trainingFee.currency)) +
                            " for the training fee.";
                        return result;
                    }
                }
                const auto step = activityEngine_.advanceHour(character(), state_.activity, currentAmbientDensity(),
                        currentElementalFactor());
                if (activityKind == core::ActivityKind::Meditation)
                    awardEnvironmentAttunement(1.0);
                if (!step.success) {
                    if (trainingFeeApplies && trainingFee.amount > 0)
                        core::credit(character(), trainingFee);
                    result.message = "Activity stopped: " + step.message;
                    state_.activity.active = false;
                    return result;
                }
                for (const auto& yield : step.gathered)
                    addGatheredLoot(yield.itemId, yield.quantity, "Gathered resources");
                lastMessage = step.message;
                ++advanced;
                if (activityKind == core::ActivityKind::Gather)
                    state_.nodeHarvests[state_.activity.targetId + "@" +
                        std::to_string(state_.world.day)] += 1;
                state_.activity.fractionalHours =
                    std::max(0.0, state_.activity.fractionalHours + quantum - 1.0);
                advanceHours(quantum, false);
                simulated += quantum;
                if (handleHazardInterrupt()) break;
                if (!state_.activity.active) break;
            }
            if (!interrupted && state_.activity.kind == core::ActivityKind::MaterialStudy &&
                !state_.activity.active && state_.activity.completedHours >=
                    state_.activity.totalHours)
                finishKnowledgeStudy(state_.activity.targetId);
            if (!state_.activity.active && state_.activity.contractShift &&
                !state_.activity.contractPaid)
                finishContractShift(state_.activity.completedHours >=
                    state_.activity.totalHours);
            if (!interrupted && !state_.activity.active && advanced > 0 &&
                activityKind == core::ActivityKind::Activity && !activityActorId.empty())
                state_.npcFavor[activityActorId] += balance_.town.favorPerPersonalJob;
            if (!interrupted && !state_.activity.active && advanced > 0 &&
                activityKind == core::ActivityKind::Activity) {
                questEngine_.recordActivity(state_, activityTargetId);
                if (activityTargetId == "guarding" || activityTargetId == "caravan_guard" ||
                    activityTargetId == "city_watch" || activityTargetId == "sect_patrol" ||
                    activityTargetId == "beast_culling")
                    state_.townPulse[state_.currentTownId].completedGuardShifts += 1;
            }
            if (!interrupted && !state_.activity.active && advanced > 0)
                utilityEngine_.award(character(), "scheduling", 1.0);
            result.success = true;
            if (interrupted) {
                state_.activity.active = false;
                const int completedReport = hazardInterruptedTotal_ > 0
                    ? hazardInterruptedCompleted_ : state_.activity.completedHours;
                const int totalReport = hazardInterruptedTotal_ > 0
                    ? hazardInterruptedTotal_ : state_.activity.totalHours;
                result.message = "Interrupted after " + std::to_string(completedReport) +
                    " of " + std::to_string(totalReport) + " hours: " +
                    interruptionReason + " Earned gains are kept. Last: " + lastMessage;
            } else if (!state_.activity.active) {
                result.message = "Completed " + std::to_string(state_.activity.completedHours) +
                    " of " + std::to_string(state_.activity.totalHours) + " hours. Last: " + lastMessage;
            } else if (advanced == 0) {
                result.message = "Advanced " +
                    std::to_string(static_cast<int>(std::lround(simulated * 60.0))) + "m; " +
                    std::to_string(state_.activity.completedHours) + "/" +
                    std::to_string(state_.activity.totalHours) + " h complete (" +
                    std::to_string(static_cast<int>(std::lround(
                        state_.activity.fractionalHours * 60.0))) +
                    "m toward the next hour). Last: " + lastMessage;
            } else {
                result.message = "Advanced " + std::to_string(advanced) + " h; " +
                    std::to_string(state_.activity.completedHours) + "/" +
                    std::to_string(state_.activity.totalHours) + " complete. Last: " + lastMessage;
            }
            state_.activity.lastMessage = result.message;
            recordEvent(core::DomainEventType::Training, result.message);
            return result;
        }
        case core::CommandType::StopActivity: {
            if (!state_.activity.active) {
                result.message = "No activity is in progress.";
                return result;
            }
            const int completed = state_.activity.completedHours;
            const int total = state_.activity.totalHours;
            const auto kind = state_.activity.kind;
            if (state_.activity.contractShift)
                finishContractShift(false);
            state_.activity = core::ActivityState{};
            result.success = true;
            result.message = "Stopped " + std::string(core::activityKindId(kind)) + " after " +
                std::to_string(completed) + " of " + std::to_string(total) +
                " hours; earned gains are kept.";
            recordEvent(core::DomainEventType::Training, result.message);
            return result;
        }
        case core::CommandType::AcceptJob: {
            const auto* activity = activityDefinition(command.targetId);
            if (activity == nullptr || !activity->isJob() ||
                activity->jobType != "contract") {
                result.message = "That is not a contract position.";
                return result;
            }
            if (state_.activity.active) {
                result.message = "Finish your current work before taking a position.";
                return result;
            }
            if (state_.playerJob.active) {
                result.message = "You already hold a position. Quit it before taking another.";
                return result;
            }
            const auto* town = townEngine_.town(state_.currentTownId);
            if (town == nullptr) {
                result.message = "You are not in a town.";
                return result;
            }
            const bool inside = !command.buildingId.empty()
                ? townSpace().currentBuildingId == command.buildingId
                : state_.currentLocationId == command.locationId;
            if (!inside) {
                result.message = "Enter the workplace first, then apply for the position.";
                return result;
            }
            if (!isActivityOfferedAt(command.targetId, command.buildingId,
                    command.actorId, command.locationId)) {
                result.message = "That position is not offered here.";
                return result;
            }
            const int staff = jobStaffCount(command.targetId, command.buildingId);
            const bool reserved = jobReservesPlayerSlot(command.targetId,
                command.buildingId);
            if (!reserved && activity->jobSlots > 0 && staff >= activity->jobSlots) {
                result.message = "That position is currently filled. Check back after a worker leaves.";
                return result;
            }
            state_.playerJob = {};
            state_.playerJob.active = true;
            state_.playerJob.jobId = activity->id;
            state_.playerJob.townId = town->id;
            state_.playerJob.buildingId = command.buildingId;
            state_.playerJob.employerNpcId = command.actorId;
            state_.playerJob.jobType = "contract";
            state_.playerJob.shiftStartHour = activity->shiftStartHour;
            state_.playerJob.shiftEndHour = activity->shiftEndHour;
            state_.playerJob.salaryPerShift = contractSalaryFor(*activity);
            state_.playerJob.hiredDay = state_.world.day;
            state_.playerJob.lastShiftDay = -1;
            state_.playerJob.standing = 50;
            result.success = true;
            result.message = "Hired as " + activity->name + " at " +
                (command.buildingId.empty() ? command.locationId : command.buildingId) +
                ". Shift: " + std::to_string(activity->shiftStartHour) + ":00-" +
                std::to_string(activity->shiftEndHour) + ":00, " +
                std::to_string(state_.playerJob.salaryPerShift) + " gold per shift.";
            recordEvent(core::DomainEventType::World, result.message);
            return result;
        }
        case core::CommandType::BeginShift: {
            if (!state_.playerJob.active || state_.playerJob.jobId != command.targetId) {
                result.message = "You do not hold that position.";
                return result;
            }
            if (state_.activity.active) {
                result.message = "Finish the current activity first.";
                return result;
            }
            if (state_.playerJob.lastShiftDay == state_.world.day) {
                result.message = "You have already worked a shift today.";
                return result;
            }
            const auto* activity = activityDefinition(state_.playerJob.jobId);
            if (activity == nullptr) {
                result.message = "That position no longer exists.";
                return result;
            }
            const bool inside = !state_.playerJob.buildingId.empty()
                ? townSpace().currentBuildingId == state_.playerJob.buildingId
                : state_.currentLocationId == state_.playerJob.buildingId;
            if (!inside) {
                result.message = "Be at the workplace to start your shift.";
                return result;
            }
            const int hour = townEngine_.currentHour(state_);
            if (hour < state_.playerJob.shiftStartHour ||
                hour >= state_.playerJob.shiftEndHour) {
                result.message = "Your shift runs " +
                    std::to_string(state_.playerJob.shiftStartHour) + ":00-" +
                    std::to_string(state_.playerJob.shiftEndHour) +
                    ":00. Come back during those hours.";
                return result;
            }
            if (hour > state_.playerJob.shiftStartHour + 2) {
                result.message = "You are too late for today's shift. Try again tomorrow.";
                return result;
            }
            const int shiftHours = std::max(1, state_.playerJob.shiftEndHour -
                state_.playerJob.shiftStartHour);
            std::string error;
            if (!activityEngine_.start(state_.activity, character(),
                    core::ActivityKind::Activity, state_.playerJob.jobId, shiftHours,
                    error, true)) {
                result.message = error;
                return result;
            }
            state_.activity.locationId = state_.playerJob.townId;
            state_.activity.buildingId = state_.playerJob.buildingId;
            state_.activity.actorId = state_.playerJob.employerNpcId;
            state_.activity.contractShift = true;
            state_.activity.contractJobId = state_.playerJob.jobId;
            state_.activity.contractSalary = state_.playerJob.salaryPerShift;
            state_.activity.payMultiplier = 0.0;
            result.success = true;
            result.message = "Shift started: " + activity->name + " (" +
                std::to_string(shiftHours) + " h, " +
                std::to_string(state_.playerJob.salaryPerShift) + " gold).";
            recordEvent(core::DomainEventType::World, result.message);
            return result;
        }
        case core::CommandType::QuitJob: {
            if (!state_.playerJob.active) {
                result.message = "You do not hold a position.";
                return result;
            }
            if (state_.activity.contractShift) {
                finishContractShift(false);
                state_.activity = core::ActivityState{};
            }
            const std::string name = state_.playerJob.jobId;
            state_.playerJob = {};
            result.success = true;
            result.message = "You quit " + name + ".";
            recordEvent(core::DomainEventType::World, result.message);
            return result;
        }
        case core::CommandType::TreatInjury: {
            const auto item = items_.items().find("healing_pill");
            if (item == items_.items().end()) {
                result.message = "No healing medicine is available.";
                return result;
            }
            if (!character().inventory.remove("healing_pill", 1, item->second.weight)) {
                result.message = "A Minor Healing Pill is required to treat that injury.";
                return result;
            }
            if (!injuryEngine_.treat(character(), command.targetId)) {
                character().inventory.add(item->second, 1);
                result.message = "That injury could not be treated.";
                return result;
            }
            result.success = true;
            result.message = "Treated the injury; remaining recovery time was reduced.";
            recordEvent(core::DomainEventType::Item, result.message);
            return result;
        }
        case core::CommandType::TreatAilment: {
            auto ailmentIt = std::find_if(character().ailments.begin(),
                character().ailments.end(), [&command](const core::Ailment& ailment) {
                    return ailment.id == command.targetId;
                });
            if (ailmentIt == character().ailments.end()) {
                result.message = "That ailment could not be found.";
                return result;
            }
            if (ailmentIt->kind == "curse") {
                result.message =
                    "Ordinary medicine cannot cleanse a curse; only Heavenly Medicine can.";
                return result;
            }
            // Clinic care: a clinic building here with its healer on duty.
            const registry::TownDefinition* town = townEngine_.town(state_.currentTownId);
            const registry::TownBuildingDefinition* clinic = nullptr;
            if (town)
                for (const auto& building : town->buildings)
                    if (building.serviceType == "clinic") clinic = &building;
            std::string clinicReason;
            if (!town || !clinic ||
                !townEngine_.serviceAvailable(state_, *town, clinic->id, clinicReason)) {
                result.message = clinicReason.empty()
                    ? "No healer is on duty at a clinic here right now."
                    : clinicReason;
                return result;
            }
            const int fee = static_cast<int>(
                std::ceil(balance_.injury.clinicTreatmentFee));
            if (!core::pay(character(), {fee, core::Currency::Gold})) {
                result.message = "Clinic treatment costs " + std::to_string(fee) + " gold.";
                return result;
            }
            result.success = true;
            if (ailmentIt->kind == "soul") {
                ailmentIt->hoursRemaining *= (1.0 -
                    std::clamp(balance_.injury.clinicSoulRecoveryFraction, 0.0, 1.0));
                if (ailmentIt->hoursRemaining <= 0.0) {
                    character().ailments.erase(ailmentIt);
                    result.message = "The healer knits your soul wound closed.";
                } else {
                    result.message = "The healer eases the soul injury; it still needs time.";
                }
            } else {
                const std::string kind = ailmentIt->kind;
                character().ailments.erase(ailmentIt);
                result.message = kind == "toxin"
                    ? "The healer purges the toxin from your blood."
                    : "The healer's care breaks the sickness.";
            }
            recordEvent(core::DomainEventType::Item, result.message);
            return result;
        }
        case core::CommandType::ClinicTreat: {
            if (state_.activity.active) {
                result.message = "Finish the current activity before seeking clinic care.";
                return result;
            }
            const auto clinics = currentTownClinics();
            const auto clinicIt = std::find_if(clinics.begin(), clinics.end(),
                [&command](const ClinicInfo& entry) {
                    return entry.buildingId == command.buildingId;
                });
            if (clinicIt == clinics.end()) {
                result.message = "No clinic exists here.";
                return result;
            }
            if (!clinicIt->open) {
                result.message = clinicIt->reason.empty()
                    ? "The clinic has no doctor on duty." : clinicIt->reason;
                return result;
            }
            if (!isInsideClinic(clinicIt->buildingId)) {
                result.message = "You must be inside " + clinicIt->name + " to receive treatment.";
                return result;
            }
            auto injuryIt = std::find_if(character().injuries.begin(), character().injuries.end(),
                [&command](const core::Injury& entry) { return entry.id == command.targetId; });
            auto ailmentIt = std::find_if(character().ailments.begin(), character().ailments.end(),
                [&command](const core::Ailment& entry) { return entry.id == command.targetId; });
            if (injuryIt == character().injuries.end() && ailmentIt == character().ailments.end()) {
                result.message = "That condition could not be found.";
                return result;
            }
            if (ailmentIt != character().ailments.end() && ailmentIt->kind == "curse") {
                result.message =
                    "Ordinary medicine cannot cleanse a curse; only Heavenly Medicine can.";
                return result;
            }
            double recoveryHours = 0.0;
            std::string conditionKind;
            if (injuryIt != character().injuries.end()) {
                std::string reason;
                if (!injuryTreatableAtClinic(*injuryIt, *clinicIt, reason)) {
                    result.message = reason;
                    return result;
                }
                conditionKind = "injury";
                recoveryHours = injuryIt->healingHoursRemaining *
                    std::max(0.0, 1.0 - balance_.injury.treatmentHealingFraction);
            } else {
                conditionKind = ailmentIt->kind;
                recoveryHours = ailmentIt->kind == "soul" ? ailmentIt->hoursRemaining : 0.0;
            }
            const int fee = clinicIt->fee;
            if (!core::pay(character(), {fee, core::Currency::Gold})) {
                result.message = clinicIt->doctorName + " charges " + std::to_string(fee) + " gold.";
                return result;
            }
            if (conditionKind == "injury") {
                if (!injuryEngine_.treat(character(), command.targetId)) {
                    result.message = "The injury could not be treated.";
                    return result;
                }
                if (recoveryHours > 0.0) {
                    character().needs.hunger = 30.0;
                    character().needs.sleepNeed = 30.0;
                    clinicTimeSkip_ = true;
                    advanceHours(recoveryHours);
                    clinicTimeSkip_ = false;
                    character().needs.hunger = 30.0;
                    character().needs.sleepNeed = 30.0;
                }
                result.success = true;
                result.message = clinicIt->doctorName + " treats the injury; you recover after " +
                    std::to_string(static_cast<int>(std::ceil(recoveryHours))) + " h (" +
                    std::to_string(fee) + " gold).";
                recordEvent(core::DomainEventType::World, result.message);
                return result;
            }
            if (conditionKind == "soul") {
                const double remaining = std::max(0.0, recoveryHours *
                    std::max(0.0, 1.0 - std::clamp(balance_.injury.clinicSoulRecoveryFraction,
                        0.0, 1.0)));
                if (remaining > 0.0) {
                    ailmentIt->hoursRemaining = remaining;
                    character().needs.hunger = 30.0;
                    character().needs.sleepNeed = 30.0;
                    clinicTimeSkip_ = true;
                    advanceHours(remaining);
                    clinicTimeSkip_ = false;
                    character().needs.hunger = 30.0;
                    character().needs.sleepNeed = 30.0;
                } else {
                    character().ailments.erase(ailmentIt);
                }
                result.success = true;
                result.message = clinicIt->doctorName + " mends the soul injury after " +
                    std::to_string(static_cast<int>(std::ceil(remaining))) + " h (" +
                    std::to_string(fee) + " gold).";
                recordEvent(core::DomainEventType::World, result.message);
                return result;
            }
            character().ailments.erase(ailmentIt);
            result.success = true;
            result.message = conditionKind == "toxin"
                ? clinicIt->doctorName + " purges the toxin (" + std::to_string(fee) + " gold)."
                : clinicIt->doctorName + " breaks the sickness (" + std::to_string(fee) + " gold).";
            recordEvent(core::DomainEventType::World, result.message);
            return result;
        }
        case core::CommandType::MarryNpc: {
            auto npcIt = std::find_if(state_.world.npcs.begin(), state_.world.npcs.end(),
                [&command](const core::Npc& entry) {
                    return entry.persistentId == command.targetId;
                });
            if (npcIt == state_.world.npcs.end() || !npcIt->alive) {
                result.message = "That person cannot be found.";
                return result;
            }
            if (npcIt->settlementId != state_.currentTownId) {
                result.message = npcIt->character.name + " lives in another town.";
                return result;
            }
            if (character().age < balance_.character.marriageAge ||
                npcIt->character.age < balance_.character.marriageAge) {
                result.message = "Both partners must reach marriageable age.";
                return result;
            }
            if (!character().spouseId.empty() || !npcIt->spouseId.empty()) {
                result.message = "One of you is already married.";
                return result;
            }
            if (favorTier(npcIt->persistentId) < 2 || npcIt->courtship < 3) {
                result.message = "You and " + npcIt->character.name +
                    " are not close enough to marry. Court them first (favor " +
                    favorTierName(favorTier(npcIt->persistentId)) + ", courtship " +
                    std::to_string(npcIt->courtship) + "/3).";
                return result;
            }
            character().spouseId = npcIt->persistentId;
            npcIt->spouseId = "player";
            if (character().familyId.empty())
                character().familyId = npcIt->character.familyId.empty()
                    ? "family_" + npcIt->persistentId : npcIt->character.familyId;
            if (npcIt->character.familyId.empty())
                npcIt->character.familyId = character().familyId;
            result.success = true;
            result.message = "You and " + npcIt->character.name + " are married, joining the " +
                character().familyId + " household.";
            recordEvent(core::DomainEventType::World, result.message);
            return result;
        }
        case core::CommandType::WriteWill: {
            const int percent = std::clamp(static_cast<int>(command.amount), 0, 100);
            auto npcIt = std::find_if(state_.world.npcs.begin(), state_.world.npcs.end(),
                [&command](const core::Npc& entry) {
                    return entry.persistentId == command.targetId;
                });
            const bool isChild = std::find(character().childIds.begin(),
                character().childIds.end(), command.targetId) != character().childIds.end();
            const bool isSpouse = character().spouseId == command.targetId;
            const bool isFamily = npcIt != state_.world.npcs.end() && npcIt->alive &&
                !character().familyId.empty() &&
                npcIt->character.familyId == character().familyId;
            if (npcIt == state_.world.npcs.end() || !npcIt->alive ||
                (!isChild && !isSpouse && !isFamily)) {
                result.message = "Only your spouse, children, or family may inherit by will.";
                return result;
            }
            int otherTotal = 0;
            for (const auto& [heirId, pct] : character().willPercent) {
                if (heirId == command.targetId) continue;
                otherTotal += pct;
            }
            if (percent > 0 && otherTotal + percent > 100) {
                result.message = "The will cannot exceed 100% (other bequests total " +
                    std::to_string(otherTotal) + "%). Lower another heir's share first.";
                return result;
            }
            if (percent <= 0) character().willPercent.erase(command.targetId);
            else character().willPercent[command.targetId] = percent;
            int total = 0;
            for (const auto& [heirId, pct] : character().willPercent) { (void)heirId; total += pct; }
            result.success = true;
            result.message = percent <= 0
                ? "Removed " + npcIt->character.name + " from your will."
                : "Your will leaves " + std::to_string(percent) + "% to " +
                    npcIt->character.name + " (allocations total " +
                    std::to_string(total) + "%).";
            recordEvent(core::DomainEventType::World, result.message);
            return result;
        }
        case core::CommandType::AttackNpc: {
            if (command.targetId.rfind("bg:", 0) == 0) {
                if (state_.activity.active) {
                    result.message = state_.activity.kind == core::ActivityKind::Sleep
                        ? "You are asleep. Wake up before fighting."
                        : "You cannot attack while busy.";
                    return result;
                }
                if (hasPendingBattle()) {
                    result.message = "Finish the fight first.";
                    return result;
                }
                const auto bg = findBackgroundNpc(command.targetId);
                bool tombstoned = false;
                if (bg.has_value()) {
                    if (const auto it = state_.backgroundNpcDead.find(bg->townId);
                        it != state_.backgroundNpcDead.end()) {
                        if (const auto dayIt = it->second.find(bg->id);
                            dayIt != it->second.end() &&
                            state_.world.day - dayIt->second <
                                systems::kBackgroundNpcRespawnDays)
                            tombstoned = true;
                    }
                }
                if (!bg.has_value() || tombstoned) {
                    result.message = "That person cannot be found.";
                    return result;
                }
                if (bg->townId != state_.currentTownId ||
                    !state_.currentLocationId.empty() || state_.inLocalArea) {
                    result.message = "You must face them in town.";
                    return result;
                }
                if (!isActorWithinAttackRange(command.targetId)) {
                    result.success = startAttackApproach(command.targetId, result.message);
                    return result;
                }
                core::Character opponent = materializeBackgroundOpponent(*bg);
                if (!state_.autoResolveFights) {
                    queuePendingBattle(opponent, "background_npc", bg->lootTableId);
                    pendingBattle_.actorId = bg->id;
                    pendingBattle_.placeId = bg->townId;
                    result.success = true;
                    result.message = "You square up against " + bg->name +
                        ". Choose to fight yourself or auto-resolve.";
                    return result;
                }
                int rounds = 0;
                const bool won = runAutoBout(opponent, rounds);
                result.success = won;
                result.message = applyBackgroundNpcAttackOutcome(bg->id, won);
                recordEvent(core::DomainEventType::World, result.message);
                return result;
            }
            if (command.targetId.rfind("beast:", 0) == 0) {
                if (state_.activity.active) {
                    result.message = state_.activity.kind == core::ActivityKind::Sleep
                        ? "You are asleep. Wake up before fighting."
                        : "You cannot attack while busy.";
                    return result;
                }
                if (hasPendingBattle()) {
                    result.message = "Finish the fight first.";
                    return result;
                }
                const auto beast = findWildBeast(command.targetId);
                bool tombstoned = false;
                if (beast.has_value()) {
                    if (const auto it = state_.wildBeastKills.find(beast->placeId);
                        it != state_.wildBeastKills.end()) {
                        if (const auto dayIt = it->second.find(beast->actorId);
                            dayIt != it->second.end() &&
                            state_.world.day - dayIt->second <
                                systems::kWildBeastRespawnDays)
                            tombstoned = true;
                    }
                }
                if (!beast.has_value() || tombstoned) {
                    result.message = "That beast cannot be found.";
                    return result;
                }
                const bool here =
                    (state_.inLocalArea && beast->placeId == localArea().id) ||
                    (!state_.inLocalArea && !state_.currentLocationId.empty() &&
                     beast->placeId == state_.currentLocationId);
                if (!here) {
                    result.message = "That beast is not here.";
                    return result;
                }
                const auto* profile = data_.enemy(beast->profileId);
                if (profile == nullptr) {
                    result.message = "Nothing answers your challenge.";
                    return result;
                }
                if (!isActorWithinAttackRange(command.targetId)) {
                    result.success = startAttackApproach(command.targetId, result.message);
                    return result;
                }
                core::Character opponent = makeProfileEnemy(
                    *profile, beast->tier,
                    static_cast<unsigned>(systems::LootEngine::seedFor(
                        "beastfight|" + beast->actorId, state_.world.day, 0) &
                        0xffffffffull));
                const double aggressionScale = 0.7 + 0.6 * beast->aggression;
                for (auto& [attrId, attr] : opponent.attributes) {
                    (void)attrId;
                    attr.value *= aggressionScale;
                }
                if (!state_.autoResolveFights) {
                    queuePendingBattle(opponent, "wild_beast", profile->lootTableId);
                    pendingBattle_.actorId = beast->actorId;
                    pendingBattle_.placeId = beast->placeId;
                    pendingBattle_.severity = beast->tier;
                    result.success = true;
                    result.message = "You square up against " + beast->name +
                        ". Choose to fight yourself or auto-resolve.";
                    return result;
                }
                int rounds = 0;
                const bool won = runAutoBout(opponent, rounds);
                result.success = won;
                result.message =
                    applyWildBeastAttackOutcome(beast->actorId, beast->placeId, won);
                recordEvent(core::DomainEventType::World, result.message);
                return result;
            }
            auto npcIt = std::find_if(state_.world.npcs.begin(), state_.world.npcs.end(),
                [&command](const core::Npc& entry) {
                    return entry.persistentId == command.targetId;
                });
            if (npcIt == state_.world.npcs.end() || !npcIt->alive) {
                result.message = "That person cannot be found.";
                return result;
            }
            if (npcIt->settlementId != state_.currentTownId ||
                !state_.currentLocationId.empty() || state_.inLocalArea) {
                result.message = "You must face them in town.";
                return result;
            }
            if (!isActorWithinAttackRange(command.targetId)) {
                result.success = startAttackApproach(command.targetId, result.message);
                return result;
            }
            const std::string victimName = npcIt->character.name;
            core::Character opponent = npcIt->character;
            if (!state_.autoResolveFights) {
                queuePendingBattle(opponent, "npc", "", command.targetId);
                result.success = true;
                result.message = "You square up against " + victimName +
                    ". Choose to fight yourself or auto-resolve.";
                return result;
            }
            int rounds = 0;
            const bool won = runAutoBout(opponent, rounds);
            result.success = won;
            result.message = applyNpcAttackOutcome(command.targetId, won);
            recordEvent(core::DomainEventType::World, result.message);
            return result;
        }
        case core::CommandType::BuyNpcItem: {
            auto npcIt = std::find_if(state_.world.npcs.begin(), state_.world.npcs.end(),
                [&command](const core::Npc& entry) {
                    return entry.persistentId == command.actorId;
                });
            const auto itemIt = items_.items().find(command.targetId);
            if (npcIt == state_.world.npcs.end() || !npcIt->alive || itemIt == items_.items().end()) {
                result.message = "That trade cannot be made.";
                return result;
            }
            if (npcIt->settlementId != state_.currentTownId) {
                result.message = npcIt->character.name + " is in another town.";
                return result;
            }
            const core::ItemDefinition& definition = itemIt->second;
            bool held = false;
            for (const auto& stack : npcIt->character.inventory.stacks)
                if (stack.itemId == command.targetId && stack.quantity > 0) held = true;
            if (!held) {
                result.message = npcIt->character.name + " does not have that to sell.";
                return result;
            }
            int price = static_cast<int>(std::ceil(definition.value * 1.5));
            const int favor = state_.npcFavor[npcIt->persistentId];
            price = std::max(1, price - price * std::min(30, favor) / 100);
            if (!npcIt->character.inventory.remove(command.targetId, 1, definition.weight)) {
                result.message = npcIt->character.name + " will not part with that.";
                return result;
            }
            if (!core::pay(character(), {price, definition.currency})) {
                npcIt->character.inventory.add(definition, 1);
                result.message = "You cannot afford it.";
                return result;
            }
            if (!character().inventory.add(definition, 1)) {
                npcIt->character.inventory.add(definition, 1);
                core::credit(character(), {price, definition.currency});
                result.message = "Your pack cannot hold it.";
                return result;
            }
            state_.npcFavor[npcIt->persistentId] = favor + 1;
            result.success = true;
            result.message = "Bought " + definition.name + " from " +
                npcIt->character.name + ".";
            recordEvent(core::DomainEventType::Item, result.message);
            return result;
        }
        case core::CommandType::ToggleAffiliationConcealment: {
            for (auto& membership : character().society.memberships) {
                if (membership.organizationId != command.targetId) continue;
                membership.affiliationConcealed = !membership.affiliationConcealed;
                result.success = true;
                result.message = membership.affiliationConcealed
                    ? "You keep your affiliation hidden."
                    : "You openly acknowledge your affiliation.";
                recordEvent(core::DomainEventType::Custom, result.message);
                return result;
            }
            result.message = "You do not belong to that organization.";
            return result;
        }
        case core::CommandType::ApplyOrganization: {
            result.success = applyToOrganization(command.targetId, result.message);
            return result;
        }
        case core::CommandType::DoOrganizationTask: {
            result.success = startOrganizationTask(command.targetId, command.actorId,
                result.message);
            return result;
        }
        case core::CommandType::BuyOrganizationStock: {
            result.success = buyOrganizationStock(command.targetId, command.actorId,
                result.message);
            return result;
        }
        case core::CommandType::OrganizationIntrigue: {
            result.success = systems::OrganizationSystem::applyIntrigue(
                state_, data_, command.targetId, command.actorId, result.message);
            if (result.success)
                recordEvent(core::DomainEventType::World, result.message);
            return result;
        }
        case core::CommandType::ShareMeal: {
            result.success = shareMealWithNpc(command.targetId, result.message);
            return result;
        }
        case core::CommandType::FamilyDinner: {
            result.success = familyDinner(result.message);
            return result;
        }
        case core::CommandType::LendCoin: {
            result.success = lendCoinToNpc(command.targetId,
                static_cast<int>(std::lround(command.amount)), result.message);
            return result;
        }
        case core::CommandType::TavernGame: {
            result.success = playTavernGame(command.targetId, command.customName,
                std::max(1, static_cast<int>(std::lround(command.amount))),
                result.message);
            return result;
        }
        case core::CommandType::FestivalStall: {
            result.success = playFestivalStall(command.customName, result.message);
            return result;
        }
        case core::CommandType::ClaimLetterEnclosure: {
            result.success = claimLetterEnclosure(command.targetId, result.message);
            return result;
        }
        case core::CommandType::ListenRumors: {
            result.success = listenTavernRumors(command.amount > 0.0, result.message);
            return result;
        }
        case core::CommandType::HireNpc: {
            auto npcIt = std::find_if(state_.world.npcs.begin(), state_.world.npcs.end(),
                [&command](const core::Npc& entry) {
                    return entry.persistentId == command.targetId;
                });
            if (npcIt == state_.world.npcs.end() || !npcIt->alive) {
                result.message = "That person cannot be hired.";
                return result;
            }
            if (npcIt->settlementId != state_.currentTownId) {
                result.message = npcIt->character.name + " is in another town.";
                return result;
            }
            const int price = hirePrice(command.targetId);
            const int offered = static_cast<int>(command.amount);
            if (offered < price) {
                result.message = npcIt->character.name +
                    " wants " + std::to_string(price) + " gold to help.";
                return result;
            }
            if (!core::pay(character(), {offered, core::Currency::Gold})) {
                result.message = "You cannot afford the hire fee.";
                return result;
            }
            state_.npcFavor[command.targetId] += 5;
            const auto healPlayer = [this]() {
                for (auto it = character().ailments.begin();
                     it != character().ailments.end(); ++it) {
                    if (it->kind == "curse") continue;
                    if (it->kind == "soul") {
                        it->hoursRemaining *= 0.5;
                        if (it->hoursRemaining <= 0.0) character().ailments.erase(it);
                    } else {
                        character().ailments.erase(it);
                    }
                    return true;
                }
                if (!character().injuries.empty()) {
                    auto& injury = character().injuries.front();
                    injury.treated = true;
                    injury.requiresTreatment = false;
                    injury.healingHoursRemaining = std::max(0.0,
                        injury.healingHoursRemaining * 0.5);
                    return true;
                }
                return false;
            };
            const std::string& occ = npcIt->occupation;
            result.success = true;
            if (occ.find("Healer") != std::string::npos ||
                occ.find("Physician") != std::string::npos) {
                result.message = healPlayer()
                    ? npcIt->character.name + " tends your ailment."
                    : npcIt->character.name + " finds nothing to treat.";
            } else if (!npcIt->combatStyleLevels.empty()) {
                std::string bestStyle;
                int bestLevel = -1;
                for (const auto& [styleId, level] : npcIt->combatStyleLevels)
                    if (level > bestLevel) { bestLevel = level; bestStyle = styleId; }
                combatStyleEngine_.train(character(), bestStyle, 1.0, bestLevel);
                result.message = npcIt->character.name + " drills you in " + bestStyle + ".";
            } else {
                character().needs.physicalFatigue =
                    std::min(100.0, character().needs.physicalFatigue + 20.0);
                result.message = npcIt->character.name +
                    " covers your chores while you rest.";
            }
            recordEvent(core::DomainEventType::World, result.message);
            return result;
        }
        case core::CommandType::AskFavor: {
            const int favor = state_.npcFavor[command.targetId];
            if (favor < 20) {
                result.message = "That favor needs 20 standing (yours: " +
                    std::to_string(favor) + ").";
                return result;
            }
            auto npcIt = std::find_if(state_.world.npcs.begin(), state_.world.npcs.end(),
                [&command](const core::Npc& entry) {
                    return entry.persistentId == command.targetId;
                });
            if (npcIt == state_.world.npcs.end() || !npcIt->alive) {
                result.message = "They cannot be found.";
                return result;
            }
            state_.npcFavor[command.targetId] -= 20;
            result.success = true;
            std::string tokenId;
            for (const auto& stack : npcIt->character.inventory.stacks)
                if (stack.itemId.rfind("teleport_token", 0) == 0 && stack.quantity > 0)
                    tokenId = stack.itemId;
            if (!tokenId.empty()) {
                const auto defIt = items_.items().find(tokenId);
                if (defIt != items_.items().end() &&
                    npcIt->character.inventory.remove(tokenId, 1, defIt->second.weight) &&
                    character().inventory.add(defIt->second, 1)) {
                    result.message = npcIt->character.name +
                        " presses a formation token into your hand.";
                    recordEvent(core::DomainEventType::Item, result.message);
                    return result;
                }
            }
            const std::string& occ = npcIt->occupation;
            if (occ.find("Healer") != std::string::npos ||
                occ.find("Physician") != std::string::npos) {
                bool tended = false;
                for (auto it = character().ailments.begin();
                     it != character().ailments.end(); ++it) {
                    if (it->kind == "curse") continue;
                    character().ailments.erase(it);
                    tended = true;
                    break;
                }
                result.message = tended
                    ? npcIt->character.name + " quietly treats your ailment."
                    : npcIt->character.name + " finds nothing to treat.";
            } else if (!npcIt->combatStyleLevels.empty()) {
                std::string bestStyle;
                int bestLevel = -1;
                for (const auto& [styleId, level] : npcIt->combatStyleLevels)
                    if (level > bestLevel) { bestLevel = level; bestStyle = styleId; }
                combatStyleEngine_.train(character(), bestStyle, 0.5, bestLevel);
                result.message = npcIt->character.name + " shares a few pointers.";
            } else {
                const auto rationIt = items_.items().find("travel_ration");
                if (rationIt != items_.items().end() &&
                    character().inventory.add(rationIt->second, 1)) {
                    result.message = npcIt->character.name +
                        " shares a travel ration with you.";
                } else {
                    result.message = npcIt->character.name + " nods warmly.";
                }
            }
            recordEvent(core::DomainEventType::World, result.message);
            return result;
        }
        case core::CommandType::BuyLivestock: {
            const auto* animal = data_.animal(command.targetId);
            const auto ownedIt = state_.ownedProperties.find(command.actorId);
            if (!animal || !animal->farmable) {
                result.message = "That is not livestock for sale.";
                return result;
            }
            if (ownedIt == state_.ownedProperties.end() ||
                !ownedIt->second.hasReadyFacility("animal_pen", state_.world.day)) {
                result.message = "Build an Animal Pen at a property first.";
                return result;
            }
            if (!atProperty(command.actorId)) {
                result.message = "You must be at that property to buy livestock for its pen.";
                return result;
            }
            if (penUsedUnits(ownedIt->second) + animal->capacityCost > 20) {
                result.message = "The pen is full.";
                return result;
            }
            const core::CurrencyAmount price{animal->price,
                core::currencyFromId(animal->currency)};
            if (!core::pay(character(), price)) {
                result.message = "You cannot afford that livestock.";
                return result;
            }
            core::PenAnimalState penAnimal;
            penAnimal.speciesId = animal->id;
            penAnimal.acquiredDay = state_.world.day;
            penAnimal.fedThroughDay = state_.world.day;
            penAnimal.nextProduceDay = state_.world.day + animal->growDays;
            penAnimal.nextBreedDay = state_.world.day + animal->breedDays;
            ownedIt->second.animals.push_back(std::move(penAnimal));
            result.success = true;
            result.message = "Bought a " + animal->name + " for the pen.";
            recordEvent(core::DomainEventType::World, result.message);
            return result;
        }
        case core::CommandType::TendPen: {
            const auto ownedIt = state_.ownedProperties.find(command.targetId);
            if (ownedIt == state_.ownedProperties.end() ||
                !ownedIt->second.hasReadyFacility("animal_pen", state_.world.day)) {
                result.message = "There is no ready animal pen there.";
                return result;
            }
            if (!atProperty(command.targetId)) {
                result.message = "You must be at that property to tend its animal pen.";
                return result;
            }
            advanceHours(1.0 / 6.0);
            int fed = 0;
            int unfed = 0;
            int produced = 0;
            for (auto& animal : ownedIt->second.animals) {
                const auto* def = data_.animal(animal.speciesId);
                if (!def) continue;
                if (animal.fedThroughDay < state_.world.day) {
                    const auto feedIt = items_.items().find(def->feedItemId);
                    if (feedIt != items_.items().end() &&
                        character().inventory.remove(def->feedItemId, 1,
                            feedIt->second.weight)) {
                        animal.fedThroughDay = state_.world.day;
                        ++fed;
                    } else {
                        ++unfed;
                    }
                }
                if (def->produceDays > 0 && !def->produceItemId.empty() &&
                    animal.growthDays >= def->growDays &&
                    state_.world.day >= animal.nextProduceDay) {
                    const auto produceIt = items_.items().find(def->produceItemId);
                    if (produceIt != items_.items().end() &&
                        character().inventory.add(produceIt->second, 1)) {
                        ++produced;
                        animal.nextProduceDay = state_.world.day + def->produceDays;
                    }
                }
            }
            result.success = true;
            result.message = "Tended the pen: fed " + std::to_string(fed) +
                ", unfed " + std::to_string(unfed) + ", collected " +
                std::to_string(produced) + " produce.";
            recordEvent(core::DomainEventType::World, result.message);
            return result;
        }
        case core::CommandType::CullAnimal: {
            const auto ownedIt = state_.ownedProperties.find(command.actorId);
            if (ownedIt == state_.ownedProperties.end() ||
                !ownedIt->second.hasReadyFacility("animal_pen", state_.world.day)) {
                result.message = "No animal pen there.";
                return result;
            }
            if (!atProperty(command.actorId)) {
                result.message = "You must be at that property to cull livestock.";
                return result;
            }
            const auto animalIt = std::find_if(ownedIt->second.animals.begin(),
                ownedIt->second.animals.end(),
                [&command](const core::PenAnimalState& entry) {
                    return entry.speciesId == command.targetId;
                });
            if (animalIt == ownedIt->second.animals.end()) {
                result.message = "No such animal in the pen.";
                return result;
            }
            const auto* def = data_.animal(animalIt->speciesId);
            const auto meatIt = def != nullptr
                ? items_.items().find(def->meatItemId) : items_.items().end();
            if (!def || meatIt == items_.items().end() ||
                !character().inventory.add(meatIt->second, 1)) {
                result.message = "The pack cannot hold the meat.";
                return result;
            }
            if (butcheryTier() >= 0 && rng_.chance(0.25 + 0.1 * butcheryTier()))
                character().inventory.add(meatIt->second, 1);
            const std::string speciesName = def->name;
            ownedIt->second.animals.erase(animalIt);
            result.success = true;
            result.message = "Culled a " + speciesName + "; took " +
                meatIt->second.name + ".";
            recordEvent(core::DomainEventType::World, result.message);
            return result;
        }
        case core::CommandType::JoinFestival: {
            const auto pulseIt = state_.townPulse.find(state_.currentTownId);
            if (pulseIt == state_.townPulse.end() ||
                pulseIt->second.activeEventKind != "festival" ||
                state_.world.day > pulseIt->second.eventExpiresDay) {
                result.message = "No festival is being held here.";
                return result;
            }
            const std::string key = "festival:" + state_.currentTownId + "@" +
                std::to_string(state_.world.day);
            if (state_.nodeHarvests[key] >= 1) {
                result.message = "You have had your fill of the festival today.";
                return result;
            }
            const core::CurrencyAmount fee{5, core::Currency::Gold};
            if (!core::pay(character(), fee)) {
                result.message = "The festival games cost " +
                    core::formatCurrency(fee) + ".";
                return result;
            }
            state_.nodeHarvests[key] = 1;
            const double skill = std::max({effectiveAttribute(character(), "dexterity"),
                effectiveAttribute(character(), "strength"),
                effectiveAttribute(character(), "insight")});
            const double difficulty = 6.0 + static_cast<double>(state_.world.day % 5);
            advanceHours(2.0);
            if (skill + rng_.nextDouble() * 3.0 >= difficulty) {
                core::credit(character(), {40, core::Currency::Gold});
                character().fame += 1;
                result.success = true;
                result.message =
                    "You win the festival contest! Prize: 40 gold and local fame.";
            } else {
                core::credit(character(), {5, core::Currency::Gold});
                result.success = true;
                result.message =
                    "You lose the contest but enjoy the stalls (5 gold consolation).";
            }
            recordEvent(core::DomainEventType::World, result.message);
            return result;
        }
        case core::CommandType::RefineTechnique: {
            const auto resolved = techniqueProgression_.resolveTechnique(character(),
                command.targetId);
            if (!resolved) {
                result.message = "There is no such technique to refine.";
                return result;
            }
            auto masteryIt = character().techniqueMastery.find(resolved->id);
            if (masteryIt == character().techniqueMastery.end()) {
                result.message = "You have not learned " + resolved->name + ".";
                return result;
            }
            auto& mastery = masteryIt->second;
            if (mastery.masteryLevel < resolved->maxLevel) {
                result.message = "Reach maximum mastery of " + resolved->name +
                    " before refining it.";
                return result;
            }
            if (mastery.rank >= balance_.technique.maxRankFromRefinement) {
                result.message = resolved->name + " is already at its refined limit (rank " +
                    std::to_string(mastery.rank) + ").";
                return result;
            }
            const int cost = balance_.technique.refinementSpiritStoneCostPerRank *
                std::max(1, mastery.rank);
            if (character().spiritStones < cost) {
                result.message = "Refinement costs " + std::to_string(cost) +
                    " spirit stones.";
                return result;
            }
            character().spiritStones -= cost;
            ++mastery.rank;
            result.success = true;
            result.message = resolved->name + " refined to rank " +
                std::to_string(mastery.rank) + " (-" + std::to_string(cost) +
                " spirit stones).";
            recordEvent(core::DomainEventType::Training, result.message);
            return result;
        }
        case core::CommandType::OpenShop: {
            const auto* town = townEngine_.town(state_.currentTownId);
            const registry::TownBuildingDefinition* market = nullptr;
            if (town) {
                for (const auto& building : town->buildings) {
                    if (building.serviceType != "market" &&
                        building.serviceType != "general_store" &&
                        building.serviceType != "spirit_market") continue;
                    market = &building;
                    break;
                }
            }
            if (!market) {
                result.message = "You need a market town to keep a stall.";
                return result;
            }
            auto& shop = state_.shop;
            if (shop.open && shop.townId != state_.currentTownId) {
                result.message = "Your stall is already open in " + shop.townId + ".";
                return result;
            }
            if (!shop.open) {
                if (!core::pay(character(), {10, core::Currency::Gold})) {
                    result.message = "A stall license costs 10 gold.";
                    return result;
                }
                shop.open = true;
                shop.townId = state_.currentTownId;
                shop.buildingId = market->id;
            }
            result.success = true;
            result.message = "Your stall is open at " + market->name + ".";
            return result;
        }
        case core::CommandType::StockShop: {
            auto& shop = state_.shop;
            if (!shop.open || shop.townId != state_.currentTownId) {
                result.message = "Open your stall here first.";
                return result;
            }
            if (command.targetId == core::GoldCoinItemId) {
                result.message = "Coins are money, not stall stock.";
                return result;
            }
            const int amount = static_cast<int>(std::lround(command.amount));
            const auto itemIt = items_.items().find(command.targetId);
            if (itemIt == items_.items().end() || amount == 0) {
                result.message = "Choose an item and amount.";
                return result;
            }
            if (amount > 0) {
                if (!character().inventory.remove(command.targetId, amount,
                        itemIt->second.weight)) {
                    result.message = "You do not have that many.";
                    return result;
                }
                shop.stock[command.targetId] += amount;
                if (!shop.prices.contains(command.targetId))
                    shop.prices[command.targetId] = itemIt->second.value;
                result.message = "Stocked " + std::to_string(amount) + "x " +
                    itemIt->second.name + ".";
            } else {
                const int wanted = std::min(-amount, shop.stock[command.targetId]);
                if (wanted <= 0) {
                    result.message = "None of that is in the stall.";
                    return result;
                }
                if (!character().inventory.add(itemIt->second, wanted)) {
                    result.message = "Your pack cannot hold them.";
                    return result;
                }
                shop.stock[command.targetId] -= wanted;
                result.message = "Took back " + std::to_string(wanted) + "x " +
                    itemIt->second.name + ".";
            }
            result.success = true;
            return result;
        }
        case core::CommandType::SetShopPrice: {
            auto& shop = state_.shop;
            if (!shop.stock.contains(command.targetId) || shop.stock[command.targetId] <= 0) {
                result.message = "Stock that item first.";
                return result;
            }
            const int price = std::max(1, static_cast<int>(std::lround(command.amount)));
            shop.prices[command.targetId] = price;
            result.success = true;
            result.message = "Price set to " + std::to_string(price) + ".";
            return result;
        }
        case core::CommandType::SetStallSupply: {
            auto& shop = state_.shop;
            if (!shop.open) {
                result.message = "Open your stall before setting its supply chain.";
                return result;
            }
            if (command.targetId.empty()) {
                shop.supplyPropertyId.clear();
                shop.autoSupplyEnabled = false;
                result.success = true;
                result.message = "Stall supply chain cleared.";
                return result;
            }
            const auto ownedIt = state_.ownedProperties.find(command.targetId);
            const auto* property = data_.property(command.targetId);
            if (ownedIt == state_.ownedProperties.end() || !property) {
                result.message = "Choose an owned property as the stall's supplier.";
                return result;
            }
            if (property->townId != shop.townId) {
                result.message = "The supply property must be in the stall's town.";
                return result;
            }
            const bool enable = command.customName != "off";
            if (enable && ownedIt->second.stewards <= 0) {
                result.message = "Hire a steward at the property to run stall restocking.";
                return result;
            }
            shop.supplyPropertyId = command.targetId;
            shop.autoSupplyTarget = std::clamp(
                static_cast<int>(std::lround(command.amount)), 1, 50);
            shop.autoSupplyEnabled = enable;
            result.success = true;
            result.message = enable
                ? "Steward will stock the stall from " + property->name + " up to " +
                    std::to_string(shop.autoSupplyTarget) + " per item each day."
                : "Stall auto-supply paused.";
            recordEvent(core::DomainEventType::World, result.message);
            return result;
        }
        case core::CommandType::Ascend: {
            const auto& realms = data_.realms();
            if (realms.empty() ||
                character().cultivation.realmId != realms.back().id) {
                result.message = "Only a cultivator at the final realm can ascend.";
                return result;
            }
            ++character().legacyCount;
            auto& cultivation = character().cultivation;
            cultivation.realmId = realms.front().id;
            cultivation.realmStage = 0;
            cultivation.realmRank = 0;
            systems::setBaseMaximumQi(character(),
                std::max(1.0, balance_.character.startingMaximumQiMinimum));
            cultivation.currentQi = cultivation.maximumQi;
            cultivation.qiExperience = 0.0;
            cultivation.breakthroughProgress = 0.0;
            cultivation.lastBreakthroughQiCost =
                balance_.cultivation.startingBreakthroughQiCost;
            cultivation.breakthroughDifficulty = 0.0;
            for (auto& method : cultivation.methods) method.activelyCultivated = false;
            character().spiritStones += 100 * character().legacyCount;
            result.success = true;
            result.message =
                "You step beyond the mortal ladder and begin again, carrying " +
                std::to_string(character().legacyCount) +
                " ascension(s). Your cultivation gains quicken. The cycle begins anew.";
            recordEvent(core::DomainEventType::World, result.message);
            return result;
        }
        case core::CommandType::PlaceTrap: {
            const auto* location = data_.location(state_.currentLocationId);
            if (!location ||
                (location->kind != "forest" && location->kind != "fields" &&
                 location->kind != "riverbank")) {
                result.message = "Traps need a forest, clearing, or riverbank.";
                return result;
            }
            if (command.targetId != "snare_trap" && command.targetId != "sturdy_snare") {
                result.message = "Place a snare trap.";
                return result;
            }
            if (state_.placedTraps.size() >= 3) {
                result.message = "You cannot tend more than three traps.";
                return result;
            }
            const auto itemIt = items_.items().find(command.targetId);
            if (itemIt == items_.items().end() ||
                !character().inventory.remove(command.targetId, 1, itemIt->second.weight)) {
                result.message = "No trap to place.";
                return result;
            }
            core::PlacedTrapState trap;
            trap.locationId = location->id;
            trap.placedDay = state_.world.day;
            trap.tier = itemIt->second.tier;
            state_.placedTraps.push_back(std::move(trap));
            result.success = true;
            result.message = "Trap set at " + location->name + ".";
            recordEvent(core::DomainEventType::World, result.message);
            return result;
        }
        case core::CommandType::RemoveTrap: {
            const auto trapIt = std::find_if(state_.placedTraps.begin(),
                state_.placedTraps.end(),
                [&command](const core::PlacedTrapState& entry) {
                    return entry.locationId == command.targetId;
                });
            if (trapIt == state_.placedTraps.end()) {
                result.message = "No trap there.";
                return result;
            }
            state_.placedTraps.erase(trapIt);
            result.success = true;
            result.message = "Trap taken up.";
            recordEvent(core::DomainEventType::World, result.message);
            return result;
        }
        case core::CommandType::FieldRepair: {
            if (state_.currentLocationId.empty()) {
                result.message = "Field repairs need the outdoors (a camp or wild place).";
                return result;
            }
            auto* stack = character().inventory.stackFor(command.targetId);
            if (!stack) {
                result.message = "That is not in the pack.";
                return result;
            }
            const auto defIt = items_.items().find(stack->itemId);
            if (defIt == items_.items().end() ||
                (defIt->second.category != "weapon" && defIt->second.category != "armor" &&
                 defIt->second.category != "tool")) {
                result.message = "Only weapons, armor and tools can be field-repaired.";
                return result;
            }
            if (stack->durability >= defIt->second.maximumDurability) {
                result.message = defIt->second.name + " is already in full condition.";
                return result;
            }
            const std::string kitId =
                defIt->second.category == "armor" ? "sewing_kit" : "whetstone";
            const auto kitIt = items_.items().find(kitId);
            if (kitIt == items_.items().end() ||
                !character().inventory.remove(kitId, 1, kitIt->second.weight)) {
                result.message = std::string("Field repair needs ") +
                    (defIt->second.category == "armor" ? "a sewing kit." : "a whetstone.");
                return result;
            }
            advanceHours(physicalDurationHours(1.0 / 6.0));
            stack = character().inventory.stackFor(command.targetId);
            const int restored = std::min(25,
                defIt->second.maximumDurability - stack->durability);
            stack->durability += restored;
            result.success = true;
            result.message = "Field-repaired " + defIt->second.name +
                " (+" + std::to_string(restored) + " durability).";
            recordEvent(core::DomainEventType::Item, result.message);
            return result;
        }
        case core::CommandType::CookRecipe: {
            const auto* recipe = data_.cookingRecipe(command.targetId);
            if (!recipe) {
                result.message = "Unknown recipe.";
                return result;
            }
            if (state_.activity.active) {
                result.message = "Finish the current activity before cooking.";
                return result;
            }
            // Composite dishes need real heat: a lit campfire/hearth within
            // reach (the fire panel provides the actual cooking fire) or a
            // ready owned kitchen. A tinderbox alone no longer cooks.
            const bool litFireOk = !nearbyFireId().empty();
            const bool campfireOk = !state_.currentLocationId.empty() && litFireOk;
            bool kitchenOk = false;
            if (!presentPropertyId_.empty() && atProperty(presentPropertyId_)) {
                const auto ownedIt = state_.ownedProperties.find(presentPropertyId_);
                kitchenOk = ownedIt != state_.ownedProperties.end() &&
                    ownedIt->second.hasReadyFacility("kitchen", state_.world.day);
            }
            const bool stationOk = recipe->station == "kitchen" ? kitchenOk :
                recipe->station == "campfire" ? campfireOk : (campfireOk || kitchenOk || litFireOk);
            if (!stationOk) {
                result.message = recipe->station == "kitchen"
                    ? "This dish needs a kitchen (build one at a property)."
                    : "Cooking needs a lit campfire or a kitchen.";
                return result;
            }
            if (cookingLevel() < recipe->requiredCookingLevel) {
                result.message = "Your cooking (level " + std::to_string(cookingLevel()) +
                    ") is not ready for " + recipe->name + " (needs level " +
                    std::to_string(recipe->requiredCookingLevel) + ").";
                return result;
            }
            const auto outputIt = items_.items().find(recipe->outputItemId);
            if (outputIt == items_.items().end()) {
                result.message = "Unknown dish.";
                return result;
            }
            std::string missingIngredient;
            if (!systems::IngredientPool::hasCookingIngredients(
                    character().inventory, items_, *recipe, &missingIngredient)) {
                result.message = "Not enough " + missingIngredient + " to cook " +
                    recipe->name + ".";
                return result;
            }
            const int bonusYield = rng_.chance(cookingLevel() * 0.02) ? 1 : 0;
            const int outputQty = recipe->outputQty + bonusYield;
            if (character().inventory.carriedWeight +
                    outputIt->second.weight * outputQty >
                character().inventory.maximumWeight) {
                result.message = "The pack cannot hold the finished dish.";
                return result;
            }
            if (!systems::IngredientPool::consumeCookingIngredients(
                    character().inventory, items_, *recipe)) {
                result.message = "Could not gather the ingredients.";
                return result;
            }
            advanceHours(physicalDurationHours(recipe->minutes / 60.0));
            const bool added = character().inventory.add(outputIt->second, outputQty);
            character().cookingExperience += 15.0 + recipe->minutes / 2.0 +
                outputIt->second.tier * 10.0;
            result.success = added;
            result.message = "Cooked " + std::to_string(outputQty) + "x " +
                outputIt->second.name + " (" + std::to_string(recipe->minutes) + "m).";
            recordEvent(core::DomainEventType::Item, result.message);
            return result;
        }
        case core::CommandType::EnterProperty: {
            const auto* property = data_.property(command.targetId);
            if (!property || !state_.ownedProperties.contains(command.targetId)) {
                result.message = "You do not own that property.";
                return result;
            }
            if (property->townId != state_.currentTownId || !state_.currentLocationId.empty() ||
                state_.inLocalArea) {
                result.message = "You are not at that property.";
                return result;
            }
            if (state_.activity.active && state_.activity.kind == core::ActivityKind::Sleep) {
                result.message = "You are asleep. Wake up first.";
                return result;
            }
            presentPropertyId_ = command.targetId;
            result.success = true;
            result.message = "You enter " + property->name + ".";
            return result;
        }
        case core::CommandType::LeaveProperty: {
            if (presentPropertyId_.empty()) {
                result.message = "You are not at a property.";
                return result;
            }
            presentPropertyId_.clear();
            result.success = true;
            result.message = "You leave the property.";
            return result;
        }
        case core::CommandType::HomeMeal: {
            const std::string propertyId = command.actorId.empty()
                ? presentPropertyId_ : command.actorId;
            const auto ownedIt = state_.ownedProperties.find(propertyId);
            if (ownedIt == state_.ownedProperties.end() || !atProperty(propertyId)) {
                result.message = "You must be at that property to cook there.";
                return result;
            }
            if (!ownedIt->second.hasReadyFacility("kitchen", state_.world.day)) {
                result.message = "A ready kitchen is required to cook a meal.";
                return result;
            }
            if (state_.activity.active) {
                result.message = "Finish the current activity before cooking.";
                return result;
            }
            const auto itemIt = items_.items().find(command.targetId);
            if (itemIt == items_.items().end() || !rawFoodProfile(command.targetId).organic) {
                result.message = "That is not an organic cooking ingredient.";
                return result;
            }
            bool fromStorage = false;
            int carried = 0;
            for (const auto& stack : character().inventory.stacks)
                if (stack.itemId == command.targetId) carried += stack.quantity;
            if (carried <= 0) {
                auto& storage = state_.propertyStorage[propertyId];
                const auto stored = std::find_if(storage.begin(), storage.end(),
                    [&command](const core::InventoryStack& entry) {
                        return entry.itemId == command.targetId && entry.instanceId.empty();
                    });
                if (stored == storage.end()) {
                    result.message = "No " + itemIt->second.name +
                        " is carried or stored at this property.";
                    return result;
                }
                if (!character().inventory.add(itemIt->second, 1)) {
                    result.message = "The pack cannot hold the ingredient.";
                    return result;
                }
                if (--stored->quantity <= 0) storage.erase(stored);
                fromStorage = true;
            }
            if (ownedIt->second.maids <= 0)
                advanceHours(std::max(1.0 / 60.0, physicalDurationHours(1.0 / 6.0)));
            core::Command eat;
            eat.type = core::CommandType::Eat;
            eat.targetId = command.targetId;
            auto eaten = execute(eat);
            if (!eaten.success) {
                if (fromStorage) {
                    character().inventory.remove(command.targetId, 1, itemIt->second.weight);
                    auto& storage = state_.propertyStorage[propertyId];
                    const auto existing = std::find_if(storage.begin(), storage.end(),
                        [&command](const core::InventoryStack& entry) {
                            return entry.itemId == command.targetId && entry.instanceId.empty();
                        });
                    if (existing != storage.end()) ++existing->quantity;
                    else {
                        core::InventoryStack returned;
                        returned.itemId = command.targetId;
                        returned.quantity = 1;
                        storage.push_back(returned);
                    }
                }
                result.message = eaten.message;
                return result;
            }
            result.success = true;
            result.message = "Home-cooked " + itemIt->second.name + " (no coin, cooking level " +
                std::to_string(cookingLevel()) + "). " + eaten.message;
            recordEvent(core::DomainEventType::Item, result.message);
            return result;
        }
        case core::CommandType::Eat: {
            const auto item = items_.items().find(command.targetId);
            const auto rawFood = rawFoodProfile(command.targetId);
            if (item == items_.items().end() ||
                (item->second.hungerReduction <= 0.0 && rawFood.hungerReduction <= 0.0 &&
                 item->second.meridianQualityGain <= 0.0)) {
                result.message = "That item is not food.";
                return result;
            }
            if (!character().inventory.remove(command.targetId, 1, item->second.weight)) {
                result.message = "That food is not in the inventory.";
                return result;
            }
            const double hungerReduction = item->second.hungerReduction > 0.0
                ? item->second.hungerReduction : rawFood.hungerReduction;
            const bool isFood = hungerReduction > 0.0;
            double hungerBefore = 0.0;
            if (isFood) {
                hungerBefore = character().needs.hunger;
                needsEngine_.eat(character(), hungerReduction);
                result.message = "Ate " + item->second.name + "; hunger reduced by " +
                    std::to_string(static_cast<int>(std::lround(hungerReduction))) + ".";
            } else {
                result.message = "Used " + item->second.name + ".";
            }
            result.success = true;
            // Special nourishment only applies when the meal meaningfully feeds
            // the character; at full hunger extra servings cannot be chained as
            // pill substitutes.
            const bool nourishing = isFood &&
                hungerBefore > balance_.food.nourishingHungerThreshold;
            const double specialQiRecovery = item->second.qiRecoveryPercent > 0.0
                ? item->second.qiRecoveryPercent
                : (nourishing ? rawFood.qiRecoveryPercent : 0.0);
            if (nourishing && specialQiRecovery > 0.0 &&
                character().cultivation.maximumQi > 0.0) {
                systems::refreshEffectiveMaximumQi(character());
                const double restored = character().cultivation.maximumQi *
                    specialQiRecovery / 100.0;
                const double beforeQi = character().cultivation.currentQi;
                character().cultivation.currentQi = std::min(
                    character().cultivation.maximumQi,
                    character().cultivation.currentQi + restored);
                const double gained = character().cultivation.currentQi - beforeQi;
                if (gained > 0.0) {
                    char buffer[64];
                    std::snprintf(buffer, sizeof(buffer), "%.1f", gained);
                    result.message += " Qi +" + std::string(buffer) + ".";
                }
            }
            if (item->second.meridianQualityGain > 0.0) {
                // Consumable-sourced meridian gains obey the ledger cap.
                const double qualityGain = consumableEngine_.applyMeridianGain(
                    character(), item->second.meridianQualityGain, item->second.tier);
                if (qualityGain > 0.0)
                    result.message += " Meridian quality +" +
                        std::to_string(qualityGain) + ".";
            }
            if (nourishing && !item->second.foodXp.empty()) {
                // Food XP is consumable-sourced: capped per attribute.
                for (const auto& [attributeId, amount] : item->second.foodXp) {
                    const double applied = consumableEngine_.applyAttributeGain(
                        character(), attributeId, amount, item->second.tier);
                    if (applied > 0.0)
                        result.message += " " + attributeId + " +" +
                            std::to_string(static_cast<int>(std::lround(applied))) + ".";
                }
            }
            // Typed toxins from the item definition (single source; the old
            // generic raw-food toxin ailment no longer double-applies).
            for (const auto& [toxinType, amount] : item->second.toxins) {
                if (amount > 0.0)
                    bloodEngine_.applyToxin(character(), "torso", toxinType, amount);
            }
            if (!item->second.toxinCures.empty())
                bloodEngine_.cureToxins(character(), item->second.toxinCures);
            if (!item->second.ailmentCureTag.empty()) {
                if (injuryEngine_.cureAilment(character(), item->second.ailmentCureTag))
                    result.message += " The ailment breaks and fades.";
            }
            if (rawFood.organic) {
                if (nourishing && rawFood.fatigueRecovery > 0.0) {
                    character().needs.physicalFatigue = std::min(100.0,
                        character().needs.physicalFatigue + rawFood.fatigueRecovery);
                    character().needs.mentalFatigue = std::min(100.0,
                        character().needs.mentalFatigue + rawFood.fatigueRecovery);
                    result.message += " Its tonic properties ease fatigue.";
                }
                // Typed torso toxins above replace the generic ailment path
                // (no double application).
            }
            for (const auto& recipe : data_.cookingRecipes()) {
                if (recipe.outputItemId != command.targetId || recipe.buffId.empty())
                    continue;
                std::erase_if(character().activeBuffs,
                    [&recipe](const core::BuffState& buff) {
                        return buff.id == recipe.buffId;
                    });
                core::BuffState buff;
                buff.id = recipe.buffId;
                buff.name = recipe.name + " effect";
                buff.hoursRemaining = recipe.buffHours;
                buff.cultivationMultiplier = recipe.cultivationMultiplier;
                buff.sleepRecoveryBonus = recipe.sleepRecoveryBonus;
                buff.hungerRateMultiplier = recipe.hungerRateMultiplier;
                character().activeBuffs.push_back(std::move(buff));
                result.message += " Its effects linger (" + recipe.buffId + ").";
                break;
            }
            recordEvent(core::DomainEventType::Item, result.message);
            return result;
        }
        case core::CommandType::UseConsumable: {
            const auto item = items_.items().find(command.targetId);
            if (item == items_.items().end()) {
                result.message = "Unknown item.";
                return result;
            }
            if (!character().inventory.remove(command.targetId, 1, item->second.weight)) {
                result.message = "That item is not in the inventory.";
                return result;
            }
            const auto outcome = consumableEngine_.use(character(), item->second);
            result.success = outcome.success;
            result.message = outcome.message;
            recordEvent(core::DomainEventType::Item, result.message);
            return result;
        }
        case core::CommandType::HarvestBlood: {
            const double proficiency = [this] {
                const auto found = character().utilityProficiency.find("blood_harvesting");
                return found == character().utilityProficiency.end() ? 0.0 : found->second;
            }();
            if (proficiency <= 0.0) {
                result.message = "You have no blood harvesting skill.";
                return result;
            }
            auto* victim = [&]() -> core::Npc* {
                for (auto& npc : state_.world.npcs)
                    if (npc.persistentId == command.targetId) return &npc;
                return nullptr;
            }();
            if (victim == nullptr || victim->alive) {
                result.message = "No corpse by that name to harvest.";
                return result;
            }
            if (victim->character.bloodHarvested) {
                result.message = "That corpse has already been drained.";
                return result;
            }
            bloodEngine_.ensureBloodNode(victim->character);
            const double percent = bloodEngine_.bloodPercent(victim->character);
            const double amount = bloodEngine_.harvestAmount(percent, proficiency);
            if (amount <= 0.0) {
                result.message = "There is no blood left to harvest.";
                return result;
            }
            victim->character.bloodHarvested = true;
            const int tier = std::clamp(victim->character.cultivation.realmRank, 0, 4);
            double demonicLoad = 0.0;
            for (const auto& [part, loads] : victim->character.bloodState.toxinsByPart)
                if (const auto found = loads.find("demonic"); found != loads.end())
                    demonicLoad += found->second;
            const bool demonicTainted = victim->demonicBlood ||
                demonicLoad >= balance_.blood.demonicHarvestToxinThreshold;
            std::string materialId = "blood_tier_" + std::to_string(tier);
            if (demonicTainted) {
                const std::string demonicId = "demonic_blood_tier_" + std::to_string(tier);
                if (items_.items().contains(demonicId)) materialId = demonicId;
            }
            const auto material = items_.items().find(materialId);
            if (material == items_.items().end()) {
                result.message = "The blood cannot be preserved.";
                return result;
            }
            const int quantity = std::clamp(
                static_cast<int>(std::lround(amount * 2.0)), 1, 5);
            character().inventory.add(material->second, quantity);
            // Witness/notoriety consequence fires at harvest completion.
            character().notoriety += 3;
            ++character().utilityProficiency["blood_harvesting"];
            result.success = true;
            result.message = "Harvested " + std::to_string(quantity) + " x " +
                material->second.name + " from " + victim->character.name +
                ". The act draws dark attention.";
            recordEvent(core::DomainEventType::Item, result.message);
            return result;
        }
        case core::CommandType::LeaveLocation: {
            if (sparringBoutActive_) {
                result.message = "You cannot leave while a bout is in progress.";
                return result;
            }
            if (state_.currentLocationId.empty()) {
                result.message = "You are already in town.";
                return result;
            }
            discardLootOnTravel();
            const auto* leavingLocation = data_.location(state_.currentLocationId);
            const TravelQuote quote = quoteLeaveLocation();
            if (quote.usesMovementArt && quote.divineSenseCost > 0.0)
                needsEngine_.spendDivineSense(character(), quote.divineSenseCost);
            const int minutes = std::max(1, quote.effectiveMinutes);
            const std::string originId = state_.currentLocationId;
            const std::string originKind = leavingLocation ? leavingLocation->kind
                                                           : std::string{"location"};
            state_.roadSegmentFromTown.clear();
            state_.roadSegmentToTown.clear();
            state_.roadSegmentTraveledMinutes = 0;
            if (quote.usesTransit) {
                startTransit(originId, originKind, state_.currentTownId, "town",
                    state_.currentTownId, "", minutes);
                state_.currentLocationId.clear();
                state_.inLocalArea = false;
                clearWildernessReveal();
                state_.localAreaLayer = "surface";
                result.success = true;
                result.message = "Setting out for " + state_.currentTownId +
                    " (" + formatDurationMinutes(minutes) + " on foot).";
                return result;
            }
            state_.currentLocationId.clear();
            state_.inLocalArea = false;
            clearWildernessReveal();
            state_.localAreaLayer = "surface";
            state_.worldGridX = worldRegion().townX;
            state_.worldGridY = worldRegion().townY;
            traveling_ = true;
            advanceHours(minutes / 60.0, true, HazardTickMode::Suppressed);
            traveling_ = false;
            result.success = true;
            result.message = "You return to town (" + formatDurationMinutes(minutes) + ").";
            recordEvent(core::DomainEventType::World, result.message);
            return result;
        }
        case core::CommandType::BuyWaystationSupply: {
            const auto* location = data_.location(state_.currentLocationId);
            if (!location || location->kind != "waystation") {
                result.message = "Supplies are sold at waystations and town shops.";
                return result;
            }
            static const std::pair<const char*, int> stock[] = {
                {"travel_ration", 5}, {"healing_pill", 15}, {"qi_pill", 25}};
            const auto stockIt = std::find_if(std::begin(stock), std::end(stock),
                [&command](const auto& entry) { return command.targetId == entry.first; });
            if (stockIt == std::end(stock)) {
                result.message = "The waystation does not sell that.";
                return result;
            }
            const auto itemIt = items_.items().find(stockIt->first);
            if (itemIt == items_.items().end() ||
                !core::pay(character(), {stockIt->second, core::Currency::Gold})) {
                result.message = "You cannot afford that supply.";
                return result;
            }
            if (!character().inventory.add(itemIt->second, 1)) {
                core::credit(character(), {stockIt->second, core::Currency::Gold});
                result.message = "The pack cannot hold it.";
                return result;
            }
            result.success = true;
            result.message = "Bought " + itemIt->second.name + " for " +
                std::to_string(stockIt->second) + " gold.";
            recordEvent(core::DomainEventType::Item, result.message);
            return result;
        }
        case core::CommandType::StableMount: {
            const auto* location = data_.location(state_.currentLocationId);
            if (!location || location->kind != "waystation") {
                result.message = "Stabling is available at waystations.";
                return result;
            }
            if (!hasMount()) {
                result.message = "You have no horse to stable.";
                return result;
            }
            {
                const auto feedIt = items_.items().find("feed_bag");
                const bool usedFeedBag = feedIt != items_.items().end() &&
                    character().inventory.stackFor("feed_bag") != nullptr &&
                    character().inventory.remove("feed_bag", 1, feedIt->second.weight);
                if (!usedFeedBag &&
                    !core::pay(character(), {8, core::Currency::Gold})) {
                    result.message = "Stabling costs 8 gold (or a feed bag).";
                    return result;
                }
            }
            std::erase_if(character().activeBuffs,
                [](const core::BuffState& buff) { return buff.id == "horse_fed"; });
            core::BuffState buff;
            buff.id = "horse_fed";
            buff.name = "Well-fed horse";
            buff.hoursRemaining = 12.0;
            character().activeBuffs.push_back(std::move(buff));
            result.success = true;
            result.message = "Your horse is fed and rested; the road will go easier.";
            recordEvent(core::DomainEventType::World, result.message);
            return result;
        }
        case core::CommandType::RestAtWaystation: {
            const auto* location = data_.location(state_.currentLocationId);
            if (!location || location->kind != "waystation") {
                result.message = "There is no waystation inn here.";
                return result;
            }
            if (state_.activity.active) {
                result.message = "Finish the current activity before resting.";
                return result;
            }
            if (!core::pay(character(), {15, core::Currency::Gold})) {
                result.message = "Resting at the inn costs 15 gold.";
                return result;
            }
            std::string error;
            if (!activityEngine_.start(state_.activity, character(),
                    core::ActivityKind::Sleep, location->id, 8, error)) {
                core::credit(character(), {15, core::Currency::Gold});
                result.message = error;
                return result;
            }
            state_.activity.sleepRecoveryMultiplier = 1.0;
            result.success = true;
            result.message = "You take a room at the waystation inn and sleep.";
            recordEvent(core::DomainEventType::World, result.message);
            return result;
        }
        case core::CommandType::RoadWait: {
            const auto* location = data_.location(state_.currentLocationId);
            if (!location || location->kind != "road") {
                result.message = "There is no road to wait on here. Head to the road out of town first.";
                return result;
            }
            const int hours = std::clamp(
                command.amount > 0.0 ? static_cast<int>(std::floor(command.amount)) : 1, 1, 12);
            std::string message = "You wait by the road for " + std::to_string(hours) + "h.";
            bool escortActive = false;
            int escortFee = 0;
            bool stoppedByEncounter = false;
            for (int hour = 0; hour < hours; ++hour) {
                advanceHours(1.0);
                const auto pulseIt = state_.townPulse.find(state_.currentTownId);
                const bool pulseBandits = pulseIt != state_.townPulse.end() &&
                    pulseIt->second.activeEventKind == "bandits";
                const bool pulseBeast = pulseIt != state_.townPulse.end() &&
                    pulseIt->second.activeEventKind == "beast";
                const int severity = pulseIt != state_.townPulse.end()
                    ? std::max(1, pulseIt->second.eventSeverity) : 1;
                {
                    std::mt19937_64 escortRng(systems::LootEngine::seedFor(
                        "roadwait|escort|" + state_.currentTownId, state_.world.day,
                        static_cast<unsigned>(hour + 500)));
                    if (!escortActive &&
                        std::uniform_real_distribution<double>(0.0, 1.0)(escortRng) < 0.08) {
                        escortActive = true;
                        escortFee = 100 + severity * 50;
                        message += " A caravan hires you as escort (" +
                            std::to_string(escortFee) + " gold if it passes safely).";
                    }
                    if (character().notoriety >= 40 &&
                        std::uniform_real_distribution<double>(0.0, 1.0)(escortRng) < 0.08) {
                        const auto* patrolProfile = data_.enemy("road_patrol");
                        if (patrolProfile) {
                            auto patrol = makeProfileEnemy(*patrolProfile, 2,
                                static_cast<unsigned>(systems::LootEngine::seedFor(
                                    "roadwait|patrol", state_.world.day,
                                    static_cast<unsigned>(hour)) & 0xffffffffull));
                            if (!state_.autoResolveFights) {
                                queuePendingBattle(patrol, "patrol",
                                    patrolProfile->lootTableId);
                                result.success = true;
                                result.message = message +
                                    " A patrol confronts you. Choose to fight yourself or auto-resolve.";
                                return result;
                            }
                            int patrolRounds = 0;
                            const bool patrolWon = runAutoBout(patrol, patrolRounds);
                            if (patrolWon) {
                                character().notoriety += 2;
                                awardLootPile(patrolProfile->lootTableId, patrol.name,
                                    patrolProfile->kind);
                                message += " A patrol recognizes the wanted road robber and attacks; you drive them off and take their gear.";
                            } else {
                                core::Injury injury;
                                injury.id = "patrol_injury";
                                injury.type = "patrol_injury";
                                injury.anatomyNode = "torso";
                                injury.severity = core::InjurySeverity::Minor;
                                injury.healingHoursRemaining = balance_.injury.minorHealingHours;
                                injury.totalHealingHours = balance_.injury.minorHealingHours;
                                injury.description = "Beaten by a road patrol.";
                                character().injuries.push_back(std::move(injury));
                                const int fine = std::max(0, character().goldCoins / 10);
                                if (fine > 0)
                                    core::pay(character(), {fine, core::Currency::Gold});
                                message += " A patrol recognizes you, beats you, and levies a fine.";
                            }
                            stoppedByEncounter = true;
                            break;
                        }
                    }
                }
                {
                    std::mt19937_64 ambientRng(systems::LootEngine::seedFor(
                        "roadwait|ambient|" + state_.currentTownId, state_.world.day,
                        static_cast<unsigned>(hour + 700)));
                    if (std::uniform_real_distribution<double>(0.0, 1.0)(ambientRng) < 0.08) {
                        const double what =
                            std::uniform_real_distribution<double>(0.0, 1.0)(ambientRng);
                        if (what < 0.3) {
                            character().needs.hunger =
                                std::max(0.0, character().needs.hunger - 10.0);
                            message += " A passing traveler shares food and road news.";
                        } else if (what < 0.55) {
                            if (const auto* tmpl = pickSiteTemplate("",
                                    townTierIndex(state_.currentTownId), false,
                                    static_cast<unsigned>(ambientRng() & 0xffffffffull))) {
                                std::string revealMessage;
                                if (revealSite(*tmpl, state_.currentLocationId,
                                        state_.currentTownId, revealMessage))
                                    message += " A traveler describes a hidden place nearby: " +
                                        tmpl->name + ".";
                            }
                        } else if (what < 0.75) {
                            message += " A farmer's cart gives you a lift partway along the road.";
                            advanceHours(0.5);
                        } else if (what < 0.9) {
                            const auto rationIt = items_.items().find("travel_ration");
                            if (rationIt != items_.items().end() &&
                                character().inventory.add(rationIt->second, 1))
                                message += " A peddler presses a travel ration into your hands.";
                            else
                                message += " A peddler passes by, hawking dry goods.";
                        } else {
                            character().needs.physicalFatigue =
                                std::min(100.0, character().needs.physicalFatigue + 8.0);
                            message += " You rest a while at a roadside shrine.";
                        }
                        continue;
                    }
                }
                double banditChance = pulseBandits ? severity * 0.12 : 0.06;
                if (banditSuppressed(state_.currentTownId)) banditChance *= 0.25;
                banditChance *= guardStaffingFactor(state_.currentTownId);
                double beastChance = pulseBeast ? severity * 0.10 : 0.03;
                if (weatherKindFor(state_.currentTownId) == "snow") beastChance *= 1.5;
                std::mt19937_64 rng(systems::LootEngine::seedFor(
                    "roadwait|" + state_.currentTownId, state_.world.day,
                    static_cast<unsigned>(hour + static_cast<long long>(state_.hoursIntoDay) * 10)));
                const double roll = std::uniform_real_distribution<double>(0.0, 1.0)(rng);
                const char* profileId = roll < banditChance ? "road_bandit" :
                    roll < banditChance + beastChance ? "wild_beast" : nullptr;
                if (!profileId) continue;
                const bool beast = std::string(profileId) == "wild_beast";
                const auto* profile = data_.enemy(profileId);
                if (!profile) break;
                if (hasMount() &&
                    std::uniform_real_distribution<double>(0.0, 1.0)(rng) < 0.3) {
                    message += " You wheel your mount away and escape pursuit.";
                    continue;
                }
                auto opponent = makeProfileEnemy(*profile, severity,
                    static_cast<unsigned>(systems::LootEngine::seedFor(
                        "roadwait|fight", state_.world.day,
                        static_cast<unsigned>(hour)) & 0xffffffffull));
                if (!state_.autoResolveFights) {
                    queuePendingBattle(opponent, beast ? "beast" : "bandit",
                        profile->lootTableId);
                    result.success = true;
                    result.message = "A fight begins with " + opponent.name +
                        ". Choose to fight yourself or auto-resolve.";
                    return result;
                }
                int rounds = 0;
                const bool won = runAutoBout(opponent, rounds);
                if (won) {
                    if (beast) {
                        character().fame += 1;
                        state_.townPulse[state_.currentTownId].pendingBeastBounties += 1;
                    } else {
                        character().fame += 2;
                        applyBanditSuppression(state_.currentTownId);
                    }
                    awardLootPile(profile->lootTableId, opponent.name, profile->kind);
                    message += beast
                        ? " A beast lunges from the verge and is driven off; its loot awaits."
                        : " Bandits jump you from the roadside and are driven off; their loot awaits.";
                    if (escortActive) {
                        core::credit(character(), {escortFee, core::Currency::Gold});
                        questEngine_.recordEscort(state_);
                        message += " The caravan pays your escort fee of " +
                            std::to_string(escortFee) + " gold.";
                        escortActive = false;
                    }
                } else {
                    core::Injury injury;
                    injury.id = "road_injury";
                    injury.type = "road_injury";
                    injury.anatomyNode = "torso";
                    injury.severity = core::InjurySeverity::Minor;
                    injury.healingHoursRemaining = balance_.injury.minorHealingHours;
                    injury.totalHealingHours = balance_.injury.minorHealingHours;
                    injury.description = beast ? "Mauled on the road." : "Beaten by road bandits.";
                    character().injuries.push_back(std::move(injury));
                    int goldLoss = 0;
                    if (!beast) {
                        goldLoss = std::max(0, character().goldCoins / 10);
                        if (goldLoss > 0)
                            core::pay(character(), {goldLoss, core::Currency::Gold});
                        character().notoriety += 1;
                    }
                    message += beast
                        ? " A beast mauls you before you scramble away."
                        : " Bandits beat you and take " + std::to_string(goldLoss) + " gold.";
                }
                stoppedByEncounter = true;
                break;
            }
            if (escortActive && !stoppedByEncounter) {
                core::credit(character(), {escortFee, core::Currency::Gold});
                questEngine_.recordEscort(state_);
                message += " The caravan pays your escort fee of " +
                    std::to_string(escortFee) + " gold.";
            }
            result.success = true;
            result.message = message;
            recordEvent(core::DomainEventType::World, result.message);
            return result;
        }
        case core::CommandType::RoadAmbush: {
            const auto* location = data_.location(state_.currentLocationId);
            if (!location || location->kind != "road") {
                result.message = "Ambushes need a road. Head to the road out of town first.";
                return result;
            }
            const std::string& target = command.targetId;
            const char* profileId = target == "traveler" ? "lone_traveler" :
                target == "merchant" ? "merchant_caravan" :
                target == "patrol" ? "road_patrol" : nullptr;
            if (!profileId) {
                result.message = "Ambush a traveler, a merchant caravan, or a patrol.";
                return result;
            }
            const auto* profile = data_.enemy(profileId);
            if (!profile) {
                result.message = "No such target passes this road.";
                return result;
            }
            advanceHours(1.0);
            const double fleeChance = target == "traveler" ? 0.35 :
                target == "merchant" ? 0.15 : 0.0;
            std::mt19937_64 rng(systems::LootEngine::seedFor(
                "ambush|" + target + "|" + state_.currentTownId, state_.world.day,
                static_cast<unsigned>(static_cast<long long>(state_.hoursIntoDay) * 10)));
            if (std::uniform_real_distribution<double>(0.0, 1.0)(rng) < fleeChance) {
                character().notoriety += 1;
                result.success = true;
                result.message = "Your ambush startles them; they flee into the fields. Word of a road robber spreads (+notoriety).";
                recordEvent(core::DomainEventType::World, result.message);
                return result;
            }
            const int tier = target == "patrol" ? 2 : target == "merchant" ? 1 : 0;
            auto opponent = makeProfileEnemy(*profile, tier,
                static_cast<unsigned>(systems::LootEngine::seedFor(
                    "ambush|fight|" + target, state_.world.day,
                    static_cast<unsigned>(static_cast<long long>(state_.hoursIntoDay)) &
                        0xffffffffull)));
            if (!state_.autoResolveFights) {
                queuePendingBattle(opponent, target, profile->lootTableId);
                result.success = true;
                result.message = "You close in on " + opponent.name +
                    ". Choose to fight yourself or auto-resolve.";
                return result;
            }
            int rounds = 0;
            const bool won = runAutoBout(opponent, rounds);
            if (won) {
                character().notoriety += target == "patrol" ? 3 : 2;
                character().fame = std::max(0, character().fame - 2);
                awardLootPile(profile->lootTableId, opponent.name, profile->kind);
                result.success = true;
                result.message = "You defeat the " + opponent.name + " after " +
                    std::to_string(rounds + 1) + " rounds. Their loot awaits (+notoriety).";
                if (target == "patrol") {
                    auto& pulse = state_.townPulse[state_.currentTownId];
                    if (pulse.activeEventKind != "bandits") {
                        pulse.activeEventKind = "bandits";
                        pulse.eventSeverity = 1;
                        pulse.eventExpiresDay = state_.world.day + 3;
                    } else {
                        pulse.eventSeverity = std::min(3, pulse.eventSeverity + 1);
                        pulse.eventExpiresDay =
                            std::max(pulse.eventExpiresDay, state_.world.day + 3);
                    }
                    result.message += " Patrols double their watch on these roads.";
                }
                recordEvent(core::DomainEventType::World, result.message);
                return result;
            }
            core::Injury injury;
            injury.id = "ambush_injury";
            injury.type = "ambush_injury";
            injury.anatomyNode = "torso";
            injury.severity = core::InjurySeverity::Minor;
            injury.healingHoursRemaining = balance_.injury.minorHealingHours;
            injury.totalHealingHours = balance_.injury.minorHealingHours;
            injury.description = "Hurt ambushing travelers on the road.";
            character().injuries.push_back(std::move(injury));
            character().notoriety += 1;
            int fine = 0;
            if (target == "patrol") {
                fine = std::max(0, character().goldCoins / 10);
                if (fine > 0) core::pay(character(), {fine, core::Currency::Gold});
            }
            result.message = "The " + opponent.name + " drives you off after " +
                std::to_string(rounds + 1) + " rounds." +
                (fine > 0 ? " A patrol fine of " + std::to_string(fine) + " gold is levied." : "");
            recordEvent(core::DomainEventType::World, result.message);
            return result;
        }
        case core::CommandType::ClaimBounty: {
            auto& pulse = state_.townPulse[state_.currentTownId];
            const std::string& kind = command.targetId;
            if (kind != "bandit" && kind != "beast") {
                result.message = "Claim bandit or beast bounties.";
                return result;
            }
            int& pending = kind == "bandit" ? pulse.pendingBanditBounties
                                            : pulse.pendingBeastBounties;
            if (pending <= 0) {
                result.message = "No unclaimed " + kind + " bounties at this hall.";
                return result;
            }
            const int amount = bountyAmount(state_.currentTownId, kind);
            if (amount <= 0) {
                result.message = "Bounties are suspended while the roads are quiet.";
                return result;
            }
            const int total = pending * amount;
            pending = 0;
            core::credit(character(), {total, core::Currency::Gold});
            character().fame += 1;
            result.success = true;
            result.message = "Claimed bounty: " + std::to_string(total) + " gold.";
            recordEvent(core::DomainEventType::World, result.message);
            return result;
        }
        case core::CommandType::LookForTarget: {
            const auto* location = data_.location(state_.currentLocationId);
            if (!location ||
                (location->kind != "forest" && location->kind != "fields" &&
                 location->kind != "cliffside" && location->kind != "peak" &&
                 location->kind != "spirit_spring" && location->kind != "riverbank")) {
                result.message = "There is nothing to hunt here. Head to a forest, clearing, cliffside, or peak.";
                return result;
            }
            if (const auto* animal = data_.animal(command.targetId)) {
                const bool habitatOk =
                    std::find(animal->habitats.begin(), animal->habitats.end(),
                        location->kind) != animal->habitats.end();
                if (!habitatOk || location->ambientQi < animal->minAmbient - 1.0e-9) {
                    result.message = "No " + animal->name + " signs here.";
                    return result;
                }
                const std::string huntKey = "lookfor:" + location->id + "|" +
                    animal->id + "@" + std::to_string(state_.world.day);
                const int huntAttempts = state_.nodeHarvests[huntKey];
                if (huntAttempts >= 3) {
                    result.message = "You have searched this ground enough today; signs are cold.";
                    return result;
                }
                state_.nodeHarvests[huntKey] = huntAttempts + 1;
                advanceHours(2.0);
                double huntChance = animal->huntChance;
                if (animal->id == "deer") {
                    const auto pulseIt = state_.townPulse.find(state_.currentTownId);
                    if (pulseIt != state_.townPulse.end() &&
                        pulseIt->second.deerSuppressedUntilDay > 0 &&
                        state_.world.day <= pulseIt->second.deerSuppressedUntilDay)
                        huntChance *= 0.2;
                }
                {
                    const long long dayOfYear = ((state_.world.day % 360) + 360) % 360;
                    const long long seasonIndex = dayOfYear / 90;
                    huntChance *= seasonIndex == 0 ? animal->seasonSpring :
                        seasonIndex == 1 ? animal->seasonSummer :
                        seasonIndex == 2 ? animal->seasonAutumn : animal->seasonWinter;
                    const auto preyPulseIt = state_.townPulse.find(state_.currentTownId);
                    if (preyPulseIt != state_.townPulse.end()) {
                        const auto preyIt =
                            preyPulseIt->second.preySuppressedUntilDay.find(animal->id);
                        if (preyIt != preyPulseIt->second.preySuppressedUntilDay.end() &&
                            preyIt->second > 0 && state_.world.day <= preyIt->second)
                            huntChance *= 0.2;
                    }
                }
                huntChance /= (1.0 + huntAttempts);
                huntChance += effectiveAttribute(character(), "divine_sense") * 0.004;
                if (hasSpyglass()) huntChance += 0.05;
                if ((location->kind == "cliffside" || location->kind == "peak") &&
                    [this] {
                        const auto slotIt =
                            character().inventory.equipmentSlots.find("tool_climbing");
                        if (slotIt == character().inventory.equipmentSlots.end()) return false;
                        const auto* stack = character().inventory.stackFor(slotIt->second);
                        return stack != nullptr && stack->durability > 0;
                    }())
                    huntChance += 0.1;
                huntChance = std::clamp(huntChance, 0.05, 0.9);
                std::mt19937_64 huntRng(systems::LootEngine::seedFor(
                    "hunt|" + location->id + "|" + animal->id, state_.world.day,
                    static_cast<unsigned>(huntAttempts + 1)));
                if (std::uniform_real_distribution<double>(0.0, 1.0)(huntRng) >= huntChance) {
                    result.success = true;
                    result.message = "You find " + animal->name +
                        " signs but lose the trail.";
                    recordEvent(core::DomainEventType::World, result.message);
                    return result;
                }
                if (std::uniform_real_distribution<double>(0.0, 1.0)(huntRng) <
                    animal->fleeChance) {
                    result.success = true;
                    result.message = "The " + animal->name + " bolts before you can strike.";
                    recordEvent(core::DomainEventType::World, result.message);
                    return result;
                }
                // Beast pacification (Phase H): calm creatures may simply
                // let you pass, leaving no loot but training the art.
                if (animal->aggression < 0.9 &&
                    rng_.chance(utilityEngine_.pacifyChance(character(), animal->tier))) {
                    utilityEngine_.award(character(), "charm", 2.0);
                    result.success = true;
                    result.message = "Your calm presence settles the " + animal->name +
                        "; it watches you pass without a fight.";
                    recordEvent(core::DomainEventType::World, result.message);
                    return result;
                }
                const auto* profile = data_.enemy(animal->profileId);
                if (!profile) {
                    result.message = "Nothing answers your search.";
                    return result;
                }
                const int packSize = std::uniform_int_distribution<int>(
                    animal->packMin, animal->packMax)(huntRng);
                const int tierWanted = animal->tier +
                    (location->ambientQi >= 2.0 ? 1 : 0);
                int kills = 0;
                bool lost = false;
                // World pack battles use the real multi-unit EncounterEngine
                // instead of chaining one 1v1 duel per animal.
                std::vector<systems::EncounterUnitInput> packUnits;
                for (int i = 0; i < packSize; ++i) {
                    auto opponent = makeProfileEnemy(*profile, tierWanted,
                        static_cast<unsigned>(systems::LootEngine::seedFor(
                            "hunt|fight|" + animal->id, state_.world.day,
                            static_cast<unsigned>(huntAttempts * 10 + i)) & 0xffffffffull));
                    const double aggressionScale = 0.7 + 0.6 * animal->aggression;
                    for (auto& [attrId, attr] : opponent.attributes) {
                        (void)attrId;
                        attr.value *= aggressionScale;
                    }
                    opponent.name = animal->name + " " +
                        std::string(1, static_cast<char>('A' + (i % 26)));
                    systems::EncounterUnitInput unit;
                    unit.character = std::move(opponent);
                    unit.archetype = profile->kind.empty() ? "beast" : profile->kind;
                    packUnits.push_back(std::move(unit));
                }
                const std::string packWeather = [&] {
                    const auto pulse = state_.townPulse.find(state_.currentTownId);
                    return pulse != state_.townPulse.end() && !pulse->second.weatherKind.empty()
                        ? pulse->second.weatherKind : std::string{"clear"};
                }();
                if (!state_.autoResolveFights && !packUnits.empty()) {
                    queuePendingBattle(packUnits.front().character, "pack", profile->lootTableId);
                    pendingBattle_.packRemaining = packSize;
                    pendingBattle_.enemyProfileId = profile->id;
                    pendingBattle_.severity = tierWanted;
                    configurePendingGroup(packUnits, packSize >= 3 ? "phalanx" : "skirmish",
                        "beast", "wilds", packWeather);
                    result.success = true;
                    result.message = "A pack of " + std::to_string(packSize) + " " +
                        animal->name + " closes in. Choose to fight yourself or auto-resolve.";
                    recordEvent(core::DomainEventType::World, result.message);
                    return result;
                }
                if (!packUnits.empty()) {
                    systems::EncounterSetup setup;
                    setup.archetype = "beast";
                    setup.terrain = "wilds";
                    setup.weather = packWeather;
                    setup.terrainModifier = systems::EncounterEngine::defaultTerrainModifier(
                        setup.terrain, setup.weather);
                    setup.playerFormation = "wedge";
                    setup.enemyFormation = packSize >= 3 ? "phalanx" : "skirmish";
                    setup.enemies = packUnits;
                    setup.seed = systems::LootEngine::seedFor(
                        "hunt|group|" + animal->id, state_.world.day,
                        static_cast<unsigned>(huntAttempts));
                    const auto outcome = resolveGroupEncounter(setup);
                    kills = outcome.enemiesDefeated;
                    if (outcome.playerWon || outcome.nonLethalYield) {
                        for (int i = 0; i < kills; ++i)
                            awardLootPile(profile->lootTableId, animal->name, profile->kind);
                        for (const auto& drop : outcome.signatureDrops)
                            if (items_.items().contains(drop))
                                addGatheredLoot(drop, 1, animal->name + " spoils");
                        if (butcheryTier() >= 0 &&
                            rng_.chance(0.25 + 0.1 * butcheryTier())) {
                            bool bonusAdded = false;
                            for (auto& entry : state_.pendingLoot.entries) {
                                if (!entry.isCurrency &&
                                    entry.itemId.find("meat") != std::string::npos) {
                                    entry.quantity += 1;
                                    bonusAdded = true;
                                    break;
                                }
                            }
                            if (!bonusAdded && kills > 0) {
                                if (const auto* lootTable =
                                        data_.lootTable(profile->lootTableId)) {
                                    for (const auto& roll : lootTable->rolls) {
                                        if (roll.itemId.find("meat") == std::string::npos) continue;
                                        core::LootEntry bonus;
                                        bonus.entryId = "lootbutcher" +
                                            std::to_string(rng_.rangeInt(0, 1000000));
                                        bonus.itemId = roll.itemId;
                                        bonus.quantity = 1;
                                        state_.pendingLoot.entries.push_back(std::move(bonus));
                                        break;
                                    }
                                }
                            }
                        }
                        if (animal->id == "deer")
                            state_.townPulse[state_.currentTownId].deerSuppressedUntilDay =
                                state_.world.day +
                                std::max(1, balance_.town.banditSuppressionDays);
                        {
                            static constexpr const char* preySpecies[] = {
                                "deer", "hare", "boar", "thunder_hare", "ironhide_boar",
                                "jade_pheasant", "spirit_stag"};
                            if (std::find(std::begin(preySpecies), std::end(preySpecies),
                                    animal->id) != std::end(preySpecies))
                                state_.townPulse[state_.currentTownId]
                                    .preySuppressedUntilDay[animal->id] =
                                    state_.world.day +
                                    std::max(1, balance_.town.banditSuppressionDays);
                        }
                    } else {
                        lost = true;
                    }
                }
                if (kills > 0 && (profile->kind == "beast" || profile->kind == "spirit_beast"))
                    character().fame += 1;
                if (lost) {
                    core::Injury injury;
                    injury.id = "hunt_injury";
                    injury.type = "hunt_injury";
                    injury.anatomyNode = "torso";
                    injury.severity = core::InjurySeverity::Minor;
                    injury.healingHoursRemaining = balance_.injury.minorHealingHours;
                    injury.totalHealingHours = balance_.injury.minorHealingHours;
                    injury.description = "Hurt hunting " + animal->name + "s.";
                    character().injuries.push_back(std::move(injury));
                    result.success = true;
                    result.message = "The " + animal->name + " drives you off" +
                        (kills > 0
                            ? " after you bring down " + std::to_string(kills) +
                                "; its loot awaits."
                            : ".");
                    recordEvent(core::DomainEventType::World, result.message);
                    return result;
                }
                result.success = true;
                result.message = animal->id == "deer"
                    ? "You bring down a deer; its loot awaits."
                    : "You bring down " + std::to_string(kills) + " " + animal->name +
                        (kills == 1 ? "" : "s") + "; its loot awaits.";
                recordEvent(core::DomainEventType::World, result.message);
                return result;
            }
            const std::string& kind = command.targetId;
            if (kind != "bandit" && kind != "beast" && kind != "deer") {
                result.message = "Look for bandits, beasts, or deer.";
                return result;
            }
            const std::string key = "lookfor:" + location->id + "|" + kind + "@" +
                std::to_string(state_.world.day);
            const int attempts = state_.nodeHarvests[key];
            if (attempts >= 3) {
                result.message = "You have searched this ground enough today; signs are cold.";
                return result;
            }
            state_.nodeHarvests[key] = attempts + 1;
            advanceHours(2.0);
            const auto pulseIt = state_.townPulse.find(state_.currentTownId);
            const bool pulseBandits = pulseIt != state_.townPulse.end() &&
                pulseIt->second.activeEventKind == "bandits";
            const bool pulseBeast = pulseIt != state_.townPulse.end() &&
                pulseIt->second.activeEventKind == "beast";
            double chance = kind == "deer" ? 0.55 : kind == "beast" ? 0.35 : 0.12;
            if (kind == "bandit") {
                if (pulseBandits) chance = 0.5;
                else if (location->kind == "forest" || location->kind == "cliffside")
                    chance = 0.18;
                if (banditSuppressed(state_.currentTownId)) chance *= 0.25;
                chance *= guardStaffingFactor(state_.currentTownId);
            } else if (kind == "beast" && pulseBeast) {
                chance = 0.55;
            }
            if (kind == "deer" && pulseIt != state_.townPulse.end() &&
                pulseIt->second.deerSuppressedUntilDay > 0 &&
                state_.world.day <= pulseIt->second.deerSuppressedUntilDay)
                chance *= 0.2;
            chance /= (1.0 + attempts);
            chance += effectiveAttribute(character(), "divine_sense") * 0.004;
            if (hasSpyglass()) chance += 0.05;
            chance = std::clamp(chance, 0.05, 0.9);
            std::mt19937_64 rng(systems::LootEngine::seedFor(
                "lookfor|" + location->id + "|" + kind, state_.world.day,
                static_cast<unsigned>(attempts + 1)));
            if (std::uniform_real_distribution<double>(0.0, 1.0)(rng) >= chance) {
                result.success = true;
                result.message = kind == "deer"
                    ? "You find tracks and droppings, but the herd has moved on."
                    : kind == "beast"
                        ? "You find scat and claw marks, but no beast shows itself."
                        : "You watch the trails for hours; no bandits appear.";
                recordEvent(core::DomainEventType::World, result.message);
                return result;
            }
            const char* profileId = kind == "deer" ? "deer" :
                kind == "beast" ? "wild_beast" : "road_bandit";
            const auto* profile = data_.enemy(profileId);
            if (!profile) {
                result.message = "Nothing answers your search.";
                return result;
            }
            const int severity = pulseIt != state_.townPulse.end()
                ? std::max(1, pulseIt->second.eventSeverity) : 1;
            auto opponent = makeProfileEnemy(*profile, severity,
                static_cast<unsigned>(systems::LootEngine::seedFor(
                    "lookfor|" + location->id + "|" + kind, state_.world.day,
                    static_cast<unsigned>(attempts + 7)) & 0xffffffffull));
            if (!state_.autoResolveFights) {
                queuePendingBattle(opponent, kind, profile->lootTableId);
                result.success = true;
                result.message = "A fight begins with " + opponent.name +
                    ". Choose to fight yourself or auto-resolve.";
                return result;
            }
            int rounds = 0;
            const bool won = runAutoBout(opponent, rounds);
            if (won) {
                if (kind == "bandit") {
                    character().fame += 2;
                    applyBanditSuppression(state_.currentTownId);
                } else if (kind == "beast") {
                    character().fame += 1;
                    state_.townPulse[state_.currentTownId].pendingBeastBounties += 1;
                } else if (kind == "deer") {
                    state_.townPulse[state_.currentTownId].deerSuppressedUntilDay =
                        state_.world.day + std::max(1, balance_.town.banditSuppressionDays);
                }
                awardLootPile(profile->lootTableId, opponent.name, profile->kind);
                result.success = true;
                result.message = kind == "deer"
                    ? "You bring down a deer after " + std::to_string(rounds + 1) + " rounds."
                    : "You defeat the " + opponent.name + " after " +
                        std::to_string(rounds + 1) + " rounds.";
                if (state_.pendingLoot.active) result.message += " Its loot awaits.";
                recordEvent(core::DomainEventType::World, result.message);
                return result;
            }
            if (kind == "deer") {
                result.success = true;
                result.message = "The deer bolts into the trees, unharmed. You lose it.";
                recordEvent(core::DomainEventType::World, result.message);
                return result;
            }
            core::Injury injury;
            injury.id = "lookfor_injury";
            injury.type = "lookfor_injury";
            injury.anatomyNode = "torso";
            injury.severity = core::InjurySeverity::Minor;
            injury.healingHoursRemaining = balance_.injury.minorHealingHours;
            injury.totalHealingHours = balance_.injury.minorHealingHours;
            injury.description = kind == "beast" ? "Mauled while hunting a beast."
                : "Beaten by bandits you sought out.";
            character().injuries.push_back(std::move(injury));
            int goldLoss = 0;
            if (kind == "bandit") {
                goldLoss = std::max(0, character().goldCoins / 10);
                if (goldLoss > 0) core::pay(character(), {goldLoss, core::Currency::Gold});
                character().notoriety += 1;
            }
            result.message = "The " + opponent.name + " drives you off after " +
                std::to_string(rounds + 1) + " rounds." +
                (goldLoss > 0 ? " " + std::to_string(goldLoss) + " gold is gone." : "");
            recordEvent(core::DomainEventType::World, result.message);
            return result;
        }
        case core::CommandType::DiscoverSiteBySearch: {
            const std::string locationId = state_.currentLocationId;
            const auto* location = data_.location(locationId);
            if (!location) {
                result.message = "Head out to a wild place around town and search there.";
                return result;
            }
            const std::string key = "site:" + locationId;
            const auto seen = state_.discoveryLastDay.find(key);
            if (seen != state_.discoveryLastDay.end() && seen->second >= state_.world.day) {
                result.message = "You have already searched this place today.";
                return result;
            }
            state_.discoveryLastDay[key] = state_.world.day;
            advanceHours(2.0);
            const double divineSense = effectiveAttribute(character(), "divine_sense");
            const int tierIndex = townTierIndex(location->townId);
            std::mt19937_64 rng(systems::LootEngine::seedFor("search|" + locationId,
                state_.world.day, 5));
            const double chance = std::clamp(
                0.30 + divineSense * 0.008 - tierIndex * 0.04, 0.05, 0.90);
            if (std::uniform_real_distribution<double>(0.0, 1.0)(rng) >= chance) {
                result.message = "You search " + location->name + " carefully and find no sign of anything hidden.";
                recordEvent(core::DomainEventType::World, result.message);
                return result;
            }
            const auto* tmpl = pickSiteTemplate(location->kind, tierIndex, false,
                static_cast<unsigned>(rng()));
            if (!tmpl) {
                result.message = "The wilds keep their secrets here.";
                return result;
            }
            std::string message;
            result.success = revealSite(*tmpl, locationId, location->townId, message);
            result.message = message;
            return result;
        }
        case core::CommandType::UseTreasureMap: {
            const auto* stack = character().inventory.stackFor(command.targetId);
            const auto defIt = items_.items().find(command.targetId);
            if (!stack || defIt == items_.items().end()) {
                result.message = "That map is not in your pack.";
                return result;
            }
            const bool ruinsOnly = command.targetId == "star_chart_map";
            const auto* location = data_.location(state_.currentLocationId);
            const std::string parentKind = location ? location->kind : "town";
            const std::string parentId = location ? location->id : state_.currentTownId;
            const std::string townId = location ? location->townId : state_.currentTownId;
            const auto* tmpl = pickSiteTemplate(parentKind, townTierIndex(townId),
                ruinsOnly, static_cast<unsigned>(systems::LootEngine::seedFor(
                    "map|" + command.targetId + "|" + parentId, state_.world.day, 11) &
                    0xffffffffull));
            if (!tmpl) {
                result.message = "The map marks a place that cannot be placed from here. Try in the wilds.";
                return result;
            }
            const long long window = tmpl->respawnDays > 0
                ? state_.world.day / tmpl->respawnDays : state_.world.day;
            const std::string instanceId = tmpl->id + "@" + parentId + "@" +
                std::to_string(window);
            const bool known = std::any_of(state_.discoveredSites.begin(),
                state_.discoveredSites.end(), [&instanceId](const core::DiscoveredSiteState& site) {
                    return site.instanceId == instanceId;
                });
            if (known) {
                result.message = "The map marks a place you already know.";
                return result;
            }
            if (!character().inventory.remove(command.targetId, 1, defIt->second.weight)) {
                result.message = "Could not use that map.";
                return result;
            }
            std::string message;
            result.success = revealSite(*tmpl, parentId, townId, message);
            result.message = message;
            return result;
        }
        case core::CommandType::EnterHiddenSite: {
            auto siteIt = std::find_if(state_.discoveredSites.begin(),
                state_.discoveredSites.end(),
                [&command](const core::DiscoveredSiteState& entry) {
                    return entry.instanceId == command.targetId;
                });
            if (siteIt == state_.discoveredSites.end()) {
                result.message = "That hidden place is not known to you.";
                return result;
            }
            auto* site = &*siteIt;
            if (site->townId != state_.currentTownId) {
                result.message = "Travel to that site's town first.";
                return result;
            }
            const auto* tmpl = data_.hiddenSite(site->templateId);
            if (site->clearedDay >= 0 && tmpl) {
                if (state_.world.day >= site->clearedDay + tmpl->respawnDays) {
                    site->clearedDay = -1;
                    const unsigned seed = static_cast<unsigned>(
                        systems::LootEngine::seedFor(site->instanceId, state_.world.day, 3) &
                        0xffffffffull);
                    generateSiteRooms(*site, *tmpl, seed);
                } else {
                    result.message = "Cleared ground. Whatever lived there will stir again around day " +
                        std::to_string(site->clearedDay + tmpl->respawnDays) + ".";
                    return result;
                }
            }
            state_.activeSiteId = site->instanceId;
            state_.activeRoomIndex = 0;
            result.success = true;
            result.message = "You enter the " + (tmpl ? tmpl->name : site->templateId) +
                (site->ancient ? ". Dust, silence, and old stone." : ". Something may still live here.");
            recordEvent(core::DomainEventType::World, result.message);
            return result;
        }
        case core::CommandType::SiteRoomAction: {
            auto siteIt = std::find_if(state_.discoveredSites.begin(),
                state_.discoveredSites.end(),
                [this](const core::DiscoveredSiteState& entry) {
                    return entry.instanceId == state_.activeSiteId;
                });
            if (siteIt == state_.discoveredSites.end() || state_.activeRoomIndex < 0 ||
                state_.activeRoomIndex >= static_cast<int>(siteIt->rooms.size())) {
                result.message = "You are not exploring a hidden site.";
                return result;
            }
            auto* site = &*siteIt;
            auto& room = site->rooms[static_cast<std::size_t>(state_.activeRoomIndex)];
            if (room.cleared) {
                result.message = "This chamber is already dealt with. Go deeper or retreat.";
                return result;
            }
            if (command.targetId == "read") {
                room.cleared = true;
                result.success = true;
                result.message = room.inscription.empty()
                    ? "Old marks, worn smooth." : room.inscription;
                recordEvent(core::DomainEventType::World, result.message);
                return result;
            }
            if (command.targetId == "rest") {
                room.cleared = true;
                bool spiritLit = false;
                if (const auto slotIt = character().inventory.equipmentSlots.find("tool_light");
                    slotIt != character().inventory.equipmentSlots.end()) {
                    if (const auto* stack = character().inventory.stackFor(slotIt->second))
                        spiritLit = stack->itemId == "spirit_lantern" && stack->durability > 0;
                }
                const double restored = cultivation_.restoreQi(character(),
                    spiritLit ? 9.0 : 6.0, false);
                advanceHours(spiritLit ? 3.0 : 2.0);
                result.success = true;
                result.message = "You rest at the shrine. Qi settles back by " +
                    std::to_string(static_cast<int>(restored)) + ".";
                recordEvent(core::DomainEventType::World, result.message);
                return result;
            }
            if (room.kind == "trap" && command.targetId == "open") {
                const double score = core::effectiveAttributeValue(character(), "dexterity") +
                    utilityEngine_.level(character(), "stealth") * 2.0;
                const double difficulty = 4.0 + (state_.activeRoomIndex + 1) * 3.0;
                room.cleared = true;
                advanceHours(1.0);
                if (score >= difficulty) {
                    utilityEngine_.award(character(), "stealth", 2.0);
                    result.success = true;
                    result.message = "You spot the tripwire and disarm the trap.";
                } else {
                    core::Injury injury;
                    injury.id = "site_trap";
                    injury.type = "site_trap";
                    injury.anatomyNode = "torso";
                    injury.severity = core::InjurySeverity::Minor;
                    injury.healingHoursRemaining = balance_.injury.minorHealingHours;
                    injury.totalHealingHours = balance_.injury.minorHealingHours;
                    injury.description = "Caught by a hidden mechanism.";
                    character().injuries.push_back(std::move(injury));
                    result.success = true;
                    result.message =
                        "A hidden mechanism bites you as you cross. You stagger through, hurt.";
                }
                recordEvent(core::DomainEventType::World, result.message);
                return result;
            }
            if (room.kind == "puzzle" && command.targetId == "open") {
                const double score = core::effectiveAttributeValue(character(), "insight") +
                    core::effectiveAttributeValue(character(), "divine_sense");
                const double difficulty = 8.0 + (state_.activeRoomIndex + 1) * 3.0;
                if (score < difficulty) {
                    result.message =
                        "The marks shift when you look away. More Insight is needed.";
                    return result;
                }
                room.cleared = true;
                advanceHours(1.0);
                awardLootPile(room.lootTableId, "Sealed cache", "chest", {}, room.lockLevel,
                    room.lockLevel);
                result.success = true;
                result.message = state_.pendingLoot.active
                    ? "You trace the pattern and the seal opens. Loot awaits."
                    : "You trace the pattern and the seal opens on an empty cache.";
                recordEvent(core::DomainEventType::World, result.message);
                return result;
            }
            // Locked chests (Phase H doors): force, blast, or slip silently.
            bool doorBlastSinged = false;
            bool doorOpened = false;
            if (room.kind == "chest" && room.lockLevel > 0 &&
                (command.targetId == "force" || command.targetId == "blast" ||
                 command.targetId == "silent")) {
                const int requirement = 4 + room.lockLevel * 4;
                bool opened = false;
                if (command.targetId == "force") {
                    opened = core::effectiveAttributeValue(character(), "strength") >=
                        requirement;
                    if (!opened)
                        result.message = "The lock holds; stronger arms are needed.";
                } else if (command.targetId == "blast") {
                    const double qiCost = 15.0 * room.lockLevel;
                    if (character().cultivation.currentQi >= qiCost) {
                        character().cultivation.currentQi -= qiCost;
                        opened = true;
                        doorBlastSinged = true;
                    } else {
                        result.message = "Not enough Qi to blast the lock.";
                    }
                } else {
                    const double score = core::effectiveAttributeValue(character(), "dexterity") +
                        utilityEngine_.level(character(), "lock_breaking") * 2.0 +
                        utilityEngine_.level(character(), "stealth");
                    const bool senses = needsEngine_.spendDivineSense(character(),
                        2.0 * room.lockLevel);
                    opened = senses && score >= requirement + 2.0;
                    if (!senses)
                        result.message = "Your senses are too dulled to feel the lock.";
                    else if (!opened)
                        result.message = "The lock defeats your fingers.";
                    else
                        utilityEngine_.award(character(), "lock_breaking", 3.0);
                }
                if (!opened) {
                    recordEvent(core::DomainEventType::World, result.message);
                    return result;
                }
                room.lockLevel = 0;
                doorOpened = true;
                // Fall through to opening the now-unlocked chest below.
            }
            if (command.targetId == "open" && room.kind == "chest" && room.lockLevel > 0) {
                result.message = "The chest is locked (level " +
                    std::to_string(room.lockLevel) +
                    "). Force it, blast it with Qi, or slip it silently.";
                recordEvent(core::DomainEventType::World, result.message);
                return result;
            }
            if (command.targetId == "open" || doorOpened) {
                awardLootPile(room.lootTableId, "Hidden chest", "chest", {}, room.lockLevel,
                    room.lockLevel);
                if (doorBlastSinged && state_.pendingLoot.active) {
                    for (auto& entry : state_.pendingLoot.entries)
                        entry.quantity = std::max(1, entry.quantity / 2);
                }
                room.cleared = true;
                result.success = true;
                result.message = state_.pendingLoot.active
                    ? "You open the chest. Its loot awaits."
                    : "The chest is empty.";
                if (state_.activeRoomIndex >= 2 && !hasLight() && state_.pendingLoot.active) {
                    for (auto& entry : state_.pendingLoot.entries)
                        if (entry.isCurrency)
                            entry.quantity = std::max(1, entry.quantity / 2);
                    result.message += " In the dark, much of the coin slips away unnoticed.";
                }
                recordEvent(core::DomainEventType::World, result.message);
                return result;
            }
            if (command.targetId != "fight") {
                result.message = "Unknown site action.";
                return result;
            }
            const auto* profile = data_.enemy(room.enemyProfileId);
            if (!profile) {
                result.message = "Nothing is here to fight.";
                return result;
            }
            const int tier = townTierIndex(site->townId) + state_.activeRoomIndex / 2;
            auto opponent = makeProfileEnemy(*profile, tier,
                static_cast<unsigned>(systems::LootEngine::seedFor(
                    site->instanceId + "|room", state_.world.day,
                    static_cast<unsigned>(state_.activeRoomIndex)) & 0xffffffffull));
            const bool darkPenalty = state_.activeRoomIndex >= 2 && !hasLight();
            if (darkPenalty) {
                for (auto& [attrId, attr] : opponent.attributes) {
                    (void)attrId;
                    attr.value *= 1.25;
                }
            }
            if (!state_.autoResolveFights) {
                queuePendingBattle(opponent, "site", profile->lootTableId);
                pendingBattle_.siteId = site->instanceId;
                pendingBattle_.roomIndex = state_.activeRoomIndex;
                pendingBattle_.darkPenalty = darkPenalty;
                result.success = true;
                result.message = "A guardian bars the way. Choose to fight yourself or auto-resolve.";
                return result;
            }
            int rounds = 0;
            const bool won = runAutoBout(opponent, rounds);
            advanceHours(1.0);
            if (!won) {
                core::Injury injury;
                injury.id = "site_bout";
                injury.type = "site_bout";
                injury.anatomyNode = "torso";
                injury.severity = core::InjurySeverity::Minor;
                injury.healingHoursRemaining = balance_.injury.minorHealingHours;
                injury.totalHealingHours = balance_.injury.minorHealingHours;
                injury.description = "Hurt clearing a hidden site.";
                character().injuries.push_back(std::move(injury));
                state_.activeSiteId.clear();
                result.message = "Driven back by " + opponent.name + " after " +
                    std::to_string(rounds + 1) + " rounds. You retreat, wounded." +
                    (darkPenalty ? " Fighting blind in the dark made it harder." : "");
                recordEvent(core::DomainEventType::World, result.message);
                return result;
            }
            room.cleared = true;
            const std::string lootTable = room.kind == "guardian" && !room.lootTableId.empty()
                ? room.lootTableId : profile->lootTableId;
            awardLootPile(lootTable, opponent.name, profile->kind);
            result.success = true;
            result.message = "Defeated " + opponent.name + " in " +
                std::to_string(rounds + 1) + " rounds." +
                (darkPenalty ? " Fighting blind in the dark made it harder." : "");
            if (state_.pendingLoot.active) result.message += " Its loot awaits.";
            if (room.kind == "guardian") {
                character().fame += 2;
                site->clearedDay = state_.world.day;
                questEngine_.recordSiteClear(state_, site->templateId);
                result.message += " The site is cleared.";
            }
            recordEvent(core::DomainEventType::World, result.message);
            return result;
        }
        case core::CommandType::SiteDeeper: {
            auto siteIt = std::find_if(state_.discoveredSites.begin(),
                state_.discoveredSites.end(),
                [this](const core::DiscoveredSiteState& entry) {
                    return entry.instanceId == state_.activeSiteId;
                });
            if (siteIt == state_.discoveredSites.end()) {
                result.message = "You are not exploring a hidden site.";
                return result;
            }
            auto* site = &*siteIt;
            if (state_.activeRoomIndex >= static_cast<int>(site->rooms.size()) - 1) {
                result.message = "There is no deeper.";
                return result;
            }
            if (!site->rooms[static_cast<std::size_t>(state_.activeRoomIndex)].cleared) {
                result.message = "Deal with this chamber first.";
                return result;
            }
            ++state_.activeRoomIndex;
            result.success = true;
            result.message = "You press deeper (chamber " +
                std::to_string(state_.activeRoomIndex + 1) + " of " +
                std::to_string(site->rooms.size()) + ").";
            recordEvent(core::DomainEventType::World, result.message);
            return result;
        }
        case core::CommandType::RetreatSite: {
            if (state_.activeSiteId.empty()) {
                result.message = "You are not exploring a hidden site.";
                return result;
            }
            state_.activeSiteId.clear();
            state_.activeRoomIndex = 0;
            result.success = true;
            result.message = "You withdraw from the site with what you carry.";
            recordEvent(core::DomainEventType::World, result.message);
            return result;
        }
        case core::CommandType::TakeLoot: {
            const int quantity = command.amount > 0.0
                ? static_cast<int>(command.amount) : -1;
            result.success = takeLootEntry(command.targetId, quantity, result.message);
            if (result.success) recordEvent(core::DomainEventType::Item, result.message);
            return result;
        }
        case core::CommandType::TakeAllLoot: {
            if (!state_.pendingLoot.active) {
                result.message = "There is no loot to take.";
                return result;
            }
            std::vector<std::string> ids;
            for (const auto& entry : state_.pendingLoot.entries) ids.push_back(entry.entryId);
            int taken = 0;
            std::string ignored;
            for (const auto& id : ids)
                if (takeLootEntry(id, -1, ignored)) ++taken;
            result.success = taken > 0;
            result.message = state_.pendingLoot.active
                ? "Took what fits; " + std::to_string(state_.pendingLoot.entries.size()) +
                    " loot entr(ies) remain (pack too heavy?)."
                : "Took all the loot (" + std::to_string(taken) + " entr(ies)).";
            if (result.success) recordEvent(core::DomainEventType::Item, result.message);
            return result;
        }
        case core::CommandType::LeaveLoot: {
            if (!state_.pendingLoot.active) {
                result.message = "There is no loot here.";
                return result;
            }
            const std::string source = state_.pendingLoot.sourceName;
            state_.pendingLoot = {};
            result.success = true;
            result.message = "Left the " + source + " loot behind.";
            recordEvent(core::DomainEventType::Item, result.message);
            return result;
        }
        case core::CommandType::MoveToLoot: {
            auto* stack = character().inventory.stackFor(command.targetId);
            if (!stack) {
                result.message = "That item is not in the pack.";
                return result;
            }
            const auto defIt = items_.items().find(stack->itemId);
            if (defIt == items_.items().end()) {
                result.message = "Unknown item.";
                return result;
            }
            const core::ItemDefinition& definition = defIt->second;
            const bool droppingCoins = definition.id == core::GoldCoinItemId;
            core::LootEntry entry;
            if (!droppingCoins) entry.itemId = stack->itemId;
            if (droppingCoins) {
                const int quantity = command.amount > 0.0
                    ? std::min(static_cast<int>(command.amount), stack->quantity) : 1;
                if (!character().inventory.remove(stack->itemId, quantity, definition.weight)) {
                    result.message = "Could not set that down.";
                    return result;
                }
                entry.quantity = quantity;
                entry.currency = core::Currency::Gold;
                entry.isCurrency = true;
            } else if (!stack->instanceId.empty()) {
                entry.instanceId = stack->instanceId;
                entry.durability = stack->durability;
                entry.quantity = 1;
                if (!character().inventory.removeInstance(stack->instanceId, stack->itemId,
                        definition.weight)) {
                    result.message = "Could not set that down.";
                    return result;
                }
            } else {
                const int quantity = command.amount > 0.0
                    ? std::min(static_cast<int>(command.amount), stack->quantity) : 1;
                if (!character().inventory.remove(stack->itemId, quantity, definition.weight)) {
                    result.message = "Could not set that down.";
                    return result;
                }
                entry.quantity = quantity;
            }
            if (!state_.pendingLoot.active) {
                state_.pendingLoot.active = true;
                state_.pendingLoot.sourceName = "the ground";
                state_.pendingLoot.sourceKind = "dropped";
                state_.pendingLoot.townId = state_.currentTownId;
                state_.pendingLoot.expiresDay = state_.world.day + 2;
            }
            entry.entryId = "lootdrop" + std::to_string(lootSaltCounter_++);
            state_.pendingLoot.entries.push_back(std::move(entry));
            result.success = true;
            result.message = droppingCoins
                ? "Set " + std::to_string(entry.quantity) + " gold down with the loot."
                : "Set " + definition.name + " down with the loot.";
            recordEvent(core::DomainEventType::Item, result.message);
            return result;
        }
        case core::CommandType::BuyItem: {
            std::string message;
            const int quantity = std::max(1, static_cast<int>(command.amount));
            result.success = townEngine_.buy(state_, command.locationId, command.buildingId,
                command.targetId, quantity, message);
            result.message = message;
            if (result.success) {
                if (const auto* material = data_.crafting().material(command.targetId))
                    craftingKnowledge_.encounterMaterial(state_.crafting.knowledge, *material,
                        effectiveAttribute(character(), "divine_sense"));
                recordEvent(core::DomainEventType::Item, message);
            }
            return result;
        }
        case core::CommandType::SellItem: {
            std::string message;
            const int quantity = std::max(1, static_cast<int>(command.amount));
            bool stolen = false;
            for (const auto& stack : character().inventory.stacks)
                if (stack.itemId == command.targetId && stack.stolen) stolen = true;
            if (stolen) {
                bool fence = false;
                if (!command.buildingId.empty()) {
                    if (const auto* town = townEngine_.town(state_.currentTownId))
                        for (const auto& building : town->buildings)
                            if (building.id == command.buildingId)
                                fence = building.serviceType == "market";
                }
                if (!fence) {
                    result.message =
                        "The merchant eyes the goods and refuses: these were stolen. "
                        "A market fence may take them.";
                    return result;
                }
            }
            if (!command.buildingId.empty()) {
                result.success = townEngine_.sell(state_, state_.currentTownId,
                    command.buildingId, command.targetId, quantity, message);
            } else {
                result.success = townEngine_.sell(character(), command.targetId, quantity, message);
            }
            result.message = message;
            if (result.success) recordEvent(core::DomainEventType::Item, message);
            return result;
        }
        case core::CommandType::TavernMeal: {
            std::string message;
            result.success = townEngine_.buyMeal(state_, command.locationId, command.buildingId,
                message);
            result.message = message;
            if (result.success) recordEvent(core::DomainEventType::Food, message);
            return result;
        }
        case core::CommandType::TavernLodge: {
            if (state_.activity.active) {
                result.message = "Stop the current activity before renting a room.";
                return result;
            }
            std::string message;
            const int hours = command.amount > 0.0 ? static_cast<int>(command.amount) : 8;
            if (!townEngine_.buyLodging(state_, command.locationId, command.buildingId, hours, message)) {
                result.message = message;
                return result;
            }
            std::string activityError;
            if (!activityEngine_.start(state_.activity, character(), core::ActivityKind::Sleep,
                std::string{}, hours, activityError)) {
                result.message = message + " " + activityError;
                return result;
            }
            state_.activity.sleepRecoveryMultiplier = 1.0;
            result.success = true;
            result.message = message + " Sleep activity started.";
            recordEvent(core::DomainEventType::World, result.message);
            return result;
        }
        case core::CommandType::ExchangeGoldForSpiritStones: {
            std::string message;
            const int stones = std::max(0, static_cast<int>(std::lround(command.amount)));
            result.success = townEngine_.buySpiritStones(state_, command.locationId.empty()
                ? state_.currentTownId : command.locationId, stones, message);
            result.message = message;
            if (result.success) recordEvent(core::DomainEventType::World, message);
            return result;
        }
        case core::CommandType::ExchangeSpiritStonesForGold: {
            std::string message;
            const int stones = std::max(0, static_cast<int>(std::lround(command.amount)));
            result.success = townEngine_.sellSpiritStones(state_, command.locationId.empty()
                ? state_.currentTownId : command.locationId, stones, message);
            result.message = message;
            if (result.success) recordEvent(core::DomainEventType::World, message);
            return result;
        }
        case core::CommandType::TendHive: {
            if (state_.currentLocationId != command.targetId) {
                result.message = "Travel to the hive first.";
                return result;
            }
            const auto* location = data_.location(command.targetId);
            const bool hasHive = location && std::any_of(location->resources.begin(),
                location->resources.end(),
                [](const registry::ResourceNodeDefinition& entry) { return entry.hive; });
            if (!hasHive) {
                result.message = "There is no hive here to tend.";
                return result;
            }
            const auto last = state_.hiveLastTendDay.find(command.targetId);
            if (last != state_.hiveLastTendDay.end() && last->second >= state_.world.day) {
                result.message = "The bees were tended today already.";
                return result;
            }
            int& level = state_.hiveLevels[command.targetId];
            if (level <= 0) level = 1;
            if (level >= 5) {
                result.message = "The hive is already thriving.";
                return result;
            }
            ++level;
            state_.hiveLastTendDay[command.targetId] = state_.world.day;
            result.success = true;
            result.message = "You tend the hive; it grows to level " + std::to_string(level) + ".";
            recordEvent(core::DomainEventType::World, result.message);
            return result;
        }
        case core::CommandType::FarmAction: {
            if (state_.activity.active) {
                result.message = "Stop the current activity before working the farm.";
                return result;
            }
            if (state_.transit.active) {
                result.message = "You are on the road; work the farm after arriving.";
                return result;
            }
            const std::string targetId = farmCommandTargetId(command);
            std::string farmError;
            if (!canWorkFarm(targetId, &farmError)) {
                result.message = farmError;
                return result;
            }
            core::Command farmCommand = command;
            farmCommand.buildingId = targetId;
            auto& farmState = ensureFarm(targetId);
            const auto preview = previewFarmAction(farmCommand);
            if (!preview.valid) {
                result.message = preview.error;
                return result;
            }
            const auto* town = farmTargetTown(targetId);
            const double ambientQi = town != nullptr ? town->ambientQi : 0.0;
            const auto worked = farmSystem_.apply(farmState, targetId,
                character(), command.farmAction, command.farmCellIndices,
                command.targetId, state_.world.day, ambientQi,
                physicalLaborSpeed());
            if (!worked.success) {
                result.message = worked.message;
                return result;
            }
            // Owned-land harvests go straight into that property's storage
            // (respecting capacity); overflow and town farm yields use the
            // existing pending-loot flow.
            const bool ownedFarm = data_.property(targetId) != nullptr &&
                state_.ownedProperties.contains(targetId);
            int storedHarvest = 0;
            int overflowHarvest = 0;
            if (ownedFarm && !worked.loot.empty()) {
                auto& storage = state_.propertyStorage[targetId];
                const int capacity = propertyStorageCapacity(targetId);
                int storedUnits = 0;
                for (const auto& entry : storage) storedUnits += entry.quantity;
                for (const auto& loot : worked.loot) {
                    if (loot.quantity <= 0 || loot.itemId.empty()) continue;
                    const auto itemIt = items_.items().find(loot.itemId);
                    if (itemIt == items_.items().end()) {
                        addGatheredLoot(loot.itemId, loot.quantity, "Farm harvest");
                        overflowHarvest += loot.quantity;
                        continue;
                    }
                    int room = capacity > 0
                        ? std::max(0, capacity - storedUnits)
                        : loot.quantity;
                    int place = std::min(loot.quantity, room);
                    if (place > 0) {
                        auto existing = std::find_if(storage.begin(), storage.end(),
                            [&loot](const core::InventoryStack& entry) {
                                return entry.itemId == loot.itemId &&
                                    entry.instanceId.empty();
                            });
                        if (existing != storage.end()) {
                            existing->quantity += place;
                            if (existing->storedDay < 0)
                                existing->storedDay = state_.world.day;
                            else
                                existing->storedDay = std::min(existing->storedDay,
                                    state_.world.day);
                        } else {
                            core::InventoryStack stack;
                            stack.itemId = loot.itemId;
                            stack.quantity = place;
                            stack.storedDay = state_.world.day;
                            storage.push_back(std::move(stack));
                        }
                        storedUnits += place;
                        storedHarvest += place;
                    }
                    const int overflow = loot.quantity - place;
                    if (overflow > 0) {
                        addGatheredLoot(loot.itemId, overflow, "Farm harvest");
                        overflowHarvest += overflow;
                    }
                }
            } else {
                for (const auto& loot : worked.loot)
                    addGatheredLoot(loot.itemId, loot.quantity, "Farm harvest");
            }
            advanceHours(std::max(balance_.farm.minimumActionHours, preview.hours));
            result.success = true;
            result.message = worked.message;
            if (storedHarvest > 0)
                result.message += " Stored " + std::to_string(storedHarvest) +
                    " harvest item(s) at the property.";
            if (overflowHarvest > 0)
                result.message += " " + std::to_string(overflowHarvest) +
                    " overflow item(s) await in the loot pile.";
            recordEvent(core::DomainEventType::World, result.message);
            return result;
        }
        case core::CommandType::TurnBackTransit: {
            if (!state_.transit.active) {
                result.message = "You are not on a journey.";
                return result;
            }
            if (state_.transit.traveledMinutes <= 0) {
                result.message = "You just set out; there is nowhere to turn back to.";
                return result;
            }
            auto& transit = state_.transit;
            std::swap(transit.fromId, transit.toId);
            std::swap(transit.fromKind, transit.toKind);
            transit.totalMinutes = std::max(1, transit.traveledMinutes);
            transit.traveledMinutes = 0;
            transit.routeStartMinutes = 0;
            transit.cumulativeMinutes = 0;
            transit.finalTownId = transit.toKind == "town" ? transit.toId : std::string{};
            result.success = true;
            result.message = "You turn back toward " + transit.toId + ".";
            recordEvent(core::DomainEventType::World, result.message);
            return result;
        }
        case core::CommandType::CampTransit: {
            if (!state_.transit.active) {
                result.message = "You are not on a journey to camp through.";
                return result;
            }
            if (state_.activity.active) {
                result.message = "Stop the current activity before camping.";
                return result;
            }
            std::string error;
            const bool properCamp =
                character().inventory.stackFor("bedroll") != nullptr;
            if (!activityEngine_.start(state_.activity, character(),
                    core::ActivityKind::Sleep, std::string{},
                    static_cast<int>(balance_.needs.forcedSleepHours), error)) {
                result.message = error;
                return result;
            }
            state_.activity.sleepRecoveryMultiplier = properCamp
                ? 2.0 / 3.0 : balance_.needs.outdoorSleepRecoveryMultiplier;
            result.success = true;
            result.message = properCamp
                ? "You make a proper camp with your bedroll."
                : "You make rough camp on the roadside.";
            recordEvent(core::DomainEventType::World, result.message);
            return result;
        }
        case core::CommandType::ForageTransit: {
            if (!state_.transit.active) {
                result.message = "You are not in the wilderness to forage.";
                return result;
            }
            if (state_.activity.active) {
                result.message = "Stop the current activity before foraging.";
                return result;
            }
            const registry::LocationDefinition* forageSource = nullptr;
            for (const auto& location : data_.locations()) {
                if (location.townId == state_.transit.townId &&
                    !location.resources.empty()) {
                    forageSource = &location;
                    break;
                }
            }
            if (forageSource == nullptr) {
                result.message = "Nothing grows here to forage.";
                return result;
            }
            std::string error;
            const std::string target = forageSource->id + "|" +
                forageSource->resources.front().itemId;
            if (!activityEngine_.start(state_.activity, character(),
                    core::ActivityKind::Gather, target, 1, error)) {
                result.message = error;
                return result;
            }
            result.success = true;
            result.message = "You forage the roadside.";
            recordEvent(core::DomainEventType::World, result.message);
            return result;
        }
        case core::CommandType::TravelToLocation: {
            if (state_.activity.active) {
                result.message = "Stop the current activity before traveling.";
                return result;
            }
            if (state_.transit.active) {
                result.message = "You are already on the road. Arrive, turn back, or camp here.";
                return result;
            }
            if (!townSpace().currentBuildingId.empty()) {
                result.message = "Leave the building before setting out for the wilds.";
                return result;
            }
            const auto* location = data_.location(command.targetId);
            if (!location || location->townId != state_.currentTownId) {
                result.message = "That location is not around this town.";
                return result;
            }
            if (state_.currentLocationId == location->id) {
                result.message = "You are already there.";
                return result;
            }
            discardLootOnTravel();
            const auto* previousLocation = state_.currentLocationId.empty()
                ? nullptr : data_.location(state_.currentLocationId);
            const TravelQuote quote = quoteTravelToLocation(location->id);
            if (quote.usesMovementArt && quote.divineSenseCost > 0.0)
                needsEngine_.spendDivineSense(character(), quote.divineSenseCost);
            // Walking out of town means leaving any interior behind.
            {
                auto& space = systems::TownMapEngine::space(state_, state_.currentTownId);
                space.currentBuildingId.clear();
                space.currentRoomId.clear();
                space.trespass = false;
                space.trespassBuildingId.clear();
                space.hidden = false;
            }
            state_.currentLocationId = location->id;
            state_.inLocalArea = false;
            clearWildernessReveal();
            state_.localAreaLayer = "surface";
            const int cumulativeMinutes = location->travelMinutes > 0
                ? location->travelMinutes : std::max(0, location->travelHours) * 60;
            const int effectiveMinutes = quote.effectiveMinutes;
            const double moveFactor = quote.movementMultiplier;
            if (effectiveMinutes > balance_.world.instantTravelMaxMinutes) {
                startTransit(previousLocation != nullptr ? previousLocation->id
                             : state_.currentTownId,
                             previousLocation != nullptr ? previousLocation->kind
                                                         : std::string{"town"},
                             location->id, location->kind, state_.currentTownId, "",
                             effectiveMinutes);
                state_.currentLocationId.clear();
                state_.inLocalArea = false;
                state_.localAreaLayer = "surface";
                result.success = true;
                result.message = "Setting out for " + location->name + " (" +
                    formatDurationMinutes(effectiveMinutes) + " on foot).";
                return result;
            }
            traveling_ = true;
            advanceHours(effectiveMinutes / 60.0, true, HazardTickMode::Suppressed);
            // Sustained movement training: the best usable movement art
            // gains mastery from the journey itself.
            if (moveFactor < 1.0) {
                std::string bestArt;
                double bestFactor = 1.0;
                for (const auto& skillId : character().learnedCombatSkills) {
                    const auto resolved =
                        techniqueProgression_.resolveTechnique(character(), skillId);
                    if (!resolved || resolved->travelSpeedFactor >= 1.0) continue;
                    if (!techniqueProgression_.skillAvailability(character(), *resolved).usable)
                        continue;
                    if (resolved->travelSpeedFactor < bestFactor) {
                        bestFactor = resolved->travelSpeedFactor;
                        bestArt = resolved->id;
                    }
                }
                if (!bestArt.empty()) techniqueProgression_.awardUse(character(), bestArt);
            }
            if (std::find(state_.visitedLocationIds.begin(),
                    state_.visitedLocationIds.end(), location->id) ==
                state_.visitedLocationIds.end())
                state_.visitedLocationIds.push_back(location->id);
            {
                // Keep the regional cursor on this location's cell so atlas
                // navigation (WalkWorld) starts from the right ground.
                const auto& region = worldRegion();
                for (const auto& cell : region.cells)
                    if (cell.locationId == location->id) {
                        state_.worldGridX = cell.x;
                        state_.worldGridY = cell.y;
                        break;
                    }
            }
            if (location->kind == "waystation" && !location->routeToTownId.empty()) {
                state_.roadSegmentFromTown = location->townId;
                state_.roadSegmentToTown = location->routeToTownId;
                state_.roadSegmentTraveledMinutes = cumulativeMinutes;
            } else {
                state_.roadSegmentFromTown.clear();
                state_.roadSegmentToTown.clear();
                state_.roadSegmentTraveledMinutes = 0;
            }
            result.success = true;
            result.message = "Traveled to " + location->name + ".";
            recordEvent(core::DomainEventType::World, result.message);
            if (const std::string encounter =
                    resolveTravelEncounter(state_.currentTownId, 0.7);
                !encounter.empty())
                result.message += " " + encounter;
            result.message += maybeRevealSiteByLuck(location->id);
            traveling_ = false;
            return result;
        }
        case core::CommandType::UseTeleportFormation: {
            if (state_.activity.active) {
                result.message = "Stop the current activity before using the formation.";
                return result;
            }
            if (!state_.currentLocationId.empty() ||
                !townSpace().currentBuildingId.empty()) {
                result.message = "Return to the town streets before using the formation.";
                return result;
            }
            const auto* origin = townEngine_.town(state_.currentTownId);
            const auto* destination = townEngine_.town(command.locationId);
            if (!origin || !destination || !origin->hasFormation ||
                !destination->hasFormation) {
                result.message = "No teleport formation links those towns.";
                return result;
            }
            if (state_.currentTownId == command.locationId) {
                result.message = "You are already there.";
                return result;
            }
            const int routeHours = [&] {
                const auto found = origin->travelHours.find(command.locationId);
                return found == origin->travelHours.end() ? 24 * 30 : found->second;
            }();
            const double basePrice = balance_.town.teleportPricePerDay *
                std::max(1.0, routeHours / 24.0);
            // Access routes: held token (free, consumed), organization member
            // slot (discounted), or the premium public pad.
            const std::string tokenId = "teleport_token_" + command.locationId;
            bool memberSlot = false;
            for (const auto& membership : character().society.memberships) {
                const registry::OrganizationDefinition* org = nullptr;
                for (const auto& candidate : data_.organizations())
                    if (candidate.id == membership.organizationId) org = &candidate;
                if (org == nullptr) continue;
                for (std::size_t rankIndex = 0; rankIndex < org->ranks.size(); ++rankIndex) {
                    if (org->ranks[rankIndex].id == membership.rankId && rankIndex >= 1)
                        memberSlot = true;
                }
            }
            const auto tokenIt = items_.items().find(tokenId);
            const bool hasToken = tokenIt != items_.items().end() &&
                character().inventory.stackFor(tokenId) != nullptr;
            if (hasToken) {
                if (!character().inventory.remove(tokenId, 1, tokenIt->second.weight)) {
                    result.message = "The token slips from your grasp.";
                    return result;
                }
                result.message = "The formation drinks the token and flares.";
            } else {
                const double factor = memberSlot
                    ? balance_.town.teleportMemberFactor
                    : balance_.town.teleportPremiumFactor;
                const int price = std::max(1, static_cast<int>(std::ceil(basePrice * factor)));
                if (!core::pay(character(), {price, core::Currency::SpiritStones})) {
                    result.message = "The formation demands " + std::to_string(price) +
                        " spirit stones (member slot unavailable or unaffordable).";
                    return result;
                }
                result.message = std::string("The formation flares for ") +
                    std::to_string(price) + " spirit stones" +
                    (memberSlot ? " (member slot)." : " (public premium pad).");
            }
            discardLootOnTravel();
            state_.roadSegmentFromTown.clear();
            state_.roadSegmentToTown.clear();
            state_.roadSegmentTraveledMinutes = 0;
            state_.currentTownId = command.locationId;
            enterTownRegion(state_.currentTownId);
            state_.currentLocationId.clear();
            advanceHours(0.25);
            updateNpcLocations();
            state_.checkpoint = {true, character(), state_.crafting};
            result.success = true;
            result.message += " You arrive in " + destination->name + ".";
            recordEvent(core::DomainEventType::World, result.message);
            questEngine_.recordTravel(state_, state_.currentTownId);
            return result;
        }
        case core::CommandType::TravelToTown: {
            if (state_.activity.active) {
                result.message = "Stop the current activity before traveling.";
                return result;
            }
            if (state_.transit.active) {
                result.message = "You are already on the road. Arrive, turn back, or camp here.";
                return result;
            }
            if (!townSpace().currentBuildingId.empty()) {
                result.message = "Leave the building before setting out for another town.";
                return result;
            }
            if (!townEngine_.town(command.locationId)) {
                result.message = "Unknown destination town.";
                return result;
            }
            if (state_.currentTownId == command.locationId) {
                result.message = "You are already in that town.";
                return result;
            }
            discardLootOnTravel();
            const TravelQuote quote = quoteTravelToTown(command.locationId);
            if (quote.usesMovementArt && quote.divineSenseCost > 0.0)
                needsEngine_.spendDivineSense(character(), quote.divineSenseCost);
            const int effectiveMinutes = quote.effectiveMinutes;
            // Wilderness transit (Phase U3): long roads are walked, with
            // waystation stops interrupting the journey along the way.
            if (effectiveMinutes > balance_.world.instantTravelMaxMinutes) {
                const auto* currentLoc = state_.currentLocationId.empty()
                    ? nullptr : data_.location(state_.currentLocationId);
                startTransit(currentLoc != nullptr ? currentLoc->id
                             : state_.currentTownId,
                             currentLoc != nullptr ? currentLoc->kind
                                                   : std::string{"town"},
                             command.locationId, "town", state_.currentTownId,
                             command.locationId, effectiveMinutes);
                state_.currentLocationId.clear();
                const auto* destTown = townEngine_.town(command.locationId);
                result.success = true;
                result.message = "Setting out for " +
                    (destTown ? destTown->name : command.locationId) + " (" +
                    formatDurationMinutes(effectiveMinutes) +
                    " on foot). Waystations along the road will break the journey.";
                return result;
            }
            state_.roadSegmentFromTown.clear();
            state_.roadSegmentToTown.clear();
            state_.roadSegmentTraveledMinutes = 0;
            state_.currentTownId = command.locationId;
            enterTownRegion(state_.currentTownId);
            state_.currentLocationId.clear();
            traveling_ = true;
            advanceHours(effectiveMinutes / 60.0, true, HazardTickMode::Suppressed);
            updateNpcLocations();
            const auto* town = townEngine_.town(state_.currentTownId);
            result.success = true;
            state_.checkpoint = {true, character(), state_.crafting};
            result.message = "Traveled to " + (town ? town->name : state_.currentTownId) +
                " in " + formatDurationMinutes(effectiveMinutes) + ".";
            recordEvent(core::DomainEventType::World, result.message);
            questEngine_.recordTravel(state_, state_.currentTownId);
            {
                const int segments = std::max(1,
                    static_cast<int>(std::ceil(effectiveMinutes / 240.0)));
                for (int segment = 0; segment < segments; ++segment) {
                    if (const std::string encounter =
                            resolveTravelEncounter(state_.currentTownId, 1.0);
                        !encounter.empty())
                        result.message += " " + encounter;
                }
            }
            traveling_ = false;
            return result;
        }
        case core::CommandType::Discover: {
            std::string name;
            double difficulty = 0.0;
            double targetScore = 0.0;
            std::vector<std::string> facts;
            const bool npcTarget = command.discoverTargetKind == "npc";
            std::vector<systems::ObservationFact> observationFacts;
            systems::PerceptionProfile profile;
            int observationRevision = 0;
            if (npcTarget) {
                if (!buildNpcObservation(command.targetId, name, difficulty, targetScore,
                        observationFacts, profile, observationRevision)) {
                    result.message = "Nothing to discover there.";
                    return result;
                }
            } else if (!discoverTargetInfo(command.discoverTargetKind, command.targetId,
                    name, difficulty, facts, targetScore)) {
                result.message = "Nothing to discover there.";
                return result;
            }
            const std::string key = command.discoverTargetKind + ":" + command.targetId;
            const auto seen = state_.discoveryLastDay.find(key);
            if (seen != state_.discoveryLastDay.end() && seen->second >= state_.world.day) {
                result.message = "You have already searched there today.";
                return result;
            }
            state_.discoveryLastDay[key] = state_.world.day;
            // Discovery draws on the spendable Divine Sense pool; a dulled
            // pool reveals nothing this attempt.
            bool sensesDulled = false;
            for (const auto& skill : data_.utilitySkills()) {
                if (skill.id == "discover" && skill.resource == "divine_sense")
                    sensesDulled = !needsEngine_.spendDivineSense(character(), skill.baseCost);
            }
            if (sensesDulled) {
                result.success = false;
                result.message = "Divine Sense exhausted; the search reveals nothing.";
                recordEvent(core::DomainEventType::Custom, result.message);
                return result;
            }
            const auto outcome = npcTarget
                ? perceptionEngine_.discoverObserved(character(), difficulty, name,
                    observationFacts, profile, targetScore)
                : perceptionEngine_.discover(character(), difficulty, name, facts,
                    targetScore);
            result.success = outcome.success;
            result.message = outcome.message;
            if (npcTarget && outcome.success && outcome.tier >= 1) {
                core::NpcObservationState observation;
                observation.actorId = command.targetId;
                observation.observedDay = state_.world.day;
                observation.tier = outcome.tier;
                observation.revision = observationRevision;
                observation.facts = outcome.clues;
                observation.observedItemIds = outcome.observedItemIds;
                observation.observedTechniqueIds = outcome.observedTechniqueIds;
                state_.npcObservations[command.targetId] = std::move(observation);
            }
            if (outcome.alerted && command.discoverTargetKind == "npc") {
                auto npc = std::find_if(state_.world.npcs.begin(), state_.world.npcs.end(),
                    [&command](const core::Npc& entry) {
                        return entry.persistentId == command.targetId;
                    });
                if (npc != state_.world.npcs.end())
                    npc->rememberedEvents.push_back("noticed being examined on day " +
                        std::to_string(state_.world.day));
            }
            if (outcome.tier >= 1 && command.discoverTargetKind == "method") {
                for (auto& method : character().cultivation.methods) {
                    if (method.id == command.targetId) {
                        method.revealed = true;
                        if (method.flawed) method.flawRevealed = true;
                    }
                }
            }
            if (outcome.tier >= 1 && command.discoverTargetKind == "technique") {
                auto mastery = character().techniqueMastery.find(command.targetId);
                if (mastery != character().techniqueMastery.end() && mastery->second.flawed) {
                    mastery->second.flawRevealed = true;
                    result.message += " Its form is flawed.";
                }
            }
            recordEvent(core::DomainEventType::Custom, outcome.message);
            return result;
        }
        case core::CommandType::AppraiseTarget: {
            std::string name;
            double difficulty = 0.0;
            double targetScore = 0.0;
            std::vector<std::string> facts;
            if (!discoverTargetInfo(command.discoverTargetKind, command.targetId, name,
                    difficulty, facts, targetScore)) {
                result.message = "Nothing to appraise there.";
                return result;
            }
            const auto npcIt = std::find_if(state_.world.npcs.begin(), state_.world.npcs.end(),
                [&command](const core::Npc& entry) {
                    return entry.persistentId == command.actorId;
                });
            const bool hired = npcIt != state_.world.npcs.end() && npcIt->alive &&
                townEngine_.npcWorking(state_, *npcIt);
            double score = perceptionEngine_.discoverScore(character()) * 0.5;
            if (hired) {
                const int fee = static_cast<int>(std::ceil(
                    balance_.perception.appraisalBaseFee +
                    difficulty * balance_.perception.appraisalFeePerDifficulty));
                if (!core::pay(character(), {fee, core::Currency::Gold})) {
                    result.message = "Appraisal costs " + std::to_string(fee) + " gold.";
                    return result;
                }
                score = perceptionEngine_.discoverScore(npcIt->character);
            }
            const double ratio = score / std::max(1.0, difficulty);
            if (ratio < 0.5) {
                result.message = "The appraisal is inconclusive.";
                return result;
            }
            if (command.discoverTargetKind == "method") {
                for (auto& method : character().cultivation.methods) {
                    if (method.id == command.targetId) {
                        method.revealed = true;
                        if (method.flawed) method.flawRevealed = true;
                    }
                }
                const auto* definition = data_.method(command.targetId);
                result.message = "Appraisal of " + name + " reveals its true form";
                if (definition)
                    result.message += " (grade " + definition->grade + ", recovery x" +
                        std::to_string(definition->qiRecoveryMultiplier) + ", capacity x" +
                        std::to_string(definition->qiCapacityMultiplier) + ")";
                result.message += ".";
                result.success = true;
                recordEvent(core::DomainEventType::Custom, result.message);
                return result;
            }
            result.success = true;
            result.message = "Appraisal of " + name + ":";
            for (const auto& fact : facts) result.message += " " + fact + ";";
            if (command.discoverTargetKind == "technique") {
                auto mastery = character().techniqueMastery.find(command.targetId);
                if (mastery != character().techniqueMastery.end() && mastery->second.flawed) {
                    mastery->second.flawRevealed = true;
                    result.message += " Its form is flawed.";
                }
            }
            recordEvent(core::DomainEventType::Custom, result.message);
            return result;
        }
        case core::CommandType::EnterTournament: {
            const auto* town = townEngine_.town(state_.currentTownId);
            const registry::TownBuildingDefinition* arena = nullptr;
            if (town) {
                for (const auto& building : town->buildings)
                    if (building.id == command.buildingId &&
                        building.serviceType == "training_arena")
                        arena = &building;
            }
            if (!arena) {
                result.message = "Tournaments are held at a training arena.";
                return result;
            }
            if (state_.world.day - state_.lastTournamentDay < 30) {
                result.message = "The next tournament is not for a while yet.";
                return result;
            }
            const auto* tier = town ? data_.townTier(town->tierId) : nullptr;
            const bool cultivatorTier = tier && tier->spiritStoneAccess == "abundant";
            const core::CurrencyAmount fee = cultivatorTier
                ? core::CurrencyAmount{5, core::Currency::SpiritStones}
                : core::CurrencyAmount{20, core::Currency::Gold};
            if (!core::pay(character(), fee)) {
                result.message = "Tournament entry costs " + core::formatCurrency(fee) + ".";
                return result;
            }
            state_.lastTournamentDay = state_.world.day;
            core::Character opponentCharacter;
            const auto trainerIt = std::find_if(state_.world.npcs.begin(), state_.world.npcs.end(),
                [&arena](const core::Npc& npc) { return npc.persistentId == arena->npcId; });
            if (trainerIt != state_.world.npcs.end() && trainerIt->alive)
                opponentCharacter = trainerIt->character;
            else
                opponentCharacter = generator().generate("human", "common_human",
                    data_.backgrounds().front().id,
                    static_cast<unsigned>(state_.world.day + 77));
            if (!state_.autoResolveFights) {
                queuePendingBattle(opponentCharacter, "tournament", "");
                pendingBattle_.npcId = arena->npcId;
                pendingBattle_.highTier = cultivatorTier;
                result.success = true;
                result.message = "The tournament bout with " + opponentCharacter.name +
                    " is set. Choose to fight yourself or auto-resolve.";
                return result;
            }
            int rounds = 0;
            const bool won = runAutoBout(opponentCharacter, rounds);
            advanceHours(2.0);
            if (won) {
                const core::CurrencyAmount prize = cultivatorTier
                    ? core::CurrencyAmount{25, core::Currency::SpiritStones}
                    : core::CurrencyAmount{200, core::Currency::Gold};
                core::credit(character(), prize);
                if (trainerIt != state_.world.npcs.end())
                    state_.npcFavor[arena->npcId] += balance_.town.favorPerLesson * 5;
                for (auto& [styleId, style] : character().combatStyles) {
                    (void)styleId;
                    style.experience += 15.0;
                }
                character().fame += 3;
                questEngine_.recordTournamentWin(state_);
                result.success = true;
                result.message = "Tournament victory in " + std::to_string(rounds + 1) +
                    " rounds against " + opponentCharacter.name + "! Prize: " +
                    core::formatCurrency(prize) + ".";
            } else {
                core::Injury injury;
                injury.id = "tournament_bout";
                injury.type = "tournament_bout";
                injury.anatomyNode = "torso";
                injury.severity = core::InjurySeverity::Minor;
                injury.healingHoursRemaining = balance_.injury.minorHealingHours;
                injury.totalHealingHours = balance_.injury.minorHealingHours;
                injury.description = "Bruised in the tournament bout.";
                character().injuries.push_back(std::move(injury));
                result.message = "Defeat against " + opponentCharacter.name + " after " +
                    std::to_string(rounds + 1) + " rounds. Entry fee lost.";
            }
            recordEvent(core::DomainEventType::Training,
                "Tournament: " + result.message);
            return result;
        }
        case core::CommandType::AcceptQuest:
        case core::CommandType::TurnInQuest: {
            if (command.type == core::CommandType::AcceptQuest &&
                command.targetId.rfind("board:", 0) == 0) {
                const std::string rest = command.targetId.substr(6);
                const std::size_t split = rest.find(':');
                const std::string townId = split == std::string::npos ? rest
                    : rest.substr(0, split);
                const std::string offerId = split == std::string::npos ? std::string{}
                    : rest.substr(split + 1);
                std::string message;
                result.success = questEngine_.acceptBoardOffer(state_, townId, offerId, message);
                result.message = message;
                if (result.success) recordEvent(core::DomainEventType::Custom, message);
                return result;
            }
            if (command.type == core::CommandType::TurnInQuest &&
                command.targetId.rfind("dynamic:", 0) == 0) {
                std::string message;
                result.success = questEngine_.turnInDynamic(state_,
                    command.targetId.substr(8), message);
                result.message = message;
                if (result.success) recordEvent(core::DomainEventType::Custom, message);
                return result;
            }
            const auto* definition = data_.quest(command.targetId);
            if (!definition) {
                result.message = "Unknown quest.";
                return result;
            }
            if (!definition->giverNpcId.empty()) {
                const bool giverHere = std::any_of(state_.world.npcs.begin(),
                    state_.world.npcs.end(),
                    [this, &definition](const core::Npc& npc) {
                        return npc.persistentId == definition->giverNpcId && npc.alive &&
                            npc.settlementId == state_.currentTownId;
                    });
                if (!giverHere) {
                    result.message = "The quest giver is not in this town.";
                    return result;
                }
            }
            std::string message;
            result.success = command.type == core::CommandType::AcceptQuest
                ? questEngine_.accept(state_, *definition, message)
                : questEngine_.turnIn(state_, *definition, message);
            result.message = message;
            if (result.success) recordEvent(core::DomainEventType::Custom, message);
            return result;
        }
        case core::CommandType::BuyProperty: {
            const auto* definition = data_.property(command.targetId);
            if (!definition) {
                result.message = "Unknown property.";
                return result;
            }
            if (definition->townId != state_.currentTownId) {
                result.message = "That property is sold in another town.";
                return result;
            }
            core::OwnedPropertyState owned;
            owned.propertyId = definition->id;
            owned.purchaseDay = state_.world.day;
            int priceDue = definition->price;
            const auto existingIt = state_.ownedProperties.find(definition->id);
            if (existingIt != state_.ownedProperties.end()) {
                if (!existingIt->second.rented) {
                    result.message = "You already own that property.";
                    return result;
                }
                // Buying a rented place credits half the rent already paid.
                priceDue = std::max(0, definition->price - existingIt->second.rentPaid / 2);
                owned.facilities = existingIt->second.facilities;
                owned.purchaseDay = existingIt->second.purchaseDay;
            }
            if (!core::pay(character(), {priceDue, definition->currency})) {
                result.message = "You cannot afford that property.";
                return result;
            }
            state_.ownedProperties[definition->id] = owned;
            result.success = true;
            result.message = "Bought " + definition->name + ".";
            recordEvent(core::DomainEventType::World, result.message);
            return result;
        }
        case core::CommandType::RentProperty: {
            const auto* definition = data_.property(command.targetId);
            if (!definition) {
                result.message = "Unknown property.";
                return result;
            }
            if (definition->townId != state_.currentTownId) {
                result.message = "That property is rented in another town.";
                return result;
            }
            if (definition->rentPrice <= 0) {
                result.message = definition->name + " is not for rent.";
                return result;
            }
            const auto existingIt = state_.ownedProperties.find(definition->id);
            if (existingIt != state_.ownedProperties.end()) {
                result.message = existingIt->second.rented
                    ? "Already rented until day " + std::to_string(existingIt->second.rentExpiryDay) + "."
                    : "You already own that property.";
                return result;
            }
            if (!core::pay(character(), {definition->rentPrice, definition->currency})) {
                result.message = "You cannot afford the rent.";
                return result;
            }
            core::OwnedPropertyState owned;
            owned.propertyId = definition->id;
            owned.rented = true;
            owned.purchaseDay = state_.world.day;
            owned.rentExpiryDay = state_.world.day + definition->rentDays;
            owned.rentPaid = definition->rentPrice;
            state_.ownedProperties[definition->id] = owned;
            result.success = true;
            result.message = "Rented " + definition->name + " for " +
                std::to_string(definition->rentDays) + " days (until day " +
                std::to_string(owned.rentExpiryDay) + ").";
            recordEvent(core::DomainEventType::World, result.message);
            return result;
        }
        case core::CommandType::TendGarden: {
            const auto* definition = data_.property(command.targetId);
            const auto ownedIt = state_.ownedProperties.find(command.targetId);
            if (!definition || ownedIt == state_.ownedProperties.end()) {
                result.message = "Tend a garden at a property you hold.";
                return result;
            }
            if (!state_.currentLocationId.empty()) {
                result.message = "Return to town to tend your garden.";
                return result;
            }
            if (!definition->garden) {
                result.message = definition->name + " has no garden.";
                return result;
            }
            const std::string key = "garden:" + command.targetId + "@" +
                std::to_string(state_.world.day);
            if (state_.nodeHarvests[key] >= 1) {
                result.message = "The garden has given all it can today.";
                return result;
            }
            const auto herbIt = items_.items().find("ember_herb");
            if (herbIt == items_.items().end()) {
                result.message = "The garden has nothing to give.";
                return result;
            }
            constexpr int kMaximumNaturalYield = 1'000'000'000;
            const int yield = std::max(1, static_cast<int>(std::min(
                std::floor(2.0 * systems::realmSpeedMultiplier(character(), data_)),
                static_cast<double>(kMaximumNaturalYield))));
            state_.nodeHarvests[key] = 1;
            advanceHours(1.0);
            addGatheredLoot(herbIt->first, yield, "Garden harvest");
            result.success = true;
            result.message = "Gathered " + std::to_string(yield) +
                "x Ember Herb from the garden; the haul awaits in your loot pile.";
            recordEvent(core::DomainEventType::World, result.message);
            return result;
        }
        case core::CommandType::BuildFacility: {
            const auto* facility = data_.facility(command.targetId);
            const auto ownedIt = state_.ownedProperties.find(command.actorId);
            if (!facility || ownedIt == state_.ownedProperties.end()) {
                result.message = "Build on a property you own.";
                return result;
            }
            const auto* property = data_.property(command.actorId);
            if (!property) {
                result.message = "Unknown property.";
                return result;
            }
            if (property->kind == "land" && facility->id != "residence" &&
                facility->id != "farm_plot" && facility->id != "pond" &&
                facility->id != "storage_warehouse" &&
                !ownedIt->second.hasReadyFacility("residence", state_.world.day) &&
                !ownedIt->second.hasFacility("residence")) {
                result.message = "Build a residence on the land before adding household facilities.";
                return result;
            }
            const bool landResidenceFacility = property->kind == "land" &&
                facility->requiredKind == "house" &&
                ownedIt->second.hasReadyFacility("residence", state_.world.day);
            if (facility->requiredKind != "any" && facility->requiredKind != property->kind &&
                !landResidenceFacility) {
                result.message = facility->name + " must be built on " +
                    facility->requiredKind + " property.";
                return result;
            }
            if (property->kind == "land") {
                const int capacity = property->landSize == "large" ? 6
                    : property->landSize == "small" ? 2 : 4;
                if (static_cast<int>(ownedIt->second.facilities.size()) >= capacity) {
                    result.message = "This " + (property->landSize.empty()
                        ? std::string("medium") : property->landSize) +
                        " parcel holds only " + std::to_string(capacity) +
                        " facilities; choose a larger parcel for more expansion.";
                    return result;
                }
            }
            if (ownedIt->second.hasFacility(facility->id)) {
                result.message = facility->name + " is already built here.";
                return result;
            }
            if (!core::pay(character(), {facility->price, facility->currency})) {
                result.message = "You cannot afford that construction.";
                return result;
            }
            const long long readyDay = state_.world.day + facility->buildDays;
            ownedIt->second.facilities.push_back({facility->id, readyDay});
            result.success = true;
            result.message = "Construction started: " + facility->name + " ready on day " +
                std::to_string(readyDay) + ".";
            recordEvent(core::DomainEventType::World, result.message);
            return result;
        }
        case core::CommandType::UpgradeFacility: {
            const auto* facility = data_.facility(command.targetId);
            if (!facility) {
                result.message = "Unknown facility.";
                return result;
            }
            core::OwnedPropertyState* owned = nullptr;
            std::string propertyId = command.actorId;
            if (!propertyId.empty()) {
                const auto it = state_.ownedProperties.find(propertyId);
                if (it != state_.ownedProperties.end()) owned = &it->second;
            } else {
                for (auto& [id, candidate] : state_.ownedProperties) {
                    if (candidate.hasFacility(facility->id)) {
                        propertyId = id;
                        owned = &candidate;
                        break;
                    }
                }
            }
            if (owned == nullptr) {
                result.message = "Build " + facility->name + " on a property you own first.";
                return result;
            }
            auto built = std::find_if(owned->facilities.begin(), owned->facilities.end(),
                [&facility](const core::OwnedFacilityState& entry) {
                    return entry.facilityId == facility->id;
                });
            if (built == owned->facilities.end()) {
                result.message = facility->name + " is not built there.";
                return result;
            }
            if (state_.world.day < built->readyDay) {
                result.message = facility->name + " is still under construction.";
                return result;
            }
            if (built->grade >= facility->maxGrade) {
                result.message = facility->name + " is already at its highest grade.";
                return result;
            }
            const int nextGrade = built->grade + 1;
            if (built->upgradeReadyDay > state_.world.day) {
                result.message = facility->name + " expansion to grade " +
                    std::to_string(built->pendingGrade) + " finishes in " +
                    std::to_string(built->upgradeReadyDay - state_.world.day) +
                    " day(s) (day " + std::to_string(built->upgradeReadyDay) + ").";
                return result;
            }
            const int price = std::max(facility->upgradePrice,
                facility->upgradePrice * built->grade);
            if (!core::pay(character(), {price, facility->upgradeCurrency})) {
                result.message = "You cannot afford the " + facility->name + " upgrade (" +
                    std::to_string(price) + " " +
                    core::currencyName(facility->upgradeCurrency) + ").";
                return result;
            }
            const int upgradeDays = std::max(1, facility->buildDays);
            built->pendingGrade = nextGrade;
            built->upgradeReadyDay = state_.world.day + upgradeDays;
            result.success = true;
            result.message = facility->name + " expansion to grade " +
                std::to_string(nextGrade) + " started; ready in " +
                std::to_string(upgradeDays) + " day(s) (day " +
                std::to_string(built->upgradeReadyDay) + ").";
            recordEvent(core::DomainEventType::World, result.message);
            return result;
        }
        case core::CommandType::PlantHomeCrop: {
            const auto ownerIt = state_.ownedProperties.find(command.actorId);
            const auto* crop = data_.farmCrop(command.targetId);
            if (ownerIt == state_.ownedProperties.end() || !crop) {
                result.message = "Unknown home crop or property.";
                return result;
            }
            if (!atProperty(command.actorId) ||
                !ownerIt->second.hasReadyFacility("farm_plot", state_.world.day)) {
                result.message = "Be at the property with a ready farm plot to plant.";
                return result;
            }
            if (!ownerIt->second.farmCropId.empty()) {
                result.message = "The farm plot already has a crop growing.";
                return result;
            }
            const auto seedIt = items_.items().find(crop->seedItemId);
            if (seedIt == items_.items().end()) {
                result.message = "That crop has no seed item.";
                return result;
            }
            bool took = character().inventory.remove(crop->seedItemId, 1, seedIt->second.weight);
            if (!took) {
                auto& stock = state_.propertyStorage[command.actorId];
                for (auto it = stock.begin(); it != stock.end(); ++it) {
                    if (it->itemId != crop->seedItemId || it->quantity <= 0) continue;
                    took = true;
                    if (--it->quantity <= 0) stock.erase(it);
                    break;
                }
            }
            if (!took) {
                result.message = "No " + seedIt->second.name + " is carried or stored here.";
                return result;
            }
            ownerIt->second.farmCropId = crop->id;
            ownerIt->second.farmPlantedDay = state_.world.day;
            ownerIt->second.farmReadyDay = state_.world.day +
                std::max(1LL, static_cast<long long>(std::ceil(crop->baseGrowDays)));
            result.success = true;
            result.message = "Planted " + crop->name + "; ready in " +
                std::to_string(ownerIt->second.farmReadyDay - state_.world.day) + " day(s).";
            return result;
        }
        case core::CommandType::HarvestHomeCrop: {
            const auto ownerIt = state_.ownedProperties.find(command.actorId);
            if (ownerIt == state_.ownedProperties.end() || !atProperty(command.actorId)) {
                result.message = "You must be at the property to harvest.";
                return result;
            }
            if (ownerIt->second.farmCropId.empty() ||
                state_.world.day < ownerIt->second.farmReadyDay) {
                result.message = "No home crop is ready to harvest.";
                return result;
            }
            const auto* crop = data_.farmCrop(ownerIt->second.farmCropId);
            if (!crop) {
                ownerIt->second.farmCropId.clear();
                result.message = "The old crop could not be identified.";
                return result;
            }
            const int yield = std::max(1, static_cast<int>(std::ceil(crop->baseYield)));
            auto& stock = state_.propertyStorage[command.actorId];
            auto found = std::find_if(stock.begin(), stock.end(),
                [crop](const core::InventoryStack& stack) {
                    return stack.itemId == crop->id && stack.instanceId.empty();
                });
            if (found != stock.end()) {
                found->quantity += yield;
                if (found->storedDay < 0) found->storedDay = state_.world.day;
            } else {
                core::InventoryStack stack;
                stack.itemId = crop->id;
                stack.quantity = yield;
                stack.storedDay = state_.world.day;
                stock.push_back(stack);
            }
            const std::string name = crop->name;
            ownerIt->second.farmCropId.clear();
            ownerIt->second.farmReadyDay = 0;
            result.success = true;
            result.message = "Harvested " + std::to_string(yield) + "x " + name +
                " into property storage.";
            recordEvent(core::DomainEventType::World, result.message);
            return result;
        }
        case core::CommandType::HireHouseStaff: {
            const auto ownedIt = state_.ownedProperties.find(command.actorId);
            const auto* property = data_.property(command.actorId);
            if (ownedIt == state_.ownedProperties.end() || !property) {
                result.message = "Hire staff for a property you own.";
                return result;
            }
            const bool hasResidence = property->kind == "house" ||
                ownedIt->second.hasReadyFacility("residence", state_.world.day);
            if (!hasResidence) {
                result.message = "Build a residence before hiring household staff.";
                return result;
            }
            const bool maid = command.targetId == "maid";
            if (!maid && command.targetId != "steward") {
                result.message = "Choose maid or steward.";
                return result;
            }
            const int fee = maid ? 30 : 60;
            if (!core::pay(character(), {fee, core::Currency::Gold})) {
                result.message = "Hiring requires " + std::to_string(fee) + " gold.";
                return result;
            }
            if (maid) ++ownedIt->second.maids; else ++ownedIt->second.stewards;
            result.success = true;
            result.message = maid ? "Hired a maid for 2 gold/day." : "Hired a steward for 5 gold/day.";
            return result;
        }
        case core::CommandType::SetHouseBudget: {
            const auto ownedIt = state_.ownedProperties.find(command.actorId);
            if (ownedIt == state_.ownedProperties.end()) {
                result.message = "No such property.";
                return result;
            }
            ownedIt->second.restockBudget = std::clamp(
                static_cast<int>(std::lround(command.amount)), 0, 100000);
            result.success = true;
            result.message = "Household restock budget set to " +
                std::to_string(ownedIt->second.restockBudget) + " gold/day.";
            return result;
        }
        case core::CommandType::UpgradeQiArray: {
            const auto ownedIt = state_.ownedProperties.find(command.actorId);
            if (ownedIt == state_.ownedProperties.end()) {
                result.message = "Build the array at a property you own.";
                return result;
            }
            const auto* property = data_.property(command.actorId);
            const auto* town = property ? townEngine_.town(property->townId) : nullptr;
            const auto* tier = town ? data_.townTier(town->tierId) : nullptr;
            const int cap = tier == nullptr ? 0
                : tier->spiritStoneAccess == "abundant" ? 3
                : tier->spiritStoneAccess == "scarce" ? 1 : 0;
            const int nextTier = ownedIt->second.arrayTier + 1;
            if (nextTier > cap) {
                result.message = cap <= 0
                    ? "No Array Master serves this town."
                    : "The town's Array Master caps arrays at tier " +
                        std::to_string(cap) + ".";
                return result;
            }
            const int price = nextTier == 1 ? 200 : nextTier == 2 ? 1000 : 5000;
            if (!core::pay(character(), {price, core::Currency::Gold})) {
                result.message = "The tier " + std::to_string(nextTier) +
                    " Qi array requires " + std::to_string(price) + " gold.";
                return result;
            }
            ownedIt->second.arrayTier = nextTier;
            ownedIt->second.arrayEnabled = true;
            if (nextTier == 1) ownedIt->second.arrayLastUpkeepDay = state_.world.day - 1;
            result.success = true;
            result.message = "Qi array installed at tier " + std::to_string(nextTier) +
                ". Store spirit stones at the property to keep it charged.";
            recordEvent(core::DomainEventType::World, result.message);
            return result;
        }
        case core::CommandType::ToggleQiArray: {
            const auto ownedIt = state_.ownedProperties.find(command.actorId);
            if (ownedIt == state_.ownedProperties.end() || ownedIt->second.arrayTier <= 0) {
                result.message = "No Qi array is installed there.";
                return result;
            }
            ownedIt->second.arrayEnabled = !ownedIt->second.arrayEnabled;
            result.success = true;
            result.message = ownedIt->second.arrayEnabled
                ? "Qi array enabled." : "Qi array switched off.";
            return result;
        }
        case core::CommandType::DepositItem: {
            if (!state_.ownedProperties.contains(command.actorId)) {
                result.message = "Store items at a property you own.";
                return result;
            }
            const auto itemIt = items_.items().find(command.targetId);
            if (itemIt == items_.items().end()) {
                result.message = "Unknown item.";
                return result;
            }
            const int requested = command.amount > 0.0
                ? static_cast<int>(std::lround(command.amount)) : 1;
            const bool instanced = itemIt->second.category == "weapon" ||
                itemIt->second.category == "armor" || itemIt->second.stackLimit <= 1;
            const std::string wantedInstance = instanced ? command.customName : std::string{};
            const core::InventoryStack* stack = nullptr;
            for (const auto& entry : character().inventory.stacks) {
                if (entry.itemId != command.targetId || entry.quantity <= 0) continue;
                if (!wantedInstance.empty() && entry.instanceId != wantedInstance) continue;
                stack = &entry;
                break;
            }
            if (!stack && !wantedInstance.empty()) {
                for (const auto& entry : character().inventory.stacks) {
                    if (entry.itemId != command.targetId || entry.quantity <= 0 ||
                        entry.instanceId != wantedInstance) continue;
                    stack = &entry;
                    break;
                }
            }
            if (!stack) {
                result.message = "That item is not in the pack.";
                return result;
            }
            int capacityRoom = std::max(1, requested);
            if (const int capacity = propertyStorageCapacity(command.actorId); capacity > 0) {
                int storedUnits = 0;
                if (const auto storageIt = state_.propertyStorage.find(command.actorId);
                    storageIt != state_.propertyStorage.end())
                    for (const auto& entry : storageIt->second) storedUnits += entry.quantity;
                const int remaining = capacity - storedUnits;
                if (remaining <= 0) {
                    result.message = "Storage is full (" + std::to_string(capacity) + ").";
                    return result;
                }
                capacityRoom = std::min(capacityRoom, remaining);
            }
            const int moveCount = instanced ? 1 : std::min(capacityRoom, stack->quantity);
            if (moveCount <= 0) {
                result.message = "That item cannot be stored.";
                return result;
            }
            core::InventoryStack stored = *stack;
            stored.quantity = moveCount;
            stored.storedDay = state_.world.day;
            const bool removed = instanced
                ? character().inventory.removeInstance(stack->instanceId, stack->itemId,
                    itemIt->second.weight)
                : character().inventory.remove(stack->itemId, moveCount,
                    itemIt->second.weight);
            if (!removed) {
                result.message = "Could not store that item.";
                return result;
            }
            auto& storage = state_.propertyStorage[command.actorId];
            const auto existing = std::find_if(storage.begin(), storage.end(),
                [&stored](const core::InventoryStack& entry) {
                    return entry.itemId == stored.itemId && entry.instanceId.empty() &&
                        stored.instanceId.empty();
                });
            if (existing != storage.end() && stored.instanceId.empty()) {
                existing->quantity += moveCount;
                if (existing->storedDay < 0) existing->storedDay = stored.storedDay;
                else if (stored.storedDay >= 0)
                    existing->storedDay = std::min(existing->storedDay, stored.storedDay);
            } else {
                storage.push_back(std::move(stored));
            }
            result.success = true;
            result.message = "Stored " + std::to_string(moveCount) + "x " +
                itemIt->second.name + ".";
            if (moveCount < requested)
                result.message += " Stored as many as space allowed.";
            return result;
        }
        case core::CommandType::WithdrawItem: {
            auto& storage = state_.propertyStorage[command.actorId];
            const bool instancedRequest = !command.customName.empty();
            auto it = std::find_if(storage.begin(), storage.end(),
                [&command, instancedRequest](const core::InventoryStack& entry) {
                    if (entry.itemId != command.targetId) return false;
                    if (instancedRequest) return entry.instanceId == command.customName;
                    return entry.instanceId.empty();
                });
            if (it == storage.end()) {
                result.message = "Nothing like that is stored there.";
                return result;
            }
            const auto itemIt = items_.items().find(command.targetId);
            if (itemIt == items_.items().end()) {
                result.message = "Unknown item.";
                return result;
            }
            const int requested = command.amount > 0.0
                ? static_cast<int>(std::lround(command.amount)) : 1;
            core::InventoryStack taken = *it;
            int withdrawn = 0;
            if (!taken.instanceId.empty()) {
                if (!character().inventory.addInstance(itemIt->second, taken.instanceId,
                        taken.durability)) {
                    result.message = "The pack cannot hold it.";
                    return result;
                }
                storage.erase(it);
                withdrawn = 1;
            } else {
                const int amount = std::min(requested, taken.quantity);
                if (amount <= 0 || !character().inventory.add(itemIt->second, amount)) {
                    result.message = "The pack cannot hold that many.";
                    return result;
                }
                withdrawn = amount;
                if (taken.quantity - amount <= 0) storage.erase(it);
                else {
                    taken.quantity -= amount;
                    *it = taken;
                }
            }
            result.success = true;
            result.message = "Took " + std::to_string(withdrawn) + "x " +
                itemIt->second.name + " from storage.";
            return result;
        }
        case core::CommandType::SetDeckTechnique: {
            auto& deck = state_.techniqueDeck;
            const auto existing = std::find(deck.begin(), deck.end(), command.targetId);
            if (command.amount > 0.0) {
                if (existing != deck.end()) {
                    result.success = true;
                    result.message = "Already in the deck.";
                    return result;
                }
                if (deck.size() >= 6) {
                    result.message = "The deck holds six techniques; remove one first.";
                    return result;
                }
                const bool learned = std::find(character().learnedCombatSkills.begin(),
                    character().learnedCombatSkills.end(), command.targetId) !=
                    character().learnedCombatSkills.end();
                if (!learned && !techniqueProgression_.resolveTechnique(character(),
                        command.targetId)) {
                    result.message = "That technique is not known.";
                    return result;
                }
                deck.push_back(command.targetId);
                result.success = true;
                result.message = "Added to the deck (" + std::to_string(deck.size()) + "/6).";
            } else {
                if (existing == deck.end()) {
                    result.message = "That technique is not in the deck.";
                    return result;
                }
                deck.erase(existing);
                result.success = true;
                result.message = "Removed from the deck.";
            }
            return result;
        }
        case core::CommandType::ConvertStones: {
            std::string message;
            result.success = townEngine_.convertDenomination(state_, state_.currentTownId,
                command.targetId, command.specElementId,
                std::max(1, static_cast<int>(std::lround(command.amount))), message);
            result.message = message;
            if (result.success) recordEvent(core::DomainEventType::World, message);
            return result;
        }
        case core::CommandType::ObserveTechnique: {
            const auto resolved = techniqueProgression_.resolveTechnique(character(),
                command.targetId);
            if (!resolved) {
                result.message = "There is no such technique to observe.";
                return result;
            }
            const bool learned = std::find(character().learnedCombatSkills.begin(),
                character().learnedCombatSkills.end(), resolved->id) !=
                character().learnedCombatSkills.end();
            if (learned) {
                auto mastery = character().techniqueMastery.find(resolved->id);
                if (mastery != character().techniqueMastery.end() && mastery->second.flawed)
                    mastery->second.flawRevealed = true;
                advanceHours(2.0);
                result.success = true;
                result.message = "Studying " + resolved->name + ": " + resolved->role +
                    (resolved->elementId.empty() ? std::string{} :
                        ", " + resolved->elementId) + " form, rank " +
                    std::to_string(mastery == character().techniqueMastery.end()
                        ? resolved->rank : mastery->second.rank) + ".";
                recordEvent(core::DomainEventType::Training, result.message);
                return result;
            }
            const bool seen = std::find(state_.observedTechniques.begin(),
                state_.observedTechniques.end(), resolved->id) !=
                state_.observedTechniques.end();
            if (!seen && !state_.encounteredTechniques.contains(resolved->id)) {
                result.message = "You have never seen " + resolved->name +
                    " used or taught. Watch it in combat or find a teacher first.";
                return result;
            }
            noteEncounteredTechnique(resolved->id, "observed");
            advanceHours(2.0);
            if (!seen) {
                state_.observedTechniques.push_back(resolved->id);
                result.success = true;
                result.message = "You watch " + resolved->name +
                    " closely enough to recognize its form. Study it again to learn it.";
                recordEvent(core::DomainEventType::Training, result.message);
                return result;
            }
            const int observedRank = std::max(1, resolved->rank - 2);
            character().learnedCombatSkills.push_back(resolved->id);
            core::TechniqueMasteryState mastery;
            mastery.techniqueId = resolved->id;
            mastery.rank = observedRank;
            mastery.sourceRank = observedRank;
            mastery.flawed = resolved->rank > 1;
            mastery.flawSeverity = mastery.flawed ? 0.3 : 0.0;
            mastery.flawRevealed = mastery.flawed;
            character().techniqueMastery[resolved->id] = mastery;
            result.success = true;
            result.message = "You piece together " + resolved->name + " as an observed form (rank " +
                std::to_string(observedRank) + ")" +
                (mastery.flawed ? "; the copied form is flawed." : ".");
            recordEvent(core::DomainEventType::Training, result.message);
            return result;
        }
        case core::CommandType::CreateMethod: {
            std::string message;
            result.success = cultivation_.createMethod(character(), command.customName,
                command.specElementId, command.targetId, message);
            result.message = message;
            if (result.success) recordEvent(core::DomainEventType::Training, message);
            return result;
        }
        case core::CommandType::MasterAdjustQi: {
            if (!state_.masterMode) {
                result.message = "Qi adjustment is only available in Master Mode.";
                return result;
            }
            if (!std::isfinite(command.amount) || command.amount <= 0.0) {
                result.message = "Enter a positive Qi amount to add.";
                return result;
            }
            auto& cultivation = character().cultivation;
            systems::addBaseMaximumQi(character(), command.amount);
            cultivation.currentQi = std::clamp(
                cultivation.currentQi + command.amount, 0.0, cultivation.maximumQi);
            result.success = true;
            result.message = "Master Mode: added " + std::to_string(command.amount) +
                " Qi to both current and maximum Qi.";
            recordEvent(core::DomainEventType::Custom, result.message);
            return result;
        }
        case core::CommandType::CraftItem: {
            core::CraftRequest request;
            request.lots = command.materials;
            request.schematicId = command.targetId;
            request.freeCraft = command.freeCraft;
            request.domain = command.craftingDomain;
            request.plan.operations = command.operations;
            request.plan.operationAmounts = command.operationAmounts;
            request.plan.scores = command.craftingScores;
            request.creatorId = character().name;
            const auto& knowledge = state_.crafting.knowledge;
            request.skillLevel = request.domain == "forging"
                ? std::max(1, knowledge.forgingLevel) : std::max(1, knowledge.alchemyLevel);
            request.insight = effectiveAttribute(character(), "insight");
            request.divineSense = effectiveAttribute(character(), "divine_sense");
            request.qiControl = effectiveAttribute(character(), "qi_control");
            const auto fire = character().affinities.find("fire");
            request.fireAffinity = fire == character().affinities.end()
                ? 1.0 : std::max(0.1, fire->second.currentValue);
            request.realmTier = realmTier();
            const core::CraftResult crafted = craft(request);
            result.success = crafted.success;
            result.message = crafted.success
                ? "Crafted " + crafted.item.name + " (" + crafted.item.qualityGrade + ")."
                : (crafted.valid ? "Crafting failed: " + crafted.failureReason : crafted.error);
            setStatus(result.message);
            return result;
        }
        case core::CommandType::AppraiseItem: {
            for (auto& item : state_.crafting.craftedItems) {
                if (item.instanceId != command.targetId) continue;
                if (!item.unidentified) {
                    result.message = item.name + " is already identified.";
                    return result;
                }
                const bool owned = std::any_of(state_.character.inventory.stacks.begin(),
                    state_.character.inventory.stacks.end(), [&item](const auto& stack) {
                        return stack.instanceId == item.instanceId;
                    });
                if (!owned) {
                    result.message = "That crafted item is not in the inventory.";
                    return result;
                }
                if (command.actorId.empty()) {
                    result.message = "Appraisal must be performed by an alchemist or smith.";
                    return result;
                }
                const core::Npc* appraiser = npc(command.actorId);
                if (!appraiser) {
                    result.message = "That appraiser cannot be found.";
                    return result;
                }
                if (!appraiser->alive) {
                    result.message = appraiser->character.name + " is not available.";
                    return result;
                }
                if (appraiser->settlementId != state_.currentTownId ||
                    appraiser->currentLocationId != appraiser->workplaceId) {
                    result.message = appraiser->character.name +
                        " is not at their workshop. Return during working hours.";
                    return result;
                }
                const std::string domain = craftingDomainForItem(item);
                if (!containsString(appraiser->craftingDomains, domain)) {
                    result.message = appraiser->character.name +
                        " does not have the right crafting skill to appraise this " + domain +
                        " work.";
                    return result;
                }
                const int fee = appraisalFee(item);
                if (state_.character.spiritStones < fee) {
                    result.message = "Appraisal costs " + std::to_string(fee) +
                        " spirit stones; you cannot afford it.";
                    return result;
                }
                state_.character.spiritStones -= fee;
                item.unidentified = false;
                if (!item.renamed) item.name = item.baseName;
                auto& identified = state_.crafting.knowledge.identifiedTemplates;
                if (!item.matchedSchematicId.empty() &&
                    std::find(identified.begin(), identified.end(), item.matchedSchematicId) ==
                        identified.end())
                    identified.push_back(item.matchedSchematicId);
                if (std::find(identified.begin(), identified.end(), item.templateId) ==
                    identified.end())
                    identified.push_back(item.templateId);
                result.success = true;
                result.message = appraiser->character.name + " appraised " + item.name +
                    " for " + std::to_string(fee) + " spirit stones.";
                recordEvent(core::DomainEventType::Item, result.message);
                return result;
            }
            // Material branch: full expert identification of a held sample.
            if (const auto* material = data_.crafting().material(command.targetId)) {
                const bool held = std::any_of(state_.character.inventory.stacks.begin(),
                    state_.character.inventory.stacks.end(),
                    [&material](const auto& stack) {
                        return stack.itemId == material->id && stack.quantity > 0;
                    });
                if (!held) {
                    result.message = "That material is not in the inventory.";
                    return result;
                }
                if (isMaterialFullyIdentified(material->id)) {
                    result.message = material->name + " is already fully identified.";
                    return result;
                }
                if (command.actorId.empty()) {
                    result.message = "Appraisal must be performed by an alchemist or smith.";
                    return result;
                }
                const core::Npc* appraiser = npc(command.actorId);
                if (!appraiser) {
                    result.message = "That appraiser cannot be found.";
                    return result;
                }
                if (!appraiser->alive) {
                    result.message = appraiser->character.name + " is not available.";
                    return result;
                }
                if (appraiser->settlementId != state_.currentTownId ||
                    appraiser->currentLocationId != appraiser->workplaceId) {
                    result.message = appraiser->character.name +
                        " is not at their workshop. Return during working hours.";
                    return result;
                }
                const std::string domain = craftingDomainForMaterial(material->category);
                if (!containsString(appraiser->craftingDomains, domain)) {
                    result.message = appraiser->character.name +
                        " does not have the right crafting skill to appraise this " + domain +
                        " material.";
                    return result;
                }
                const int fee = appraisalFeeForMaterial(material->id);
                if (state_.character.spiritStones < fee) {
                    result.message = "Appraisal costs " + std::to_string(fee) +
                        " spirit stones; you cannot afford it.";
                    return result;
                }
                state_.character.spiritStones -= fee;
                craftingKnowledge_.observeMaterialFull(state_.crafting.knowledge, *material);
                result.success = true;
                result.message = appraiser->character.name + " fully identified " +
                    material->name + " for " + std::to_string(fee) + " spirit stones.";
                recordEvent(core::DomainEventType::Item, result.message);
                return result;
            }
            result.message = "That crafted item is not in the inventory.";
            return result;
        }
        case core::CommandType::RenameItem: {
            std::string name = command.customName;
            const auto first = name.find_first_not_of(" \t");
            const auto last = name.find_last_not_of(" \t");
            name = first == std::string::npos ? std::string{} : name.substr(first, last - first + 1);
            if (name.empty() || name.size() > 48) {
                result.message = "Choose a name between 1 and 48 characters.";
                return result;
            }
            for (auto& item : state_.crafting.craftedItems) {
                if (item.instanceId != command.targetId) continue;
                item.name = name;
                item.renamed = true;
                result.success = true;
                result.message = "Renamed crafted item to " + name + ".";
                return result;
            }
            result.message = "That crafted item is not in the inventory.";
            return result;
        }
        case core::CommandType::SaveCraftCheckpoint:
            craftingKnowledge_.saveCheckpoint(state_.crafting);
            result.success = true;
            result.message = "Crafting knowledge checkpoint saved.";
            return result;
        case core::CommandType::RestoreCraftCheckpoint:
            craftingKnowledge_.restoreCheckpoint(state_.crafting);
            result.success = true;
            result.message = "Crafting knowledge restored from checkpoint.";
            return result;
        case core::CommandType::WalkWorld: {
            if (state_.transit.active) {
                result.message = "You are on the road; arrive or camp first.";
                return result;
            }
            std::string leaveNote;
            if (!systems::TownMapEngine::space(state_, state_.currentTownId)
                     .currentBuildingId.empty())
                leaveNote = leaveBuildingInternal();
            if (state_.activity.active) {
                if (state_.activity.kind == core::ActivityKind::Sleep) {
                    result.message = "You are asleep. Wake up before walking.";
                    return result;
                }
                state_.activity = core::ActivityState{};
                activityInterruptRequested_ = false;
                activityInterruptReason_.clear();
            }
            // Atlas navigation works from inside either wilderness kind:
            // walking the region leaves the local map implicitly, starting
            // from the regional cell underfoot.
            if (!state_.currentLocationId.empty()) {
                const auto& region0 = worldRegion();
                for (const auto& cell : region0.cells)
                    if (cell.locationId == state_.currentLocationId) {
                        state_.worldGridX = cell.x;
                        state_.worldGridY = cell.y;
                        break;
                    }
                state_.currentLocationId.clear();
            }
            if (state_.inLocalArea) {
                state_.inLocalArea = false;
                clearWildernessReveal();
                state_.localAreaLayer = "surface";
            }
            const auto& region = worldRegion();
            const systems::GridPoint from{state_.worldGridX, state_.worldGridY};
            const systems::GridPoint to{command.gridX, command.gridY};
            const auto* target = region.cell(to.x, to.y);
            if (target == nullptr) {
                result.message = "That land lies beyond the regional map.";
                return result;
            }
            if (!target->walkable) {
                result.message = "The way is blocked by " + target->biomeId + ".";
                return result;
            }
            const bool crossesBorder = !target->inRegion ||
                target->townId != state_.worldRegionTownId;
            std::vector<systems::GridPoint> path;
            const bool pathFound = crossesBorder
                ? systems::WorldRegionEngine::pathAcross(region, from, to, path,
                    command.avoidHazards, balance_.hazard.hazardPathPenalty)
                : systems::WorldRegionEngine::path(region, from, to, path,
                    command.avoidHazards, balance_.hazard.hazardPathPenalty);
            if (!pathFound) {
                result.message = crossesBorder
                    ? "No open wilderness route reaches that neighbouring cell."
                    : "No open route reaches that cell through this region.";
                return result;
            }
            if (path.size() < 2) {
                result.message = "You are already there.";
                return result;
            }
            double minutes = 0.0;
            std::string encounter;
            bool burnLethal = false;
            const double weather = weatherTravelMultiplier(state_.currentTownId);
            const double pace = mountTravelFactor() * movementTravelFactor();
            const systems::TerrainHazardEngine terrainHazards(data_, balance_,
                injuryEngine_, bloodEngine_);
            const auto* activeMethod = activeMethodDefinition();
            for (std::size_t index = 1; index < path.size(); ++index) {
                const auto* cell = region.cell(path[index].x, path[index].y);
                if (cell == nullptr) break;
                const double cellMinutes = std::max(1.0,
                    static_cast<double>(cell->travelMinutes) * weather * pace);
                minutes += cellMinutes;
                state_.worldGridX = path[index].x;
                state_.worldGridY = path[index].y;
                // Free-roam intercity wilderness: crossing into terrain owned
                // by another region updates the active region/current town in
                // place, keeping the player's overland position continuous.
                if (!cell->townId.empty() &&
                    cell->townId != state_.worldRegionTownId &&
                    townEngine_.town(cell->townId) != nullptr) {
                    state_.worldRegionTownId = cell->townId;
                    state_.currentTownId = cell->townId;
                    state_.localAreaTownId = cell->townId;
                    worldRegionCacheKey_.clear();
                    localAreaCacheKey_.clear();
                    if (state_.visitedLocationIds.end() ==
                        std::find(state_.visitedLocationIds.begin(),
                            state_.visitedLocationIds.end(), cell->townId))
                        state_.visitedLocationIds.push_back(cell->townId);
                    recordEvent(core::DomainEventType::World,
                        "You cross the border into the wilds of " + cell->townId + ".");
                }
                // Traversal exposure: every entered hazardous cell costs at
                // least its minimum entry tick plus time-proportional ticks.
                const auto exposure = terrainHazards.applyTraversalExposure(
                    character(), cell->hazards, cell->qi, cellMinutes,
                    activeMethod);
                if (exposure.anyExposure)
                    recordHazardExposure(exposure, cell->hazards);
                if (exposure.lethal) {
                    burnLethal = true;
                    break;
                }
                const double encounterChance = cell->hazards.empty() ? 0.010 : 0.030;
                if (std::bernoulli_distribution(encounterChance)(rng_)) {
                    encounter = resolveTravelEncounter(state_.currentTownId,
                        cell->hazards.empty() ? 0.5 : 0.8);
                    if (!encounter.empty()) break;
                }
            }
            // One aggregate advance for the traversed prefix, with standing
            // hazard exposure suppressed so the stopping/destination cell is
            // never charged twice. A pending burn death is resolved once here.
            if (minutes > 0.0)
                advanceHoursTraversalAggregate(minutes / 60.0, burnLethal);
            result.success = true;
            if (burnLethal) {
                result.message = "Environmental burns overcome you before you can leave the hazardous ground.";
                return result;
            }
            result.message = (leaveNote.empty() ? std::string{} : leaveNote + " ") +
                "You cross the " + currentBiomeName() + " to (" +
                std::to_string(state_.worldGridX) + "," +
                std::to_string(state_.worldGridY) + ") in " +
                formatDurationMinutes(static_cast<int>(std::lround(minutes))) + ".";
            if (!encounter.empty()) result.message += " " + encounter;
            recordEvent(core::DomainEventType::World, result.message);
            return result;
        }
        case core::CommandType::EnterWorldCell: {
            // Atlas entry from indoors steps out of the building first.
            leaveBuildingInternal();
            const auto& region = worldRegion();
            const auto* cell = region.cell(state_.worldGridX, state_.worldGridY);
            if (cell == nullptr || !cell->inRegion) {
                result.message = "You are not standing on a regional cell.";
                return result;
            }
            if (cell->hasTown) {
                result.success = true;
                result.message = "You are at the gates of " + state_.currentTownId + ".";
                return result;
            }
            const std::string locationId = cell->locationId;
            if (!locationId.empty()) {
                const auto* location = data_.location(locationId);
                if (location == nullptr) {
                    result.message = "That place has no local map.";
                    return result;
                }
                state_.currentLocationId = locationId;
                state_.inLocalArea = false;
                clearWildernessReveal();
                state_.localAreaTownId = state_.currentTownId;
                state_.localAreaX = cell->x;
                state_.localAreaY = cell->y;
                state_.localAreaBiomeId = cell->biomeId;
                state_.localAreaLayer = "surface";
                state_.worldGridX = cell->x;
                state_.worldGridY = cell->y;
                auto& space = systems::TownMapEngine::space(state_, state_.currentTownId);
                space.currentBuildingId.clear();
                space.currentRoomId.clear();
                if (std::find(state_.visitedLocationIds.begin(),
                        state_.visitedLocationIds.end(), locationId) ==
                    state_.visitedLocationIds.end())
                    state_.visitedLocationIds.push_back(locationId);
                result.success = true;
                result.message = "You enter " + location->name + ".";
                recordEvent(core::DomainEventType::World, result.message);
                return result;
            }
            state_.inLocalArea = true;
            state_.currentLocationId.clear();
            clearWildernessReveal();
            state_.localAreaTownId = state_.currentTownId;
            state_.localAreaX = cell->x;
            state_.localAreaY = cell->y;
            state_.localAreaBiomeId = cell->biomeId;
            state_.localAreaLayer = "surface";
            const auto& area = localArea();
            state_.localPlayerX = area.entrance.x;
            state_.localPlayerY = area.entrance.y;
            result.success = true;
            result.message = "You enter " + area.name + ".";
            recordEvent(core::DomainEventType::World, result.message);
            return result;
        }
        case core::CommandType::ChangeLocalLayer: {
            if (!state_.inLocalArea) {
                result.message = "There is no local wilderness layer to change here.";
                return result;
            }
            const std::string layer = command.customName.empty()
                ? "surface" : command.customName;
            const auto& currentArea = localArea();
            const std::string previousLayer = currentArea.layer;
            const auto* here = currentArea.cell(state_.localPlayerX,
                state_.localPlayerY);
            const auto* worldCell = worldCellAt(state_.localAreaX, state_.localAreaY);
            if (layer == "cave") {
                if (currentArea.layer != "surface") {
                    result.message = "You are already below the surface.";
                    return result;
                }
                if (worldCell == nullptr || !worldCell->caveAccess) {
                    result.message = "No cave opens from this ground.";
                    return result;
                }
                if (here == nullptr ||
                    here->kind != systems::LocalCellKind::CaveMouth) {
                    result.message = "Stand on the cave mouth to descend.";
                    return result;
                }
                state_.localAreaLayer = "cave";
                localAreaCacheKey_.clear();
                clearWildernessReveal();
                const auto& caveArea = localArea();
                systems::GridPoint landing = caveArea.entrance;
                for (int y = 0; y < caveArea.height; ++y)
                    for (int x = 0; x < caveArea.width; ++x) {
                        const auto* cell = caveArea.cell(x, y);
                        if (cell != nullptr &&
                            cell->kind == systems::LocalCellKind::Exit) {
                            landing = {x, y};
                            break;
                        }
                    }
                state_.localPlayerX = landing.x;
                state_.localPlayerY = landing.y;
                result.success = true;
                result.message = "You descend through the cave mouth to the cave exit.";
                recordEvent(core::DomainEventType::World, result.message);
                return result;
            }
            if (layer == "peak") {
                if (currentArea.layer != "surface") {
                    result.message = "You are not on the surface.";
                    return result;
                }
                if (worldCell == nullptr || !worldCell->peakAccess) {
                    result.message = "No trail climbs from this ground.";
                    return result;
                }
                if (here == nullptr ||
                    here->kind != systems::LocalCellKind::PeakTrail) {
                    result.message = "Stand on the peak trail to climb.";
                    return result;
                }
                state_.localAreaLayer = "peak";
                localAreaCacheKey_.clear();
                clearWildernessReveal();
                const auto& peakArea = localArea();
                systems::GridPoint landing = peakArea.entrance;
                for (int y = 0; y < peakArea.height; ++y)
                    for (int x = 0; x < peakArea.width; ++x) {
                        const auto* cell = peakArea.cell(x, y);
                        if (cell != nullptr &&
                            cell->kind == systems::LocalCellKind::Exit) {
                            landing = {x, y};
                            break;
                        }
                    }
                state_.localPlayerX = landing.x;
                state_.localPlayerY = landing.y;
                result.success = true;
                result.message = "You climb the peak trail and arrive at the peak path.";
                recordEvent(core::DomainEventType::World, result.message);
                return result;
            }
            if (layer != "surface") {
                result.message = "That local layer is not available.";
                return result;
            }
            if (previousLayer == "surface") {
                result.message = "You are already on the surface.";
                return result;
            }
            const bool leavingCave = previousLayer == "cave";
            if (leavingCave) {
                if (worldCell == nullptr || !worldCell->caveAccess) {
                    result.message = "The way back to the surface is closed.";
                    return result;
                }
                if (here == nullptr ||
                    here->kind != systems::LocalCellKind::Exit) {
                    result.message = "Stand on the cave exit to return to the surface.";
                    return result;
                }
            } else {
                if (worldCell == nullptr || !worldCell->peakAccess) {
                    result.message = "The way back down is closed.";
                    return result;
                }
                if (here == nullptr ||
                    here->kind != systems::LocalCellKind::Exit) {
                    result.message = "Stand on the peak exit to return to the surface.";
                    return result;
                }
            }
            state_.localAreaLayer = "surface";
            localAreaCacheKey_.clear();
            clearWildernessReveal();
            const auto& surfaceArea = localArea();
            systems::GridPoint landing = surfaceArea.entrance;
            const auto wanted = leavingCave
                ? systems::LocalCellKind::CaveMouth
                : systems::LocalCellKind::PeakTrail;
            bool foundMarker = false;
            for (int y = 0; y < surfaceArea.height && !foundMarker; ++y) {
                for (int x = 0; x < surfaceArea.width && !foundMarker; ++x) {
                    const auto* cell = surfaceArea.cell(x, y);
                    if (cell != nullptr && cell->kind == wanted) {
                        landing = {x, y};
                        foundMarker = true;
                    }
                }
            }
            if (!foundMarker) {
                state_.localAreaLayer = previousLayer;
                localAreaCacheKey_.clear();
                result.message = leavingCave
                    ? "The cave mouth above is lost in the dark."
                    : "The peak trail down is lost from view.";
                return result;
            }
            state_.localPlayerX = landing.x;
            state_.localPlayerY = landing.y;
            result.success = true;
            result.message = leavingCave
                ? "You climb out through the cave mouth."
                : "You descend the peak trail to the surface.";
            recordEvent(core::DomainEventType::World, result.message);
            return result;
        }
        case core::CommandType::LeaveLocalArea: {
            if (sparringBoutActive_) {
                result.message = "You cannot leave while a bout is in progress.";
                return result;
            }
            if (state_.inLocalArea) {
                state_.inLocalArea = false;
                clearWildernessReveal();
                state_.localAreaLayer = "surface";
                result.success = true;
                result.message = "You return to the regional map.";
                return result;
            }
            if (!state_.currentLocationId.empty()) {
                result.message = "Use Return to town to leave this place.";
                return result;
            }
            result.message = "You are already on the regional map.";
            return result;
        }
        case core::CommandType::ScavengeLocal: {
            if (!state_.inLocalArea) {
                result.message = "There is no local wilderness to search here.";
                return result;
            }
            if (state_.activity.active) {
                result.message = "Stop the current activity first.";
                return result;
            }
            const auto& area = currentWildernessArea();
            const auto& director = [&]() -> const core::WildernessDirectorState& {
                static const core::WildernessDirectorState baseline;
                const auto found = state_.wildernessDirectors.find(area.id);
                return found == state_.wildernessDirectors.end()
                    ? baseline : found->second;
            }();
            std::string nodeId;
            int bestDistance = 999;
            for (const auto& node : area.resources) {
                if (node.hidden && !isResourceRevealed(node.nodeId)) continue;
                if (!systems::WildernessDirector::resourceAvailable(director, node,
                        state_.world.day)) continue;
                const int distance = std::abs(node.x - state_.localPlayerX) +
                    std::abs(node.y - state_.localPlayerY);
                if (distance <= 1 && distance < bestDistance) {
                    bestDistance = distance;
                    nodeId = node.nodeId;
                }
            }
            if (nodeId.empty()) {
                result.message = "Nothing is within reach. Walk closer to a resource.";
                return result;
            }
            std::string gatherMessage;
            result.success = gatherWorldResource(nodeId, gatherMessage);
            result.message = gatherMessage;
            return result;
        }
        case core::CommandType::WalkLocal: {
            if (!state_.inLocalArea) {
                result.message = "There is no local wilderness map here.";
                return result;
            }
            if (state_.activity.active) {
                if (state_.activity.kind == core::ActivityKind::Sleep) {
                    result.message = "You are asleep. Wake up before walking.";
                    return result;
                }
                state_.activity = core::ActivityState{};
                activityInterruptRequested_ = false;
                activityInterruptReason_.clear();
            }
            const auto& area = localArea();
            systems::GridPoint from{state_.localPlayerX, state_.localPlayerY};
            if (!area.walkable(from.x, from.y)) {
                from = area.entrance;
                state_.localPlayerX = from.x;
                state_.localPlayerY = from.y;
            }
            const systems::GridPoint to{command.gridX, command.gridY};
            if (!area.walkable(to.x, to.y)) {
                result.message = "That ground cannot be crossed.";
                return result;
            }
            std::vector<systems::GridPoint> path;
            if (!systems::LocalAreaEngine::path(area, from, to, path,
                    command.avoidHazards, balance_.hazard.hazardPathPenalty)) {
                result.message = "No way through the terrain reaches that spot.";
                return result;
            }
            if (path.size() < 2) {
                result.message = "You are already there.";
                return result;
            }
            // Unified area pacing: scaled per-cell minutes keep 64x48-scale
            // crossings near the old full-map traversal time.
            const double minutesPerStep = area.layer == "peak" ? 1.25
                : area.layer == "cave" ? 1.0 : 0.75;
            double minutes = 0.0;
            std::string encounter;
            bool burnLethal = false;
            std::unordered_set<std::string> checkedActors;
            const systems::TerrainHazardEngine terrainHazards(data_, balance_,
                injuryEngine_, bloodEngine_);
            const auto* activeMethod = activeMethodDefinition();
            for (std::size_t index = 1; index < path.size(); ++index) {
                state_.localPlayerX = path[index].x;
                state_.localPlayerY = path[index].y;
                minutes += minutesPerStep;
                const auto* localCell = area.cell(path[index].x, path[index].y);
                if (localCell != nullptr) {
                    const auto exposure = terrainHazards.applyTraversalExposure(
                        character(), localCell->hazards, localCell->qi,
                        minutesPerStep, activeMethod);
                    if (exposure.anyExposure)
                        recordHazardExposure(exposure, localCell->hazards);
                    if (exposure.lethal) {
                        burnLethal = true;
                        break;
                    }
                }
                if (pendingBattle_.active) break;
                // Actor-proximity encounters replace per-cell random rolls.
                for (const auto& actor : currentWildernessActors()) {
                    if (!actor.hostile || checkedActors.contains(actor.id)) continue;
                    const int distance = std::abs(actor.x - path[index].x) +
                        std::abs(actor.y - path[index].y);
                    if (distance > 1) continue;
                    checkedActors.insert(actor.id);
                    if (actor.kind == "bandit") {
                        if (beginWildernessBanditEncounter(actor.id, encounter))
                            break;
                    } else if (actor.kind == "beast") {
                        std::string engageMessage;
                        if (engageWorldActor(actor.id, engageMessage))
                            encounter = engageMessage;
                        break;
                    }
                }
                if (pendingBattle_.active) break;
            }
            advanceHoursTraversalAggregate(minutes / 60.0, burnLethal);
            awardEnvironmentAttunement(minutes / 60.0);
            result.success = true;
            if (burnLethal) {
                result.message = "Environmental burns overcome you before you can leave the hazardous ground.";
                return result;
            }
            result.message = "You cross the " + area.name + " to (" +
                std::to_string(state_.localPlayerX) + "," +
                std::to_string(state_.localPlayerY) + ") in " +
                formatDurationMinutes(static_cast<int>(std::lround(minutes))) + ".";
            if (!encounter.empty()) result.message += " " + encounter;
            recordEvent(core::DomainEventType::World, result.message);
            return result;
        }
        case core::CommandType::WalkInTown: {
            const auto* town = townEngine_.town(state_.currentTownId);
            if (!town) {
                result.message = "You are not in a town.";
                return result;
            }
            if (!state_.currentLocationId.empty() || state_.inLocalArea) {
                result.message = "You are in the wilds, not on the town streets.";
                return result;
            }
            if (state_.activity.active) {
                if (state_.activity.kind == core::ActivityKind::Sleep) {
                    result.message = "You are asleep. Wake up before walking.";
                    return result;
                }
                state_.activity = core::ActivityState{};
                activityInterruptRequested_ = false;
                activityInterruptReason_.clear();
            }
            cancelPendingAttackApproach();
            auto& space = systems::TownMapEngine::space(state_, town->id);
            std::vector<systems::GridPoint> path;
            if (!systems::TownMapEngine::walkingPath(*town, space.playerGridX,
                    space.playerGridY, command.gridX, command.gridY, path)) {
                result.message = "There is no open path to that spot.";
                return result;
            }
            const int cells = static_cast<int>(path.size()) - 1;
            if (cells <= 0) {
                cancelTownWalk();
                result.success = true;
                result.message = "You are already there.";
                return result;
            }
            townWalk_.start(std::move(path));
            // Walking the streets leaves any building behind.
            space.currentBuildingId.clear();
            space.currentRoomId.clear();
            space.trespass = false;
            space.trespassBuildingId.clear();
            space.hidden = false;
            space.awareness = "unaware";
            space.suspicion = 0;
            result.success = true;
            result.message = "Walking to (" + std::to_string(command.gridX) + "," +
                std::to_string(command.gridY) + ") - " + std::to_string(cells) + " min.";
            return result;
        }
        case core::CommandType::EnterBuilding: {
            const auto* town = townEngine_.town(state_.currentTownId);
            if (!town) {
                result.message = "You are not in a town.";
                return result;
            }
            if (!state_.currentLocationId.empty() || state_.inLocalArea) {
                result.message = "You are in the wilds. Return to town before entering buildings.";
                return result;
            }
            const auto* building = systems::TownMapEngine::building(*town, command.targetId);
            if (!building) {
                result.message = "No such building here.";
                return result;
            }
            cancelPendingAttackApproach();
            auto& space = systems::TownMapEngine::space(state_, town->id);
            if (space.currentBuildingId == building->id) {
                result.success = true;
                result.message = "You are already inside " + building->name + ".";
                return result;
            }
            const bool adjacent = systems::TownMapEngine::isDoorCell(
                *building, space.playerGridX, space.playerGridY);
            if (!adjacent) {
                if (state_.activity.active) {
                    if (state_.activity.kind == core::ActivityKind::Sleep) {
                        result.message = "You are asleep. Wake up before walking.";
                        return result;
                    }
                    state_.activity = core::ActivityState{};
                    activityInterruptRequested_ = false;
                    activityInterruptReason_.clear();
                }
                int approachX = -1;
                int approachY = -1;
                if (!systems::TownMapEngine::doorApproach(*town, *building,
                        approachX, approachY)) {
                    result.message = "No open street reaches " + building->name + ".";
                    return result;
                }
                std::vector<systems::GridPoint> path;
                if (!systems::TownMapEngine::walkingPath(*town, space.playerGridX,
                        space.playerGridY, approachX, approachY, path) ||
                    path.size() < 2) {
                    result.message = "There is no open path to " + building->name + ".";
                    return result;
                }
                const std::string pendingDoor =
                    command.customName.empty() ? "front" : command.customName;
                const int cells = static_cast<int>(path.size()) - 1;
                townWalk_.start(std::move(path), building->id, pendingDoor);
                space.currentBuildingId.clear();
                space.currentRoomId.clear();
                space.trespass = false;
                space.trespassBuildingId.clear();
                space.hidden = false;
                space.awareness = "unaware";
                space.suspicion = 0;
                result.success = true;
                result.message = "Walking to " + building->name + " - " +
                    std::to_string(cells) + " min.";
                return result;
            }
            cancelTownWalk();
            const std::string doorId = command.customName.empty() ? "front" : command.customName;
            const registry::TownDoorDefinition* door = nullptr;
            for (const auto& candidate : building->doors)
                if (candidate.id == doorId) door = &candidate;
            if (!door && !building->doors.empty()) door = &building->doors.front();
            if (!door) {
                result.message = "This building has no door.";
                return result;
            }
            const int hour = townEngine_.currentHour(state_);
            if (!infiltrationEngine_.isOpen(state_, town->id, *building, *door, hour)) {
                result.message = "The door is locked. Open it first (key, force, blast, or silent).";
                return result;
            }
            if (building->serviceType == "property_lot") {
                const std::string propertyId = building->id.rfind("property:", 0) == 0
                    ? building->id.substr(std::strlen("property:")) : std::string{};
                if (!state_.ownedProperties.contains(propertyId)) {
                    result.message = building->name + " is not yours. Buy or rent it through the Civic property registry.";
                    return result;
                }
                presentPropertyId_ = propertyId;
                space.currentBuildingId.clear();
                space.currentRoomId.clear();
                result.success = true;
                result.message = "You enter " + building->name + ".";
                recordEvent(core::DomainEventType::World, result.message);
                return result;
            }
            space.currentBuildingId = building->id;
            const auto* interior = data_.interior(building->interiorId);
            space.currentRoomId = interior && !interior->rooms.empty()
                ? interior->rooms.front().id : std::string{};
            space.trespass = infiltrationEngine_.isTrespass(
                state_, town->id, *building, *door, hour);
            space.trespassBuildingId = space.trespass ? building->id : std::string{};
            space.hidden = false;
            space.suspicion = 0;
            space.awareness = "unaware";
            if (interior && !space.currentRoomId.empty()) {
                const std::string key = building->id + ":" + space.currentRoomId;
                if (std::find(space.discoveredRoomIds.begin(), space.discoveredRoomIds.end(),
                        key) == space.discoveredRoomIds.end())
                    space.discoveredRoomIds.push_back(key);
            }
            advanceHours(1.0 / 60.0);
            updateTownDetection(building->id, false);
            result.success = true;
            result.message = space.trespass
                ? "You slip inside " + building->name + " - no business of yours at this hour."
                : "You enter " + building->name + ".";
            recordEvent(core::DomainEventType::World, result.message);
            return result;
        }
        case core::CommandType::LeaveBuilding: {
            auto& space = systems::TownMapEngine::space(state_, state_.currentTownId);
            if (space.currentBuildingId.empty()) {
                result.message = "You are already out on the street.";
                return result;
            }
            result.message = leaveBuildingInternal();
            result.success = true;
            return result;
        }
        case core::CommandType::MoveToRoom: {
            const auto* building = currentBuilding();
            const auto* interior = currentInterior();
            if (!building || !interior) {
                result.message = "You are not inside a building.";
                return result;
            }
            const auto* room = systems::TownMapEngine::room(*interior, command.targetId);
            if (!room) {
                result.message = "No such room here.";
                return result;
            }
            const int hour = townEngine_.currentHour(state_);
            bool allowed = room->doorIds.empty();
            for (const auto& doorId : room->doorIds) {
                for (const auto& door : building->doors)
                    if (door.id == doorId &&
                        infiltrationEngine_.isOpen(state_, state_.currentTownId, *building,
                            door, hour))
                        allowed = true;
            }
            if (!allowed) {
                result.message = "A locked door blocks the way.";
                return result;
            }
            auto& space = systems::TownMapEngine::space(state_, state_.currentTownId);
            space.currentRoomId = room->id;
            const std::string key = building->id + ":" + room->id;
            if (std::find(space.discoveredRoomIds.begin(), space.discoveredRoomIds.end(),
                    key) == space.discoveredRoomIds.end())
                space.discoveredRoomIds.push_back(key);
            advanceHours(1.0 / 60.0);
            updateTownDetection(building->id, false);
            result.success = true;
            result.message = "You move into " + room->name + ".";
            return result;
        }
        case core::CommandType::OpenDoor: {
            const auto* building = currentBuilding();
            if (!building) {
                result.message = "You must be inside a building to work its doors.";
                return result;
            }
            const registry::TownDoorDefinition* door = nullptr;
            for (const auto& candidate : building->doors)
                if (candidate.id == command.targetId) door = &candidate;
            if (!door) {
                result.message = "No such door.";
                return result;
            }
            const std::string method = command.customName.empty() ? "key" : command.customName;
            const auto outcome = infiltrationEngine_.tryOpen(state_, state_.currentTownId,
                *building, *door, method, character(), utilityEngine_, needsEngine_);
            if (outcome.minutes > 0)
                advanceHours(physicalDurationHours(outcome.minutes / 60.0));
            result.success = outcome.opened;
            result.message = outcome.message;
            if (outcome.noisy || (outcome.opened && door->alarm))
                raiseTownAlarm(building->id,
                    outcome.noisy ? "a door forced open" : "a tripped door alarm");
            if (outcome.opened) {
                const auto* interior = currentInterior();
                if (interior) {
                    auto& space = systems::TownMapEngine::space(state_, state_.currentTownId);
                    for (const auto& room : interior->rooms) {
                        if (std::find(room.doorIds.begin(), room.doorIds.end(), door->id) ==
                            room.doorIds.end()) continue;
                        const std::string key = building->id + ":" + room.id;
                        if (std::find(space.discoveredRoomIds.begin(),
                                space.discoveredRoomIds.end(), key) ==
                            space.discoveredRoomIds.end())
                            space.discoveredRoomIds.push_back(key);
                    }
                }
                updateTownDetection(building->id, outcome.noisy);
            }
            recordEvent(core::DomainEventType::World, result.message);
            return result;
        }
        case core::CommandType::PickContainer: {
            const auto* building = currentBuilding();
            const auto* room = currentRoom();
            if (!building || !room) {
                result.message = "You are not in a room with containers.";
                return result;
            }
            const registry::InteriorContainerDefinition* definition = nullptr;
            for (const auto& candidate : room->containers)
                if (candidate.id == command.targetId) definition = &candidate;
            if (!definition) {
                result.message = "No such container here.";
                return result;
            }
            auto& container = systems::InfiltrationEngine::containerState(state_,
                state_.currentTownId, building->id, definition->id);
            if (!container.opened && !container.looted)
                container.lockLevel = definition->lockLevel;
            if (container.looted) {
                result.message = definition->name + " has already been emptied.";
                return result;
            }
            const std::string method = command.customName;
            bool noisy = false;
            if (container.lockLevel > 0) {
                if (method.empty()) {
                    result.message = definition->name + " is locked (level " +
                        std::to_string(container.lockLevel) +
                        "). Force it, blast it, or pick it silently.";
                    return result;
                }
                const double requirement = balance_.townSpace.doorForceBase +
                    balance_.townSpace.doorForcePerLock * container.lockLevel;
                bool opened = false;
                if (method == "force") {
                    opened = core::effectiveAttributeValue(character(), "strength") >=
                        requirement;
                    noisy = true;
                    if (!opened) result.message = "The lock holds; stronger arms are needed.";
                } else if (method == "blast") {
                    const double qiCost = balance_.townSpace.blastQiPerLock *
                        container.lockLevel;
                    if (character().cultivation.currentQi >= qiCost) {
                        character().cultivation.currentQi -= qiCost;
                        opened = true;
                        noisy = true;
                    } else {
                        result.message = "Not enough Qi to blast the lock.";
                    }
                } else if (method == "silent") {
                    const double score = core::effectiveAttributeValue(character(),
                        "dexterity") + utilityEngine_.level(character(), "lock_breaking") * 2.0 +
                        utilityEngine_.level(character(), "stealth");
                    const bool senses = needsEngine_.spendDivineSense(character(),
                        balance_.townSpace.silentDivineSensePerLock * container.lockLevel);
                    opened = senses && score >= requirement + 2.0;
                    if (!senses) result.message = "Your senses are too dulled to feel the lock.";
                    else if (!opened) result.message = "The lock defeats your fingers.";
                    else utilityEngine_.award(character(), "lock_breaking", 3.0);
                } else {
                    result.message = "Choose force, blast, or silent.";
                }
                if (!opened) {
                    if (noisy) raiseTownAlarm(building->id, "a forced strongbox");
                    recordEvent(core::DomainEventType::World, result.message);
                    return result;
                }
                container.lockLevel = 0;
            }
            container.opened = true;
            advanceHours(physicalDurationHours(
                balance_.townSpace.pickContainerMinutes / 60.0));
            if (!definition->lootTableId.empty())
                awardLootPile(definition->lootTableId, definition->name, "chest",
                    definition->containerProfileId, definition->lockLevel,
                    definition->lockLevel);
            if (state_.pendingLoot.active &&
                (townSpace().trespass || definition->lockLevel > 0))
                state_.pendingLoot.stolen = true;
            if (definition->gold > 0)
                core::credit(character(), {definition->gold, core::Currency::Gold});
            container.looted = true;
            result.success = true;
            result.message = "You empty " + definition->name + "." +
                (definition->gold > 0
                    ? " " + std::to_string(definition->gold) + " gold." : "");
            if (noisy) raiseTownAlarm(building->id, "a smashed strongbox");
            updateTownDetection(building->id, noisy);
            recordEvent(core::DomainEventType::World, result.message);
            return result;
        }
        case core::CommandType::HideInRoom: {
            auto& space = systems::TownMapEngine::space(state_, state_.currentTownId);
            if (space.currentBuildingId.empty()) {
                result.message = "There is nowhere to hide on the open street.";
                return result;
            }
            space.hidden = !space.hidden;
            advanceHours(1.0 / 60.0);
            updateTownDetection(space.currentBuildingId, false);
            result.success = true;
            result.message = space.hidden ? "You tuck yourself out of sight."
                                          : "You step back into the open.";
            return result;
        }
        case core::CommandType::SurrenderToGuards: {
            auto& space = systems::TownMapEngine::space(state_, state_.currentTownId);
            if (space.awareness != "confronted" && space.awareness != "hostile") {
                result.message = "No one is confronting you.";
                return result;
            }
            const int alarm = space.alarmLevel;
            const int fine = balance_.townSpace.trespassFineBase +
                balance_.townSpace.trespassFinePerAlarm * alarm;
            if (core::pay(character(), {fine, core::Currency::Gold})) {
                result.message = "You pay a " + std::to_string(fine) +
                    " gold fine. The guards let you go.";
            } else {
                const int days = balance_.townSpace.jailDaysBase +
                    balance_.townSpace.jailDaysPerAlarm * alarm;
                state_.jailedUntilDay = state_.world.day + days;
                state_.jailTownId = state_.currentTownId;
                result.message = "You cannot pay the " + std::to_string(fine) +
                    " gold fine. You are jailed for " + std::to_string(days) + " days.";
            }
            clearTownIntrusion(state_.currentTownId);
            result.success = true;
            recordEvent(core::DomainEventType::World, result.message);
            return result;
        }
        case core::CommandType::Save:
            if (save(result.message)) { result.success = true; return result; }
            return result;
        case core::CommandType::Load:
            if (load(result.message)) { result.success = true; return result; }
            return result;
    }
    result.message = "Unknown command.";
    return result;
}

core::CombatSkill GameSession::combatSkill(const core::Character& character,
                                           const registry::TechniqueDefinition& technique) const {
    auto skill = equipmentEngine_.applyWeapon(character,
        techniqueProgression_.combatSkill(character, technique));
    skill.qiCost *= equipmentEngine_.runeQiCostFactor(character);
    skill.speed += equipmentEngine_.runeSpeedBonus(character);
    skill = combatStyleEngine_.apply(character, technique, std::move(skill));
    const double environment = skillEnvironmentFactor(technique);
    if (std::abs(environment - 1.0) > 1.0e-9) {
        skill.physicalDamage = std::max(0.0, skill.physicalDamage * environment);
        skill.soulDamage = std::max(0.0, skill.soulDamage * environment);
        skill.physicalDefense = std::max(0.0, skill.physicalDefense * environment);
        skill.soulDefense = std::max(0.0, skill.soulDefense * environment);
    }
    return skill;
}

std::vector<registry::TechniqueDefinition> GameSession::weaponBasicTechniques(
        const core::Character& character) const {
    std::vector<registry::TechniqueDefinition> basics;
    bool mainTwoHanded = false;
    for (const char* slotName : {"main_hand", "off_hand"}) {
        const std::string slot = slotName;
        if (slot == "off_hand" && mainTwoHanded) break;
        const auto slotIt = character.inventory.equipmentSlots.find(slot);
        if (slotIt == character.inventory.equipmentSlots.end()) continue;
        const auto* stack = character.inventory.stackFor(slotIt->second);
        if (!stack || stack->durability <= 0) continue;
        const auto defIt = items_.items().find(stack->itemId);
        if (defIt == items_.items().end() || defIt->second.category != "weapon") continue;
        const core::ItemDefinition& weapon = defIt->second;
        if (equipmentEngine_.evaluate(character, weapon).effectiveness ==
            systems::EquipmentEffectiveness::Unusable)
            continue;
        registry::TechniqueDefinition basic;
        basic.id = slot == "main_hand" ? "weapon_attack_main" : "weapon_attack_off";
        basic.name = weapon.twoHanded
            ? weapon.name + " (main hand)"
            : weapon.name + " attack (" + (slot == "main_hand" ? "main hand" : "off hand") + ")";
        basic.role = "offense";
        basic.description = weapon.name;
        basic.combatStyleId = weapon.combatStyleId;
        basic.actuationNode = slot == "main_hand" ? "right_arm" : "left_arm";
        basic.requiresFreeHand = false;
        basic.physicalDamage = 0.0;
        basic.soulDamage = 0.0;
        basic.staminaCost = std::clamp(1.0 + weapon.weight * 0.5, 1.0, 10.0);
        basic.speed = 1.0;
        basic.rank = 1;
        basic.combatAnatomyNodes = weapon.requiredAnatomy;
        basics.push_back(std::move(basic));
        if (slot == "main_hand" && weapon.twoHanded) mainTwoHanded = true;
    }
    return basics;
}

bool GameSession::isActivityOfferedAt(const std::string& activityId,
                                      const std::string& buildingId,
                                      const std::string& actorId,
                                      const std::string& locationId) const {
    if (!locationId.empty()) {
        if (const auto* location = data_.location(locationId)) {
            if (std::find(location->activities.begin(), location->activities.end(),
                    activityId) != location->activities.end())
                return true;
            // Wilds locations list legacy short names ("train", "meditate").
            if (activityId == "physical_training" &&
                std::find(location->activities.begin(), location->activities.end(),
                    "train") != location->activities.end())
                return true;
        }
        // Bodyweight practice is possible anywhere outdoors.
        if (activityId == "physical_training" &&
            locationId == state_.currentLocationId)
            return true;
    }
    if (!buildingId.empty()) {
        // A ready home training room opens its practice activity.
        const auto ownedIt = state_.ownedProperties.find(buildingId);
        if (ownedIt != state_.ownedProperties.end()) {
            const auto* activity = activityDefinition(activityId);
            return activity != nullptr && activity->category == "training" &&
                ownedIt->second.readyFacilityGrade("training_room",
                    state_.world.day) > 0;
        }
    }
    const auto* town = townEngine_.town(state_.currentTownId);
    if (!town) return false;
    if (!buildingId.empty()) {
        const auto activities = townEngine_.activityIdsForBuilding(*town, buildingId);
        if (std::find(activities.begin(), activities.end(), activityId) != activities.end())
            return true;
    }
    if (!actorId.empty()) {
        const auto activities = townEngine_.activityIdsForNpc(*town, actorId);
        if (std::find(activities.begin(), activities.end(), activityId) != activities.end())
            return true;
    }
    return false;
}

const registry::CombatStyleTrainingOffer* GameSession::trainerOffer(
        const std::string& trainerId, const std::string& styleId) const {
    const auto* town = townEngine_.town(state_.currentTownId);
    if (!town) return nullptr;
    const auto* definition = townEngine_.townNpc(*town, trainerId);
    if (!definition) return nullptr;
    for (const auto& offer : definition->combatStyleOffers)
        if (offer.styleId == styleId) return &offer;
    return nullptr;
}

int GameSession::trainerStyleLevel(const std::string& trainerId,
                                   const std::string& styleId) const {
    for (const auto& npc : state_.world.npcs) {
        if (npc.persistentId != trainerId) continue;
        // The trainer's actual generated/maintained style state is the source
        // of truth; authored offers only cap the maximum rank offered.
        int actual = 0;
        if (const auto style = npc.character.combatStyles.find(styleId);
            style != npc.character.combatStyles.end())
            actual = style->second.level;
        if (actual <= 0) return 0;
        if (const auto* offer = trainerOffer(trainerId, styleId))
            return std::min(actual, offer->maximumRank);
        return actual;
    }
    if (const auto* offer = trainerOffer(trainerId, styleId))
        return offer->maximumRank;
    const auto* town = townEngine_.town(state_.currentTownId);
    if (!town) return 0;
    const auto* definition = townEngine_.townNpc(*town, trainerId);
    if (!definition) return 0;
    const auto found = definition->combatStyleLevels.find(styleId);
    return found == definition->combatStyleLevels.end() ? 0 : found->second;
}

bool GameSession::beginSparring(const std::string& trainerId, const std::string& styleId,
                                std::string& message) {
    if (!state_.hasCharacter) {
        message = "Create a character before sparring.";
        return false;
    }
    if (state_.activity.active) {
        message = "Stop the current activity before sparring.";
        return false;
    }
    const auto* town = townEngine_.town(state_.currentTownId);
    if (!town) {
        message = "You are not in a town.";
        return false;
    }
    const auto npc = std::find_if(state_.world.npcs.begin(), state_.world.npcs.end(),
        [&trainerId](const auto& entry) { return entry.persistentId == trainerId; });
    if (npc == state_.world.npcs.end() || !npc->alive) {
        message = "That trainer is unavailable.";
        return false;
    }
    if (npc->settlementId != state_.currentTownId) {
        message = "That trainer is not in this town.";
        return false;
    }
    if (!townEngine_.npcWorking(state_, *npc)) {
        message = "That trainer is away from the training ground.";
        return false;
    }
    const int trainerLevel = trainerStyleLevel(trainerId, styleId);
    if (trainerLevel <= 0) {
        message = "That trainer does not teach this style.";
        return false;
    }
    const auto* style = data_.combatStyle(styleId);
    if (!style) {
        message = "Unknown combat style.";
        return false;
    }
    const auto* arena = townEngine_.townBuilding(*town, npc->workplaceId);
    sparringSetup_ = SparringSetup{};
    sparringSetup_.valid = true;
    sparringSetup_.townId = state_.currentTownId;
    sparringSetup_.arenaBuildingId = npc->workplaceId;
    sparringSetup_.trainerId = trainerId;
    sparringSetup_.trainerName = npc->character.name.empty() ? trainerId : npc->character.name;
    sparringSetup_.fightingGroup = npc->fightingGroup.empty()
        ? (arena ? arena->fightingGroup : std::string{}) : npc->fightingGroup;
    sparringSetup_.styleId = styleId;
    sparringSetup_.trainerStyleLevel = trainerLevel;
    const std::string tier = npc->combatAiTier.empty() ? "trained" : npc->combatAiTier;
    sparringSetup_.aiTier = tier == "novice" ? core::CombatAITier::Novice
        : tier == "tactical" ? core::CombatAITier::Tactical
        : tier == "genius" ? core::CombatAITier::Genius
        : core::CombatAITier::Trained;
    message = "Sparring with " + sparringSetup_.trainerName + " (" + style->name + ").";
    return true;
}

void GameSession::interruptActivity(const std::string& reason) {
    activityInterruptRequested_ = true;
    activityInterruptReason_ = reason;
}

bool GameSession::sleepDeprived() const {
    if (!state_.hasCharacter) return false;
    const double threshold = needsEngine_.sleepDebtThresholdHours(character());
    return threshold < 1.0e6 && character().needs.hoursAwake > threshold;
}

bool GameSession::maybeBeginSleepDeprivationNap(double hours) {
    if (state_.activity.active && state_.activity.kind == core::ActivityKind::Sleep)
        return false;
    // Rolls accumulate across 10-minute ticks and fire once per interval.
    if (!sleepDeprived()) {
        sleepDeprivationCheckHours_ = 0.0;
        return false;
    }
    sleepDeprivationCheckHours_ += hours;
    const double interval = std::max(0.01,
        balance_.needs.sleepDeprivationNapIntervalHours);
    if (sleepDeprivationCheckHours_ + 1.0e-9 < interval) return false;
    // The check happens every interval whether or not it succeeds.
    sleepDeprivationCheckHours_ = 0.0;
    const double chance = std::clamp(balance_.needs.sleepDeprivationNapChance,
        0.0, 1.0);
    if (chance <= 0.0 || !std::bernoulli_distribution(chance)(rng_))
        return false;
    if (state_.activity.active) {
        state_.activity.active = false;
        recordEvent(core::DomainEventType::World,
            "Sleep deprivation makes the character nod off and lose the current task.");
    }
    std::string error;
    state_.activity = core::ActivityState{};
    const int napHours = std::max(1,
        static_cast<int>(std::lround(balance_.needs.sleepDeprivationNapHours)));
    if (!activityEngine_.start(state_.activity, character(), core::ActivityKind::Sleep,
        std::string{}, napHours, error))
        return false;
    // A nap happens wherever the character is, so treat it as rough sleep.
    state_.activity.sleepRecoveryMultiplier =
        balance_.needs.outdoorSleepRecoveryMultiplier;
    recordEvent(core::DomainEventType::World,
        "Sleep deprivation forces a short involuntary nap.");
    return true;
}

double GameSession::physicalDurationHours(double baseHours, double minimumHours) const {
    if (!std::isfinite(baseHours) || baseHours <= 0.0) return 0.0;
    if (!hasCharacter()) return std::max(minimumHours, baseHours);
    return std::max(minimumHours, baseHours / std::max(0.01, physicalLaborSpeed()));
}

const registry::MethodDefinition* GameSession::activeMethodDefinition() const {
    if (!state_.hasCharacter) return nullptr;
    const auto activeIt = std::find_if(character().cultivation.methods.begin(),
        character().cultivation.methods.end(),
        [](const core::CultivationMethodState& method) {
            return method.activelyCultivated;
        });
    if (activeIt == character().cultivation.methods.end()) return nullptr;
    return data_.method(activeIt->id);
}

double GameSession::activeHazardResistance(const std::string& hazardId) const {
    const auto* method = activeMethodDefinition();
    if (method == nullptr) return 0.0;
    const auto found = method->hazardResistances.find(hazardId);
    if (found == method->hazardResistances.end()) return 0.0;
    return std::clamp(found->second, 0.0,
        std::clamp(balance_.hazard.maxResistance, 0.0, 0.8));
}

std::vector<GameSession::HazardEstimate> GameSession::estimateHazards(
        const std::vector<systems::HazardInstance>& hazards,
        double cellQi) const {
    std::vector<HazardEstimate> estimates;
    if (!state_.hasCharacter || hazards.empty()) return estimates;
    const systems::TerrainHazardEngine terrainHazards(data_, balance_,
        injuryEngine_, bloodEngine_);
    const auto* method = activeMethodDefinition();
    estimates.reserve(hazards.size());
    for (const auto& instance : hazards) {
        if (instance.id.empty() || instance.intensity <= 0.0) continue;
        const auto* definition = data_.hazard(instance.id);
        if (definition == nullptr) continue;
        HazardEstimate entry;
        entry.id = definition->id;
        entry.name = definition->name;
        entry.qiScale = terrainHazards.qiMultiplier(*definition, cellQi);
        entry.resistance = terrainHazards.resistanceFor(method, definition->id);
        if (method != nullptr) {
            const auto found = method->hazardPenalties.find(definition->id);
            if (found != method->hazardPenalties.end())
                entry.affinity = found->second;
        }
        const double mitigation = 1.0 - entry.resistance;
        for (const auto& effect : definition->effects) {
            const double targets = static_cast<double>(
                terrainHazards.resolveTargets(character(), effect.target).size());
            if (targets <= 0.0) continue;
            if (effect.kind == "burn")
                entry.burnPerTick += effect.basePerTick *
                    std::max(0.0, instance.intensity) * entry.qiScale *
                    mitigation * targets;
            else if (effect.kind == "toxin")
                entry.toxinPerTick += effect.baseLoadPerTick *
                    std::max(0.0, instance.intensity) * entry.qiScale *
                    mitigation * targets;
        }
        estimates.push_back(std::move(entry));
    }
    return estimates;
}

std::vector<systems::HazardInstance> GameSession::playerCellHazards() const {
    if (!state_.hasCharacter) return {};
    if (state_.inLocalArea) {
        if (const auto* cell = localArea().cell(state_.localPlayerX,
                state_.localPlayerY))
            return cell->hazards;
        return {};
    }
    if (const auto* cell = currentWorldCell()) return cell->hazards;
    return {};
}

double GameSession::playerCellHazardQi() const {
    if (!state_.hasCharacter) return 0.0;
    if (state_.inLocalArea) {
        if (const auto* cell = localArea().cell(state_.localPlayerX,
                state_.localPlayerY))
            return cell->qi;
    }
    if (const auto* cell = currentWorldCell()) return cell->qi;
    return currentAmbientDensity();
}

void GameSession::recordHazardExposure(
        const systems::HazardExposureResult& result,
        const std::vector<systems::HazardInstance>& hazards) {
    if (!result.anyExposure || hazards.empty()) return;
    std::string text = "Hazardous terrain (";
    for (const auto& hazard : hazards) {
        if (text.back() != '(') text += ", ";
        text += hazard.id;
    }
    text += ") exposes you";
    if (result.burnDamage > 0.0)
        text += ": environmental burn " + std::to_string(
            static_cast<int>(std::lround(result.burnDamage * 10.0)) / 10.0);
    if (result.toxinLoad > 0.0) {
        if (result.burnDamage <= 0.0) text += ":";
        text += " toxin load " + std::to_string(
            static_cast<int>(std::lround(result.toxinLoad * 100.0)) / 100.0);
    }
    text += ".";
    if (result.criticalBurn)
        text += " A critical environmental burn requires treatment.";
    recordEvent(core::DomainEventType::World, text);
}

void GameSession::advanceHours(double hours, bool allowSleepDeprivationNap,
                               HazardTickMode hazardMode,
                               bool pendingBurnLethal) {
    if (!std::isfinite(hours) || hours <= 0.0) return;
    // Step the clock in 10-minute quanta so short trips and partial-hour
    // activities are representable; per-hour rules (naps, forced sleep)
    // accumulate across quanta and fire on their thresholds.
    constexpr double kTickHours = 1.0 / 6.0;
    double remaining = hours;
    lethalAdvanceStop_ = false;
    bool burnPending = pendingBurnLethal;
    while (remaining > 1.0e-9) {
        const double step = std::min(kTickHours, remaining);
        advanceHoursStep(step, allowSleepDeprivationNap, hazardMode, burnPending);
        burnPending = false;
        remaining -= step;
        if (!deferLethalResolution_ &&
            (lethalAdvanceStop_ || !state_.hasCharacter))
            break;
    }
    if (deferLethalResolution_ && deferredLethalPending_) {
        const std::string cause = deferredLethalCause_;
        deferredLethalPending_ = false;
        deferredLethalCause_.clear();
        deferLethalResolution_ = false;
        traveling_ = false;
        state_.activity = core::ActivityState{};
        state_.transit.active = false;
        recordEvent(core::DomainEventType::World,
            character().name + " succumbs to " + cause + ".");
        handleLethalDeath(cause);
        lethalAdvanceStop_ = true;
    } else if (!deferLethalResolution_) {
        deferredLethalPending_ = false;
        deferredLethalCause_.clear();
    }
    refreshCarryCapacity();
}

void GameSession::advanceHoursTraversalAggregate(double hours,
                                                 bool pendingBurnLethal) {
    deferLethalResolution_ = true;
    deferredLethalPending_ = false;
    deferredLethalCause_.clear();
    advanceHours(hours, true, HazardTickMode::Suppressed, pendingBurnLethal);
    deferLethalResolution_ = false;
    deferredLethalPending_ = false;
    deferredLethalCause_.clear();
}

void GameSession::refreshCarryCapacity() {
    if (!hasCharacter()) return;
    auto& inventory = character().inventory;
    const double target = core::effectiveAttributeValue(character(), "strength") *
        balance_.character.carryWeightPerStrength;
    inventory.maximumWeight += target - inventory.strengthCarryBonus;
    inventory.strengthCarryBonus = target;
}

void GameSession::advanceHoursStep(double hours, bool allowSleepDeprivationNap,
                                   HazardTickMode hazardMode,
                                   bool pendingBurnLethal) {
    if (!std::isfinite(hours) || hours <= 0.0 || !state_.hasCharacter) return;
    // Blood/toxin tick (v56): scaled by step length so fractional final
    // 10-minute quanta tick exactly once in aggregate, never double-counted.
    bloodEngine_.ensureBloodNode(character());
    systems::HazardExposureResult hazardResult;
    std::vector<systems::HazardInstance> activeHazards;
    const bool transitAtStepStart = state_.transit.active;
    const bool applyStandingHazard = hazardMode == HazardTickMode::Standing &&
        !transitAtStepStart;
    if (applyStandingHazard && !deferredLethalPending_) {
        activeHazards = playerCellHazards();
        if (!activeHazards.empty()) {
            const systems::TerrainHazardEngine terrainHazards(data_, balance_,
                injuryEngine_, bloodEngine_);
            hazardResult = terrainHazards.applyExposure(character(), activeHazards,
                playerCellHazardQi(), hours * 6.0, activeMethodDefinition(), false);
            recordHazardExposure(hazardResult, activeHazards);
        }
    }
    if (!deferredLethalPending_) {
        const auto bloodOutcome = bloodEngine_.tickCharacter(character(),
            hours * 6.0);
        const bool burnLethal = pendingBurnLethal || hazardResult.lethal;
        if (burnLethal || bloodOutcome.lethal) {
            const std::string cause = burnLethal ? "burn" : bloodOutcome.cause;
            if (deferLethalResolution_) {
                deferredLethalPending_ = true;
                deferredLethalCause_ = cause;
            } else {
                traveling_ = false;
                state_.activity = core::ActivityState{};
                state_.transit.active = false;
                recordEvent(core::DomainEventType::World,
                    character().name + " succumbs to " + cause + ".");
                handleLethalDeath(cause);
                lethalAdvanceStop_ = true;
                return;
            }
        }
    }
    // Sleep/camping/training hazard interruption (plan ?4.3): alive on an
    // active-hazard cell with critical blood loss or a new/upgraded Critical
    // burn immediately cancels the active timed activity and warns.
    if (applyStandingHazard && !activeHazards.empty() &&
        (bloodEngine_.bloodPercent(character()) <=
             balance_.hazard.interruptBloodPercent ||
         hazardResult.criticalBurn)) {
        const std::string warning =
            "Hazardous terrain forces you to stop; continuing would be fatal.";
        recordEvent(core::DomainEventType::World, warning);
        if (state_.activity.active) {
            hazardInterruptedCompleted_ = state_.activity.completedHours;
            hazardInterruptedTotal_ = state_.activity.totalHours;
            state_.activity = core::ActivityState{};
            hazardActivityInterrupted_ = true;
            activityInterruptRequested_ = true;
            activityInterruptReason_ = warning;
        }
    }
    const int healedInjuries = injuryEngine_.advanceHours(character(), hours);
    if (healedInjuries > 0)
        recordEvent(core::DomainEventType::World,
            std::to_string(healedInjuries) + " injur" +
            (healedInjuries == 1 ? "y" : "ies") + " finished healing.");
    const bool alreadySleeping = state_.activity.active &&
        state_.activity.kind == core::ActivityKind::Sleep;
    bool napStarted = false;
    if (!alreadySleeping && allowSleepDeprivationNap)
        napStarted = maybeBeginSleepDeprivationNap(hours);
    const bool sleepingNow = state_.activity.active &&
        state_.activity.kind == core::ActivityKind::Sleep;
    if (character().needs.limitingFatigue() <= 0.0 && !sleepingNow) {
        // Exhaustion strikes (Phase O): collapsing while starved and deeply
        // sleep-deprived accumulates; three strikes are fatal.
        const double debtThreshold =
            needsEngine_.sleepDebtThresholdHours(character());
        if (character().needs.hunger >= 100.0 && debtThreshold > 0.0 &&
            character().needs.hoursAwake > 3.0 * debtThreshold) {
            ++state_.exhaustionStrikes;
            recordEvent(core::DomainEventType::World,
                "Your body gives out from exhaustion and hunger (strike " +
                std::to_string(state_.exhaustionStrikes) + " of 3). Eat and sleep properly, or die.");
            if (state_.exhaustionStrikes >= 3) {
                traveling_ = false;
                handleLethalDeath("exhaustion and starvation");
                return;
            }
        }
        std::string error;
        state_.activity = core::ActivityState{};
        if (activityEngine_.start(state_.activity, character(), core::ActivityKind::Sleep,
            std::string{}, static_cast<int>(std::lround(balance_.needs.forcedSleepHours)), error)) {
            state_.activity.sleepRecoveryMultiplier =
                balance_.needs.outdoorSleepRecoveryMultiplier;
            recordEvent(core::DomainEventType::World,
                "Exhaustion overwhelms the body; the character collapses into forced sleep.");
        }
    }
    const core::ActivityKind effectiveKind = state_.activity.active
        ? state_.activity.kind
        : ((traveling_ || state_.transit.active) ? core::ActivityKind::Travel
                                                 : core::ActivityKind::Wait);
    // Sleeping resets the "five hours awake" nap cadence.
    if (effectiveKind == core::ActivityKind::Sleep)
        sleepDeprivationCheckHours_ = 0.0;
    const double hungerBeforeStep = character().needs.hunger;
    needsEngine_.advanceHours(character(), hours, effectiveKind,
        state_.activity.sleepRecoveryMultiplier);
    if (clinicTimeSkip_) {
        character().needs.hunger = 30.0;
        character().needs.sleepNeed = 30.0;
    }
    // Recovery clears exhaustion strikes: fed and rested enough to be below
    // the sleep-debt threshold again.
    if (character().needs.hunger < 50.0 &&
        character().needs.hoursAwake <
            needsEngine_.sleepDebtThresholdHours(character()))
        state_.exhaustionStrikes = 0;
    cultivation_.passiveTick(character(), hours, currentAmbientDensity());
    if (!character().activeBuffs.empty()) {
        double sleepBonus = 0.0;
        double hungerRate = 1.0;
        for (const auto& buff : character().activeBuffs) {
            sleepBonus += buff.sleepRecoveryBonus;
            hungerRate *= buff.hungerRateMultiplier;
        }
        if (effectiveKind == core::ActivityKind::Sleep && sleepBonus > 0.0) {
            auto& needs = character().needs;
            needs.physicalFatigue = std::min(100.0, needs.physicalFatigue +
                balance_.needs.sleepPhysicalRecoveryPerHour * hours * sleepBonus *
                    state_.activity.sleepRecoveryMultiplier);
            needs.mentalFatigue = std::min(100.0, needs.mentalFatigue +
                balance_.needs.sleepMentalRecoveryPerHour * hours * sleepBonus *
                    state_.activity.sleepRecoveryMultiplier);
        }
        if (hungerRate < 1.0) {
            const double hungerDelta =
                std::max(0.0, character().needs.hunger - hungerBeforeStep);
            character().needs.hunger =
                std::max(0.0, character().needs.hunger - hungerDelta * (1.0 - hungerRate));
        }
        for (auto& buff : character().activeBuffs) buff.hoursRemaining -= hours;
        std::erase_if(character().activeBuffs,
            [](const core::BuffState& buff) { return buff.hoursRemaining <= 1.0e-9; });
    }
    if (const auto* location = currentLocation()) {
        const bool trainingKind = effectiveKind == core::ActivityKind::Meditation ||
            effectiveKind == core::ActivityKind::AffinityStudy ||
            effectiveKind == core::ActivityKind::TechniqueTraining ||
            effectiveKind == core::ActivityKind::Activity;
        if (trainingKind && !location->elementalLean.empty()) {
            const auto dominant = std::max_element(location->elementalLean.begin(),
                location->elementalLean.end(),
                [](const auto& a, const auto& b) { return a.second < b.second; });
            if (dominant != location->elementalLean.end() && dominant->second > 0.3)
                affinityProgression_.awardEnvironment(character(), dominant->first, hours);
        }
    }
    if (napStarted && state_.activity.active &&
        state_.activity.kind == core::ActivityKind::Sleep) {
        state_.activity.fractionalHours += hours;
        while (state_.activity.active &&
               state_.activity.fractionalHours >= 1.0 - 1.0e-9) {
            state_.activity.fractionalHours =
                std::max(0.0, state_.activity.fractionalHours - 1.0);
            activityEngine_.advanceHour(character(), state_.activity,
                currentAmbientDensity(), currentElementalFactor());
        }
        if (!state_.activity.active) state_.activity.fractionalHours = 0.0;
    }
    auto& playerNeeds = character().needs;
    systems::refreshEffectiveMaximumQi(character());
    if (playerNeeds.hunger >= 100.0 && character().cultivation.maximumQi > 1.0) {
        const double loss = character().cultivation.maximumQi *
            balance_.needs.starvationMaxQiLossPerDay * (hours / 24.0);
        systems::setEffectiveMaximumQi(character(), std::max(1.0,
            character().cultivation.maximumQi - loss));
        character().cultivation.currentQi = std::min(character().cultivation.currentQi,
            character().cultivation.maximumQi);
        if (cultivation_.checkRealmRegression(character()))
            recordEvent(core::DomainEventType::World,
                "Maximum Qi fell below the realm threshold; cultivation regresses.");
        if (lastStarvationEventDay_ != state_.world.day) {
            lastStarvationEventDay_ = static_cast<int>(state_.world.day);
            recordEvent(core::DomainEventType::World,
                "Starvation erodes the Dantian; maximum Qi is falling.");
        }
    }

    const double projectedHourValue = std::fmod(state_.hoursIntoDay + hours, 24.0);
    const int projectedHour = static_cast<int>(std::floor(projectedHourValue));
    for (auto& npc : state_.world.npcs) {
        if (!npc.alive) continue;
        const bool working = npc.workStartHour <= npc.workEndHour
            ? projectedHour >= npc.workStartHour && projectedHour < npc.workEndHour
            : projectedHour >= npc.workStartHour || projectedHour < npc.workEndHour;
        core::ActivityKind kind = working ? core::ActivityKind::Activity :
            (projectedHour < 6 || projectedHour >= 22 ? core::ActivityKind::Sleep
                                                       : core::ActivityKind::Wait);
        if (npc.goal == "sleep") kind = core::ActivityKind::Sleep;
        needsEngine_.advanceHours(npc.character, hours, kind);
        cultivation_.passiveTick(npc.character, hours, ambientForTown(npc.settlementId));
        {
            const auto npcBlood = bloodEngine_.tickCharacter(npc.character, hours * 6.0);
            if (npcBlood.lethal) {
                npc.alive = false;
                recordEvent(core::DomainEventType::World,
                    npc.character.name + " succumbs to " + npcBlood.cause + ".");
            }
        }
    }
    state_.hoursIntoDay += hours;
    while (state_.hoursIntoDay >= 24.0) {
        state_.hoursIntoDay -= 24.0;
        advanceDay();
    }
    advanceFires();
    updateNpcLocations();
    // NPC minds evaluate hourly (Phase M): detailed for current town + named.
    {
        const int mindHour =
            static_cast<int>(std::floor(std::fmod(state_.hoursIntoDay, 24.0)));
        if (mindHour != lastMindHour_) {
            lastMindHour_ = mindHour;
            applyNpcMinds();
        }
    }
    // Wilderness transit (Phase U3): progress only while walking; camping,
    // foraging, sleeping, and training pause the journey.
    if (state_.transit.active &&
        (effectiveKind == core::ActivityKind::Travel ||
         effectiveKind == core::ActivityKind::Wait)) {
        const int beforeAbsolute = state_.transit.routeStartMinutes +
            state_.transit.traveledMinutes;
        state_.transit.traveledMinutes +=
            std::max(0, static_cast<int>(std::lround(hours * 60.0)));
        state_.transit.encounterCarryHours += hours;
        while (state_.transit.active && state_.transit.encounterCarryHours >= 4.0) {
            state_.transit.encounterCarryHours -= 4.0;
            resolveTravelEncounter(state_.transit.townId, 1.0);
        }
        if (!state_.transit.active) return; // arrived via a nested event advance
        bool stopped = false;
        if (!state_.transit.finalTownId.empty() && state_.transit.toKind == "town") {
            const int afterAbsolute = state_.transit.routeStartMinutes +
                state_.transit.traveledMinutes;
            for (const auto& loc : data_.locations()) {
                if (loc.kind != "waystation" ||
                    loc.townId != state_.transit.routeFromTownId ||
                    loc.routeToTownId != state_.transit.finalTownId)
                    continue;
                const int cum = loc.travelMinutes > 0 ? loc.travelMinutes
                    : std::max(0, loc.travelHours) * 60;
                if (cum > beforeAbsolute && cum <= afterAbsolute) {
                    state_.transit.traveledMinutes = cum -
                        state_.transit.routeStartMinutes;
                    state_.transit.active = false;
                    state_.currentLocationId = loc.id;
                    if (std::find(state_.visitedLocationIds.begin(),
                            state_.visitedLocationIds.end(), loc.id) ==
                        state_.visitedLocationIds.end())
                        state_.visitedLocationIds.push_back(loc.id);
                    state_.roadSegmentFromTown = loc.townId;
                    state_.roadSegmentToTown = loc.routeToTownId;
                    state_.roadSegmentTraveledMinutes = cum;
                    recordEvent(core::DomainEventType::World,
                        "You reach " + loc.name + ". Continue when ready.");
                    stopped = true;
                    break;
                }
            }
        }
        if (!stopped && state_.transit.active &&
            state_.transit.traveledMinutes >= state_.transit.totalMinutes)
            arriveFromTransit();
    }
}

void GameSession::ensureTownContent() {
    if (!state_.hasCharacter) return;
    townEngine_.ensureStock(state_);
    townPulseEngine_.ensure(state_);
    if (data_.towns().empty() || data_.races().empty() || data_.backgrounds().empty()) return;

    const registry::RaceDefinition* race = &data_.races().front();
    for (const auto& candidate : data_.races()) {
        if (candidate.id == "human") { race = &candidate; break; }
    }
    if (race->subraces.empty()) return;
    const registry::SubraceDefinition* subrace = &race->subraces.front();
    for (const auto& candidate : race->subraces) {
        if (candidate.id == "common_human") { subrace = &candidate; break; }
    }
    const std::string backgroundId = data_.backgrounds().front().id;
    auto characterGenerator = generator();
    std::set<std::string> definedNpcIds;
    for (const auto& town : data_.towns())
        for (const auto& definition : town.npcs)
            definedNpcIds.insert(definition.id);

    // Retire NPCs whose definitions were removed in a content update.
    state_.world.npcs.erase(std::remove_if(state_.world.npcs.begin(), state_.world.npcs.end(),
        [&definedNpcIds](const auto& npc) {
            return !definedNpcIds.contains(npc.persistentId);
        }), state_.world.npcs.end());

    for (const auto& town : data_.towns()) {
        for (const auto& definition : town.npcs) {
            auto found = std::find_if(state_.world.npcs.begin(), state_.world.npcs.end(),
                [&definition](const auto& npc) { return npc.persistentId == definition.id; });
            bool created = false;
            if (found == state_.world.npcs.end()) {
                created = true;
                core::Npc npc;
                try {
                    npc.character = characterGenerator.generate(race->id, subrace->id,
                        backgroundId, 0);
                } catch (const std::exception&) {
                    npc.character.name = definition.name;
                }
                npc.persistentId = definition.id;
                npc.detailedSimulation = false;
                found = state_.world.npcs.insert(state_.world.npcs.end(), std::move(npc));
            }
            auto& npc = *found;
            npc.character.name = definition.name;
            npc.settlementId = town.id;
            if (npc.jobId.empty()) {
                npc.occupation = definition.occupation;
                npc.workplaceId = definition.buildingId;
                npc.workStartHour = definition.workStartHour;
                npc.workEndHour = definition.workEndHour;
            }
            npc.craftingDomains = definition.craftingDomains;
            if (npc.craftingDomains.empty())
                npc.craftingDomains = inferCraftingDomains(definition.occupation);
            npc.teachingKnowledgeLists = definition.teachingKnowledgeLists;
            npc.demonicBlood = definition.demonicBlood;
            npc.combatStyleLevels = definition.combatStyleLevels;
            npc.fightingGroup = definition.fightingGroup;
            npc.combatAiTier = definition.combatAiTier;
            npc.realmTier = definition.realmTier;
            npc.offeredActivityIds = definition.offeredActivityIds;
            npc.homeId = definition.homeId;
            npc.dialogue = definition.dialogue;
            if (npc.currentLocationId.empty())
                npc.currentLocationId = definition.buildingId.empty() ? definition.homeId
                                                                      : definition.buildingId;
            // Dead NPCs stay dead across reconciliation/loads (Phase N);
            // newly created NPCs default to alive.
            npc.lifeStage = npc.character.age < 16 ? "youth" :
                npc.character.age < 60 ? "adult" : "elder";
            if (definition.realmTier > 0) {
                npc.character.cultivation.realmId = realmIdForTier(data_, definition.realmTier);
                npc.character.cultivation.realmStage = 0;
            }
            for (const auto& [styleId, level] : npc.combatStyleLevels) {
                auto& styleState = npc.character.combatStyles[styleId];
                styleState.styleId = styleId;
                styleState.level = std::max(0, level);
                if (const auto* style = data_.combatStyle(styleId)) {
                    for (const auto& entry : style->levels)
                        if (entry.level == level) styleState.experience = entry.experienceRequired;
                    for (const auto& unlock : style->unlocks) {
                        if (unlock.level > level) continue;
                        if (std::find(npc.character.learnedCombatSkills.begin(),
                            npc.character.learnedCombatSkills.end(), unlock.techniqueId) ==
                            npc.character.learnedCombatSkills.end())
                            npc.character.learnedCombatSkills.push_back(unlock.techniqueId);
                    }
                }
            }
            if (created) {
                std::string budgetId = definition.itemBudgetId;
                if (budgetId.empty() && !definition.combatStyleLevels.empty()) {
                    if (definition.realmTier >= 2) budgetId = "sect_elder";
                    else if (definition.realmTier >= 1) budgetId = "sect_disciple";
                    else budgetId = "town_guard";
                }
                if (!budgetId.empty()) {
                    systems::NpcLoadoutRequest request;
                    request.actorId = definition.id;
                    request.seedKey = "townnpc|" + town.id + "|" + definition.id;
                    request.tier = definition.realmTier;
                    request.budgetId = budgetId;
                    request.uniformProfileId = definition.uniformProfileId;
                    const auto loadout = loadoutGenerator_.generate(npc.character, request);
                    loadoutGenerator_.applyLoadout(npc.character, loadout);
                    core::NpcLoadoutState snapshot;
                    snapshot.actorId = npc.persistentId;
                    snapshot.budgetId = budgetId;
                    snapshot.seed = systems::ItemCatalog::stableHash(request.seedKey + "|" +
                        request.actorId + "|" + std::to_string(request.tier));
                    snapshot.revision = 1;
                    snapshot.generatedDay = state_.world.day;
                    snapshot.signatureItemIds = loadout.signatureItemIds;
                    snapshot.uniformProfileId = definition.uniformProfileId;
                    state_.npcLoadoutStates[npc.persistentId] = std::move(snapshot);
                } else {
                    ensureNpcLoadoutSnapshot(npc);
                }
            } else if (!state_.npcLoadoutStates.contains(npc.persistentId)) {
                // Old saves: keep the existing gear exactly as-is and treat it
                // as pinned so later upgrades never reroll it.
                ensureNpcLoadoutSnapshot(npc);
            }
            // Important NPCs author a signature technique with the same
            // custom-technique machinery players use (Phase D).
            if (npc.character.customTechniques.empty() &&
                (!npc.combatStyleLevels.empty() || definition.realmTier >= 2)) {
                std::string bestStyleId;
                int bestLevel = definition.realmTier;
                for (const auto& [candidateId, level] : npc.combatStyleLevels) {
                    if (bestStyleId.empty() || level > bestLevel) {
                        bestStyleId = candidateId;
                        bestLevel = std::max(0, level);
                    }
                }
                const bool elementalStyle = bestStyleId == "fire" ||
                    bestStyleId == "water" || bestStyleId == "lightning";
                std::string elementId = elementalStyle ? bestStyleId : std::string{};
                if (elementId.empty())
                    for (const auto& [element, affinity] : npc.character.affinities)
                        if (affinity.currentValue >= 7.0) elementId = element;
                core::CustomTechniqueState signature;
                signature.id = "npc_custom_" + definition.id;
                signature.name = npc.character.name + " " +
                    (elementalStyle ? bestStyleId + " art" : "signature art");
                signature.role = "offense";
                signature.elementId = elementId;
                signature.description = "A technique authored by " +
                    npc.character.name + " through long practice.";
                signature.qiCost = 2.0 + bestLevel + definition.realmTier;
                signature.staminaCost = 4.0 + bestLevel;
                signature.speed = 1.0 + 0.05 * bestLevel;
                signature.physicalDamage = 6.0 + bestLevel * 3.0 +
                    definition.realmTier * 4.0;
                signature.soulDamage = elementalStyle ? 4.0 + bestLevel * 2.0 : 0.0;
                signature.rank = 1 + std::min(2, definition.realmTier);
                signature.actuationNode = "right_arm";
                signature.attributeXpPerHour = {{"strength", 0.6}, {"dexterity", 0.6}};
                npc.character.customTechniques.push_back(signature);
                if (std::find(npc.character.learnedCombatSkills.begin(),
                        npc.character.learnedCombatSkills.end(), signature.id) ==
                    npc.character.learnedCombatSkills.end())
                    npc.character.learnedCombatSkills.push_back(signature.id);
                core::TechniqueMasteryState mastery;
                mastery.techniqueId = signature.id;
                mastery.rank = signature.rank;
                mastery.sourceRank = signature.rank;
                mastery.masteryLevel = std::min(10, bestLevel);
                npc.character.techniqueMastery[signature.id] = mastery;
            }
            // Formation keepers carry teleport tokens for their destination.
            if (town.hasFormation) {
                const std::string tokenId = "teleport_token_" + town.id;
                const auto tokenIt = items_.items().find(tokenId);
                const bool keeper = definition.realmTier >= 2 ||
                    definition.occupation.find("Formation") != std::string::npos ||
                    definition.occupation.find("Steward") != std::string::npos;
                if (tokenIt != items_.items().end() && keeper &&
                    npc.character.inventory.stackFor(tokenId) == nullptr)
                    npc.character.inventory.add(tokenIt->second, 1);
            }
            // Personality drive (Phase M): authored override or derived.
            if (npc.drive.empty()) {
                std::string serviceType;
                for (const auto& building : town.buildings)
                    if (building.id == definition.buildingId)
                        serviceType = building.serviceType;
                npc.drive = !definition.drive.empty()
                    ? definition.drive
                    : systems::NpcMindEngine::deriveDrive(definition.occupation,
                          definition.realmTier, serviceType,
                          !npc.character.familyId.empty());
            }
        }
    }

    assignNpcHomes();

    // Service succession (Phase M3): dead keepers are replaced by a resident.
    for (const auto& town : data_.towns()) {
        for (const auto& building : town.buildings) {
            if (building.npcId.empty()) continue;
            const std::string key = town.id + ":" + building.id;
            const auto existing = state_.serviceKeeperOverrides.find(key);
            const std::string& currentKeeperId =
                existing == state_.serviceKeeperOverrides.end()
                    ? building.npcId : existing->second;
            const auto keeperIt = std::find_if(state_.world.npcs.begin(),
                state_.world.npcs.end(), [&currentKeeperId](const core::Npc& entry) {
                    return entry.persistentId == currentKeeperId;
                });
            if (keeperIt != state_.world.npcs.end() && keeperIt->alive) continue;
            for (const auto& candidate : state_.world.npcs) {
                if (!candidate.alive || candidate.settlementId != town.id ||
                    candidate.character.age < 18)
                    continue;
                bool alreadyKeeper = false;
                for (const auto& [usedKey, usedId] : state_.serviceKeeperOverrides) {
                    (void)usedKey;
                    if (usedId == candidate.persistentId) alreadyKeeper = true;
                }
                for (const auto& otherTown : data_.towns())
                    for (const auto& otherBuilding : otherTown.buildings)
                        if (otherBuilding.npcId == candidate.persistentId)
                            alreadyKeeper = true;
                if (!alreadyKeeper) {
                    state_.serviceKeeperOverrides[key] = candidate.persistentId;
                    break;
                }
            }
        }
    }
}

void GameSession::assignNpcHomes() {
    // Households: spouses share a roof, children follow a parent, and everyone
    // else is spread across the town's residences by a stable hash. This keeps
    // the map readable instead of stacking a whole town on one doorstep.
    const auto stableIndex = [](const std::string& id, std::size_t count) {
        std::uint64_t hash = 1469598103934665603ull;
        for (const unsigned char ch : id) {
            hash ^= ch;
            hash *= 1099511628211ull;
        }
        return count == 0 ? std::size_t{0} : static_cast<std::size_t>(hash % count);
    };
    for (const auto& town : data_.towns()) {
        std::vector<std::string> homes;
        for (const auto& building : town.buildings)
            if (building.serviceType == "residence") homes.push_back(building.id);
        if (homes.empty()) continue;

        std::vector<core::Npc*> residents;
        for (auto& npc : state_.world.npcs)
            if (npc.alive && npc.settlementId == town.id) residents.push_back(&npc);
        std::sort(residents.begin(), residents.end(),
            [](const core::Npc* a, const core::Npc* b) {
                return a->persistentId < b->persistentId;
            });

        std::unordered_map<std::string, std::string> household;
        for (core::Npc* npc : residents) {
            const std::string previousHome = npc->homeId;
            std::string home;
            const auto share = [&](const std::string& relativeId) {
                const auto found = household.find(relativeId);
                if (found != household.end()) home = found->second;
            };
            if (!npc->spouseId.empty()) share(npc->spouseId);
            if (home.empty() && !npc->fatherId.empty()) share(npc->fatherId);
            if (home.empty() && !npc->motherId.empty()) share(npc->motherId);
            if (home.empty()) home = homes[stableIndex(npc->persistentId, homes.size())];
            household[npc->persistentId] = home;
            npc->homeId = home;
            // Night schedules may already point at the old home; move them
            // with the household so the map does not show a stale doorstep.
            if (npc->currentLocationId.empty() || npc->currentLocationId == previousHome)
                npc->currentLocationId = home;
        }
    }
}

void GameSession::awardEnvironmentAttunement(double hours) {
    if (!std::isfinite(hours) || hours <= 0.0) return;
    const auto* biome = data_.biome(currentBiomeId());
    if (biome == nullptr || biome->attunement.empty()) return;
    auto& value = character().environmentAttunements[biome->attunement];
    value = std::clamp(value + hours * 0.05 *
        (1.0 + std::min(1.0, currentAmbientDensity() * 0.25)), 0.0, 10.0);
}

bool GameSession::discoverTargetInfo(const std::string& kind, const std::string& targetId,
                                     std::string& name, double& difficulty,
                                     std::vector<std::string>& facts,
                                     double& targetScore) const {
    targetScore = 0.0;
    if (kind == "npc") {
        const auto npc = std::find_if(state_.world.npcs.begin(), state_.world.npcs.end(),
            [&targetId](const core::Npc& entry) { return entry.persistentId == targetId; });
        if (npc == state_.world.npcs.end() || !npc->alive) return false;
        name = npc->character.name;
        difficulty = 20.0 + std::max(0, npc->realmTier) * 15.0;
        targetScore = perceptionEngine_.discoverScore(npc->character);
        facts.push_back("occupation: " + npc->occupation);
        facts.push_back("cultivation around tier " + std::to_string(npc->realmTier));
        if (!npc->combatStyleLevels.empty()) {
            std::string styles;
            for (const auto& [styleId, level] : npc->combatStyleLevels) {
                const auto* style = data_.combatStyle(styleId);
                if (!styles.empty()) styles += ", ";
                styles += (style ? style->name : styleId) + " " + std::to_string(level);
            }
            facts.push_back("styles: " + styles);
        }
        if (const auto* town = townEngine_.town(npc->settlementId)) {
            if (const auto* def = townEngine_.townNpc(*town, npc->persistentId)) {
                for (const auto& offer : def->methodOffers) {
                    if (const auto* method = data_.method(offer.methodId))
                        facts.push_back("teaches " + method->name);
                }
            }
        }
        return true;
    }
    if (kind == "item") {
        const auto item = items_.items().find(targetId);
        if (item == items_.items().end()) return false;
        name = item->second.name;
        difficulty = 20.0 + std::max(0, item->second.tier) * 10.0;
        facts.push_back("category: " + item->second.category);
        facts.push_back("value " + std::to_string(item->second.value) + " " +
            core::currencyName(item->second.currency));
        if (!item->second.elementId.empty()) facts.push_back("element: " + item->second.elementId);
        return true;
    }
    if (kind == "location") {
        const auto* location = data_.location(targetId);
        if (!location) return false;
        name = location->name;
        difficulty = 15.0 + location->ambientQi * 10.0;
        facts.push_back("kind: " + location->kind);
        for (const auto& [elementId, weight] : location->elementalLean)
            facts.push_back("leans " + elementId + " " + std::to_string(weight));
        return true;
    }
    if (kind == "method") {
        const auto* method = data_.method(targetId);
        if (!method) return false;
        name = method->name;
        difficulty = 20.0 + std::max(0, data_.gradeRank(method->grade)) * 10.0;
        facts.push_back("grade " + method->grade);
        for (const auto& tag : method->tags) facts.push_back("tag: " + tag);
        return true;
    }
    if (kind == "technique") {
        const auto resolved = techniqueProgression_.resolveTechnique(character(), targetId);
        if (!resolved) return false;
        name = resolved->name;
        difficulty = 15.0 + std::max(0, resolved->rank) * 15.0;
        facts.push_back("role " + resolved->role);
        if (!resolved->elementId.empty()) facts.push_back("element: " + resolved->elementId);
        facts.push_back("Qi cost " + std::to_string(resolved->qiCost));
        return true;
    }
    return false;
}

const registry::TownBuildingDefinition* GameSession::farmBuilding(
    const std::string& buildingId) const {
    for (const auto& town : data_.towns())
        for (const auto& building : town.buildings)
            if (building.id == buildingId && building.serviceType == "farm")
                return &building;
    return nullptr;
}

const registry::TownDefinition* GameSession::farmTown(
    const std::string& buildingId) const {
    for (const auto& town : data_.towns())
        for (const auto& building : town.buildings)
            if (building.id == buildingId && building.serviceType == "farm")
                return &town;
    return nullptr;
}

const registry::TownDefinition* GameSession::farmTargetTown(
    const std::string& targetId) const {
    if (farmBuilding(targetId) != nullptr) return farmTown(targetId);
    if (const auto* property = data_.property(targetId))
        return townEngine_.town(property->townId);
    return nullptr;
}

void GameSession::ensureExistingFarmShape(const std::string& targetId,
                                          core::FarmState& farm) {
    const auto* building = farmBuilding(targetId);
    const auto* property = building == nullptr ? data_.property(targetId) : nullptr;
    const auto* town = farmTargetTown(targetId);
    int width = 0;
    int height = 0;
    if (building != nullptr) {
        width = std::clamp(building->farmGridWidth, 1, 16);
        height = std::clamp(building->farmGridHeight, 1, 16);
    } else if (property != nullptr) {
        propertyFarmGridSize(*property, width, height);
        width = std::clamp(width, 1, 16);
        height = std::clamp(height, 1, 16);
    }
    if (width > 0 && height > 0 &&
        (farm.width != width || farm.height != height ||
         farm.cells.size() != static_cast<std::size_t>(width) *
             static_cast<std::size_t>(height))) {
        std::vector<core::FarmCellState> cells(
            static_cast<std::size_t>(width) * static_cast<std::size_t>(height));
        for (int y = 0; y < std::min(farm.height, height); ++y)
            for (int x = 0; x < std::min(farm.width, width); ++x) {
                const std::size_t oldIndex = static_cast<std::size_t>(y) *
                    static_cast<std::size_t>(farm.width) + static_cast<std::size_t>(x);
                const std::size_t newIndex = static_cast<std::size_t>(y) *
                    static_cast<std::size_t>(width) + static_cast<std::size_t>(x);
                if (oldIndex < farm.cells.size())
                    cells[newIndex] = farm.cells[oldIndex];
            }
        farm.width = width;
        farm.height = height;
        farm.cells = std::move(cells);
    }
    if (farm.townId.empty()) {
        if (property != nullptr) farm.townId = property->townId;
        else if (town != nullptr) farm.townId = town->id;
    }
}

void GameSession::transferLegacyPropertyFarm(const std::string& propertyId,
                                             core::OwnedPropertyState& owned,
                                             core::FarmState& farm) {
    (void)propertyId;
    if (!owned.farmCropId.empty() && !farm.cells.empty()) {
        bool alreadyHasCrop = false;
        for (const auto& cell : farm.cells)
            if (!cell.cropItemId.empty()) {
                alreadyHasCrop = true;
                break;
            }
        if (!alreadyHasCrop) {
            const auto* crop = data_.farmCrop(owned.farmCropId);
            auto& first = farm.cells.front();
            const double soilFertility = std::max(first.fertility, 60.0);
            first = core::FarmCellState{};
            first.fertility = std::clamp(soilFertility, 20.0, 100.0);
            first.moisture = 60.0;
            if (crop != nullptr) {
                const long long plantedDay = std::max(0LL, owned.farmPlantedDay);
                const long long defaultReadyDay = plantedDay +
                    std::max(1LL, static_cast<long long>(std::ceil(crop->baseGrowDays)));
                const long long readyDay = owned.farmReadyDay > 0
                    ? owned.farmReadyDay : defaultReadyDay;
                const long long span = std::max(1LL, readyDay - plantedDay);
                const long long elapsed = std::max(0LL, state_.world.day - plantedDay);
                first.cropItemId = crop->id;
                first.seedItemId = crop->seedItemId;
                first.plantedDay = plantedDay;
                first.growth = std::clamp(static_cast<double>(elapsed) /
                    static_cast<double>(span), 0.0, 1.0);
                if (state_.world.day >= readyDay || first.growth >= 1.0) {
                    first.growth = 1.0;
                    first.stage = core::FarmStage::Ready;
                } else if (first.growth > 0.0) {
                    first.stage = farmSystem_.stageForGrowth(first.growth);
                } else {
                    first.stage = core::FarmStage::Seeded;
                }
            } else {
                first.stage = core::FarmStage::Tilled;
            }
        }
    }
    owned.farmCropId.clear();
    owned.farmPlantedDay = -1;
    owned.farmReadyDay = 0;
}

core::FarmState& GameSession::ensureFarm(const std::string& targetId) {
    auto [it, inserted] = state_.farms.try_emplace(targetId);
    const auto* building = farmBuilding(targetId);
    const auto* property = building == nullptr ? data_.property(targetId) : nullptr;
    if (inserted) {
        const auto* town = farmTargetTown(targetId);
        int width = 6;
        int height = 4;
        if (building != nullptr) {
            width = building->farmGridWidth;
            height = building->farmGridHeight;
        } else if (property != nullptr) {
            propertyFarmGridSize(*property, width, height);
        }
        const double ambient = town != nullptr ? town->ambientQi : 0.0;
        const std::string townId = property != nullptr ? property->townId
            : (town != nullptr ? town->id : std::string{});
        it->second = farmSystem_.makeFarm(targetId, townId, width, height, ambient);
    } else {
        ensureExistingFarmShape(targetId, it->second);
    }
    if (property != nullptr) {
        if (const auto ownedIt = state_.ownedProperties.find(targetId);
            ownedIt != state_.ownedProperties.end())
            transferLegacyPropertyFarm(targetId, ownedIt->second, it->second);
    }
    return it->second;
}

core::FarmState* GameSession::farmForTarget(const std::string& targetId) {
    if (farmBuilding(targetId) != nullptr) return &ensureFarm(targetId);
    if (data_.property(targetId) == nullptr) return nullptr;
    const auto ownedIt = state_.ownedProperties.find(targetId);
    if (ownedIt == state_.ownedProperties.end() ||
        !ownedIt->second.hasReadyFacility("farm_plot", state_.world.day))
        return nullptr;
    return &ensureFarm(targetId);
}

core::FarmState* GameSession::farmForBuilding(const std::string& buildingId) {
    return farmForTarget(buildingId);
}

const core::FarmState* GameSession::farm(const std::string& targetId) const {
    const auto found = state_.farms.find(targetId);
    return found == state_.farms.end() ? nullptr : &found->second;
}

std::string GameSession::farmTargetName(const std::string& targetId) const {
    if (const auto* building = farmBuilding(targetId)) return building->name;
    const auto* property = data_.property(targetId);
    if (property == nullptr) return {};
    const auto ownedIt = state_.ownedProperties.find(targetId);
    if (ownedIt == state_.ownedProperties.end() ||
        !ownedIt->second.hasReadyFacility("farm_plot", state_.world.day))
        return {};
    return property->name + " Farm Plot";
}

bool GameSession::canWorkFarm(const std::string& targetId, std::string* reason) const {
    const auto fail = [reason](const char* message) {
        if (reason != nullptr) *reason = message;
        return false;
    };
    if (targetId.empty()) return fail("Choose a farm to work.");
    if (farmBuilding(targetId) != nullptr) {
        const auto* currentTown = townEngine_.town(state_.currentTownId);
        if (currentTown == nullptr ||
            townEngine_.townBuilding(*currentTown, targetId) == nullptr)
            return fail("Farm work belongs to a farm in your current town.");
        if (reason != nullptr) reason->clear();
        return true;
    }
    const auto* property = data_.property(targetId);
    const auto ownedIt = state_.ownedProperties.find(targetId);
    if (property == nullptr || ownedIt == state_.ownedProperties.end())
        return fail("Farm work belongs to a farm building or owned land farm plot.");
    if (!ownedIt->second.hasReadyFacility("farm_plot", state_.world.day))
        return fail("A ready farm plot is required on that property.");
    if (!atProperty(targetId))
        return fail("Be at the property to work its farm.");
    if (reason != nullptr) reason->clear();
    return true;
}

const registry::ActivityDefinition* GameSession::activityDefinition(
    const std::string& id) const {
    const auto found = std::find_if(data_.activities().begin(), data_.activities().end(),
        [&id](const registry::ActivityDefinition& activity) { return activity.id == id; });
    return found == data_.activities().end() ? nullptr : &*found;
}

int GameSession::contractSalaryFor(const registry::ActivityDefinition& activity) const {
    if (activity.salaryPerShift > 0.0)
        return static_cast<int>(std::lround(activity.salaryPerShift));
    const int hours = std::max(1, activity.shiftEndHour - activity.shiftStartHour);
    return static_cast<int>(std::lround(activity.goldRewardPerHour * hours));
}

std::string GameSession::jobPlaceId(const core::Command& command) const {
    if (!command.buildingId.empty()) return command.buildingId;
    if (!command.locationId.empty()) return command.locationId;
    return state_.currentLocationId.empty() ? state_.currentTownId : state_.currentLocationId;
}

bool GameSession::jobReservesPlayerSlot(const std::string& jobId,
                                        const std::string& buildingId) const {
    const std::string key = state_.currentTownId + ":" + buildingId + ":" + jobId;
    return (systems::LootEngine::seedFor(key, 0, 71) % 2) == 0;
}

int GameSession::jobStaffCount(const std::string& jobId,
                               const std::string& buildingId) const {
    int count = 0;
    for (const auto& npc : state_.world.npcs) {
        if (!npc.alive || npc.settlementId != state_.currentTownId) continue;
        if (npc.jobId == jobId && npc.workplaceId == buildingId) ++count;
    }
    return count;
}

bool GameSession::dailyJobWorkedToday(const std::string& jobId,
                                      const std::string& buildingId) const {
    const std::string place = buildingId.empty()
        ? (state_.currentLocationId.empty() ? state_.currentTownId : state_.currentLocationId)
        : buildingId;
    const auto found = state_.dailyJobLastWorked.find(
        state_.currentTownId + ":" + place + ":" + jobId);
    return found != state_.dailyJobLastWorked.end() &&
        found->second == state_.world.day;
}

void GameSession::finishContractShift(bool completed) {
    if (!state_.activity.contractShift || state_.activity.contractPaid) return;
    state_.activity.contractPaid = true;
    const int total = std::max(1, state_.activity.totalHours);
    const int done = std::clamp(state_.activity.completedHours, 0, total);
    const int salary = state_.activity.contractSalary > 0
        ? state_.activity.contractSalary
        : [&] {
            const auto* definition = activityDefinition(state_.activity.contractJobId);
            return definition != nullptr ? contractSalaryFor(*definition) : 0;
        }();
    const int pay = completed ? salary
        : static_cast<int>(std::lround(
            static_cast<double>(salary) * done / static_cast<double>(total)));
    if (!state_.playerJob.active ||
        state_.playerJob.jobId != state_.activity.contractJobId) {
        return;
    }
    if (pay > 0) {
        core::credit(character(), {pay, core::Currency::Gold});
        auto& treasury = state_.townTreasury[state_.playerJob.townId];
        treasury = std::max<long long>(0, treasury - pay);
        recordEvent(core::DomainEventType::Item,
            "Shift pay: " + std::to_string(pay) + " gold" +
            (completed ? "." : " (prorated)."));
    }
    state_.playerJob.lastShiftDay = state_.world.day;
    state_.playerJob.standing = std::clamp(
        state_.playerJob.standing + (completed ? 2 : -3), 0, 100);
    if (completed) {
        state_.playerJob.missedShifts = 0;
    }
}

void GameSession::setSaveSlot(int slot) {
    saveSlot_ = std::clamp(slot, 1, 3);
    std::string base = defaultSavePath();
    const std::size_t slash = base.find_last_of("/\\");
    const std::string directory = slash == std::string::npos ? std::string{} :
        base.substr(0, slash + 1);
    savePath_ = directory + "slot" + std::to_string(saveSlot_) + ".json";
}

const core::Npc* GameSession::findHeirNpc() const {
    // A written will names the heir: highest allocation wins.
    const core::Npc* willed = nullptr;
    int bestPercent = 0;
    for (const auto& npc : state_.world.npcs) {
        if (!npc.alive || npc.character.age < balance_.character.marriageAge) continue;
        const auto allocation = state_.character.willPercent.find(npc.persistentId);
        if (allocation != state_.character.willPercent.end() &&
            allocation->second > bestPercent) {
            bestPercent = allocation->second;
            willed = &npc;
        }
    }
    if (willed != nullptr) return willed;
    if (state_.character.familyId.empty()) return nullptr;
    const core::Npc* best = nullptr;
    for (const auto& npc : state_.world.npcs) {
        if (!npc.alive) continue;
        if (npc.character.familyId != state_.character.familyId) continue;
        if (npc.character.age < 16) continue;
        if (best == nullptr || npc.character.age > best->character.age) best = &npc;
    }
    return best;
}

bool GameSession::hasEligibleHeir() const {
    if (findHeirNpc() != nullptr) return true;
    return state_.deathCause == "old age";
}

std::string GameSession::pendingHeirName() const {
    if (!state_.pendingHeirId.empty()) {
        if (const auto* heir = npc(state_.pendingHeirId)) return heir->character.name;
    }
    return state_.deathCause == "old age" ? "a named successor" : std::string{};
}

bool GameSession::continueAsHeir() {
    if (!state_.deathPending) return false;
    cancelTownWalk();
    const core::Character deceased = state_.character;
    core::Character heir;
    bool fromNpc = false;
    if (!state_.pendingHeirId.empty()) {
        const auto npcIt = std::find_if(state_.world.npcs.begin(), state_.world.npcs.end(),
            [this](const core::Npc& entry) {
                return entry.persistentId == state_.pendingHeirId;
            });
        if (npcIt != state_.world.npcs.end() && npcIt->alive) {
            heir = npcIt->character;
            state_.world.npcs.erase(npcIt);
            fromNpc = true;
        }
    }
    if (!fromNpc) {
        heir = generator().generate(deceased.raceId, deceased.subraceId,
            deceased.backgroundId,
            static_cast<unsigned>(rng_() & 0xffffffffull));
        heir.age = 18 + rng_.rangeInt(0, 15);
        heir.lifeStage = "adult";
    }
    heir.injuries.clear();
    // A written will sets the heir's share; the default first-form split is half.
    int sharePercent = 50;
    if (const auto allocation = deceased.willPercent.find(state_.pendingHeirId);
        allocation != deceased.willPercent.end())
        sharePercent = std::clamp(allocation->second, 0, 100);
    // Estate division: named bequests to other living siblings/kin are paid
    // from the deceased's liquid estate, while residue stays with the heir.
    struct KinBequest {
        std::string npcId;
        std::string name;
        int percent{0};
    };
    std::vector<KinBequest> kinBequests;
    int allocatedToOthers = 0;
    if (!deceased.willPercent.empty()) {
        for (const auto& [npcId, pct] : deceased.willPercent) {
            if (npcId == state_.pendingHeirId || pct <= 0) continue;
            if (allocatedToOthers + pct > 100) continue;
            auto kinIt = std::find_if(state_.world.npcs.begin(), state_.world.npcs.end(),
                [&npcId](const core::Npc& entry) { return entry.persistentId == npcId; });
            if (kinIt == state_.world.npcs.end() || !kinIt->alive) continue;
            kinBequests.push_back({npcId, kinIt->character.name, pct});
            allocatedToOthers += pct;
        }
    }
    const int explicitHeirShare = [&] {
        if (deceased.willPercent.empty()) return sharePercent;
        const auto allocation = deceased.willPercent.find(state_.pendingHeirId);
        if (allocation == deceased.willPercent.end()) return 0;
        return std::clamp(allocation->second, 0, 100);
    }();
    // With no competing kin bequest the named share is paid as written; when
    // kin are also remembered, the heir keeps explicit share or the residue.
    const int heirPercent = deceased.willPercent.empty()
        ? sharePercent
        : (allocatedToOthers == 0
            ? std::clamp(explicitHeirShare, 0, 100)
            : std::clamp(std::max(explicitHeirShare, 100 - allocatedToOthers), 0, 100));
    core::setGoldCoins(heir, std::max(0, deceased.goldCoins * heirPercent / 100));
    heir.spiritStones = std::max(0, deceased.spiritStones * heirPercent / 100);
    heir.fame = std::max(0, deceased.fame * heirPercent / 100);
    heir.notoriety = deceased.notoriety;
    // Pay sibling/kin bequests before moving the character into the heir.
    std::vector<std::string> siblingReactions;
    for (const auto& bequest : kinBequests) {
        for (auto& kin : state_.world.npcs) {
            if (kin.persistentId != bequest.npcId || !kin.alive) continue;
            core::credit(kin.character, {std::max(0,
                deceased.goldCoins * bequest.percent / 100), core::Currency::Gold});
            const bool isSibling = std::find(deceased.childIds.begin(),
                deceased.childIds.end(), bequest.npcId) != deceased.childIds.end() ||
                (!deceased.familyId.empty() &&
                 kin.character.familyId == deceased.familyId);
            if (!isSibling) break;
            const int favor = state_.npcFavor[bequest.npcId];
            if (bequest.percent <= 0) {
                state_.npcFavor[bequest.npcId] = favor - 12;
                siblingReactions.push_back(bequest.name + " was left out and resents the heir");
            } else if (bequest.percent < heirPercent) {
                state_.npcFavor[bequest.npcId] = favor - 5;
                siblingReactions.push_back(bequest.name + " received " +
                    std::to_string(bequest.percent) + "% and covets the larger share");
            } else {
                state_.npcFavor[bequest.npcId] = favor + 6;
                siblingReactions.push_back(bequest.name + " received " +
                    std::to_string(bequest.percent) + "% and accepts the will");
            }
            kin.rememberedEvents.push_back("Estate of " + deceased.name +
                " settled: " + std::to_string(bequest.percent) + "% bequest.");
            break;
        }
    }
    // Siblings explicitly omitted from a will also react after the estate
    // passes, creating lasting favor consequences.
    if (!deceased.willPercent.empty() && !deceased.familyId.empty()) {
        for (auto& kin : state_.world.npcs) {
            if (!kin.alive || kin.persistentId == state_.pendingHeirId) continue;
            if (std::find(deceased.childIds.begin(), deceased.childIds.end(),
                    kin.persistentId) == deceased.childIds.end()) continue;
            if (deceased.willPercent.contains(kin.persistentId)) continue;
            state_.npcFavor[kin.persistentId] -= 12;
            kin.rememberedEvents.push_back("Omitted from " + deceased.name + "'s will.");
            siblingReactions.push_back(kin.character.name +
                " was omitted from the will and resents the heir");
        }
    }
    const std::string heirName = heir.name;
    state_.character = std::move(heir);
    state_.activity = core::ActivityState{};
    state_.currentLocationId.clear();
    state_.deathPending = false;
    state_.deathCause.clear();
    state_.pendingHeirId.clear();
    state_.checkpoint = {true, state_.character, state_.crafting};
    ensureInventoryInstances();
    needsEngine_.refreshCondition(state_.character);
    recordEvent(core::DomainEventType::World,
        heirName + " inherits the estate of " + deceased.name +
        " (" + std::to_string(heirPercent) + "% share" +
        (allocatedToOthers > 0 ? ", " + std::to_string(allocatedToOthers) +
            "% in kin bequests" : std::string{}) + ").");
    for (const auto& reaction : siblingReactions)
        recordEvent(core::DomainEventType::World, "Sibling consequence: " + reaction + ".");
    std::string ignoredMessage;
    save(ignoredMessage);
    return true;
}

bool GameSession::restoreCheckpoint() {
    if (!state_.checkpoint.has) return false;
    cancelTownWalk();
    state_.deathPending = false;
    state_.deathCause.clear();
    state_.pendingHeirId.clear();
    state_.character = state_.checkpoint.character;
    // Remembered-information catalog (Phase K): recipes follow the
    // checkpoint; world knowledge (sites, visited ground) persists.
    state_.crafting = state_.checkpoint.crafting;
    state_.exhaustionStrikes = 0;
    state_.activity = core::ActivityState{};
    ensureInventoryInstances();
    needsEngine_.refreshCondition(state_.character);
    return true;
}

bool GameSession::handleLethalDeath(const std::string& cause) {
    if (!state_.hasCharacter) return false;
    if (state_.deathPending) return true;
    cancelTownWalk();
    recordEvent(core::DomainEventType::World,
        state_.character.name + " has died (" + cause + ").");
    {
        std::string safeName;
        for (char ch : state_.character.name)
            safeName += (std::isalnum(static_cast<unsigned char>(ch)) || ch == '-' ||
                ch == '_') ? ch : '_';
        if (safeName.empty()) safeName = "cultivator";
        std::string directory = savePath_;
        const auto slash = directory.find_last_of("/\\");
        directory = slash == std::string::npos ? std::string{} : directory.substr(0, slash + 1);
        std::ofstream output(directory + "legacy_" + safeName + "_" +
            std::to_string(state_.world.day) + ".json");
        if (output) {
            int completedQuests = 0;
            for (const auto& [questId, questState] : state_.quests)
                if (questState.stage == 2) ++completedQuests;
            output << "{\n  \"name\": \"" << state_.character.name << "\",\n"
                << "  \"cause\": \"" << cause << "\",\n"
                << "  \"day\": " << state_.world.day << ",\n"
                << "  \"age\": " << state_.character.age << ",\n"
                << "  \"realm\": \"" << state_.character.cultivation.realmId << "\",\n"
                << "  \"goldCoins\": " << state_.character.goldCoins << ",\n"
                << "  \"spiritStones\": " << state_.character.spiritStones << ",\n"
                << "  \"properties\": " << state_.ownedProperties.size() << ",\n"
                << "  \"questsCompleted\": " << completedQuests << "\n}\n";
        }
    }
    if (!state_.hardcoreMode) {
        const core::Npc* heir = findHeirNpc();
        if (heir != nullptr || cause == "old age") {
            state_.deathPending = true;
            state_.deathCause = cause;
            state_.pendingHeirId = heir != nullptr ? heir->persistentId : std::string{};
            recordEvent(core::DomainEventType::World,
                "An heir stands ready to speak for the estate.");
            return true;
        }
    }
    const bool permadeath = state_.hardcoreMode || cause == "old age" ||
        !state_.checkpoint.has ||
        state_.checkpoint.character.age >= state_.checkpoint.character.maximumLifespan;
    std::error_code ignored;
    if (!permadeath) {
        if (restoreCheckpoint()) {
            std::string ignoredMessage;
            save(ignoredMessage);
            recordEvent(core::DomainEventType::World,
                state_.character.name + " wakes at the last settlement checkpoint.");
            return true;
        }
    }
    std::filesystem::remove(savePath_, ignored);
    state_.hasCharacter = false;
    return false;
}

std::string GameSession::applyNpcAttackOutcome(const std::string& npcId, bool won) {
    auto npcIt = std::find_if(state_.world.npcs.begin(), state_.world.npcs.end(),
        [&npcId](const core::Npc& entry) { return entry.persistentId == npcId; });
    if (npcIt == state_.world.npcs.end()) return "They are gone.";
    const std::string victimName = npcIt->character.name;
    const bool named = npcIt->persistentId.rfind("born_", 0) != 0;
    if (won) {
        npcIt->alive = false;
        {
            const std::string kinIds[] = {npcIt->spouseId, npcIt->fatherId,
                npcIt->motherId};
            for (const auto& kinId : kinIds) {
                if (kinId.empty() || kinId == "player") continue;
                for (auto& kin : state_.world.npcs) {
                    if (kin.persistentId != kinId || !kin.alive) continue;
                    state_.npcFavor[kinId] -= 20;
                    systems::SocietyEngine::recordRelationshipEvent(
                        kin.character.society, "player", "hostile",
                        victimName + " was killed by you");
                }
            }
        }
        if (npcIt->spouseId == "player") character().spouseId.clear();
        else if (!npcIt->spouseId.empty()) {
            for (auto& other : state_.world.npcs)
                if (other.persistentId == npcIt->spouseId) other.spouseId.clear();
        }
        if (named) awardNpcInventoryPile(*npcIt);
        else awardBackgroundLootPile(*npcIt);
        character().notoriety += named ? 40 : 15;
        // Witnesses: a public killing turns the town against you, and those
        // who saw it scatter. Pursuit decides whether the alarm is raised.
        int witnesses = 0;
        state_.witnessPursuit = {};
        for (auto& witness : state_.world.npcs) {
            if (!witness.alive || witness.persistentId == npcId) continue;
            if (witness.settlementId != state_.currentTownId) continue;
            ++witnesses;
            state_.npcFavor[witness.persistentId] -= 10;
            systems::SocietyEngine::recordRelationshipEvent(witness.character.society,
                "player", "witnessed", "Saw you kill " + victimName);
            rememberNpcEvent(witness.persistentId, "saw you kill " + victimName);
            state_.witnessPursuit.fleeingNpcIds.push_back(witness.persistentId);
        }
        if (witnesses > 0) {
            state_.witnessPursuit.active = true;
            state_.witnessPursuit.townId = state_.currentTownId;
            state_.witnessPursuit.day = state_.world.day;
            character().notoriety += std::min(30, witnesses * 3);
            recordChronicle("danger", std::to_string(witnesses) +
                " witness(es) saw the killing in town and scatter.", 2);
            return victimName + " is dead. " + std::to_string(witnesses) +
                " witness(es) scatter - pursue them before they raise the alarm.";
        }
        return victimName + " is dead. Notoriety rises; their possessions await "
            "in a loot pile.";
    }
    core::Injury injury;
    injury.id = "npc_fight_injury_" + std::to_string(state_.world.day) + "_" +
        std::to_string(character().injuries.size() + 1);
    injury.type = "beaten";
    injury.anatomyNode = "torso";
    injury.severity = core::InjurySeverity::Minor;
    injury.healingHoursRemaining = balance_.injury.minorHealingHours;
    injury.totalHealingHours = balance_.injury.minorHealingHours;
    injury.description = "Beaten by " + victimName + ".";
    character().injuries.push_back(std::move(injury));
    const int goldLoss = std::max(0, character().goldCoins / 10);
    if (goldLoss > 0) core::pay(character(), {goldLoss, core::Currency::Gold});
    return victimName + " beats you down and takes " + std::to_string(goldLoss) + " gold.";
}

core::Character GameSession::materializeBackgroundOpponent(
    const systems::BackgroundNpc& npc) {
    core::Character opponent = generator().generate(
        "human", "common_human", data_.backgrounds().front().id,
        static_cast<unsigned>(systems::stableSeed("bg|" + npc.id) & 0xffffffffull));
    opponent.name = npc.name;
    const double scale = 1.0 + 0.15 * static_cast<double>(npc.realmTier);
    for (auto& [attributeId, attributeState] : opponent.attributes) {
        (void)attributeId;
        attributeState.value *= scale;
    }
    opponent.cultivation.realmRank = npc.realmTier;
    if (npc.realmTier >= 0 &&
        npc.realmTier < static_cast<int>(data_.realms().size()))
        opponent.cultivation.realmId =
            data_.realms()[static_cast<std::size_t>(npc.realmTier)].id;
    for (const auto& [styleId, level] : npc.combatStyleLevels)
        opponent.combatStyles[styleId].experience =
            std::max(opponent.combatStyles[styleId].experience, level * 20.0);
    const std::string budgetId = !npc.itemBudgetId.empty()
        ? npc.itemBudgetId
        : loadoutGenerator_.defaultBudgetForRole(npc.roleId, npc.realmTier);
    if (!budgetId.empty()) {
        systems::NpcLoadoutRequest request;
        request.actorId = npc.id;
        request.seedKey = "bg|" + npc.townId + "|" + npc.id;
        request.tier = npc.realmTier;
        request.budgetId = budgetId;
        for (const auto& role : data_.populace().roles)
            if (role.id == npc.roleId) {
                request.uniformProfileId = role.uniformProfileId;
                break;
            }
        const auto loadout = loadoutGenerator_.generate(opponent, request);
        loadoutGenerator_.applyLoadout(opponent, loadout);
    }
    return opponent;
}

std::string GameSession::applyBackgroundNpcAttackOutcome(const std::string& bgId,
                                                         bool won) {
    const auto bg = findBackgroundNpc(bgId);
    if (!bg.has_value()) return "They are gone.";
    if (won) {
        state_.backgroundNpcDead[bg->townId][bgId] = state_.world.day;
        character().notoriety += 12;
        std::string suffix;
        const core::Character opponent = materializeBackgroundOpponent(*bg);
        if (!bg->lootTableId.empty() && data_.lootTable(bg->lootTableId) != nullptr) {
            awardLootPile(bg->lootTableId, bg->name, "npc");
            appendEquippedLoot(opponent);
            suffix = " Their possessions await in a loot pile.";
        } else {
            const int gold = rng_.rangeInt(std::max(0, bg->wealthMin),
                                           std::max(bg->wealthMin, bg->wealthMax));
            if (gold > 0) {
                core::credit(character(), {gold, core::Currency::Gold});
                suffix = " You take " + std::to_string(gold) + " gold.";
            }
            appendEquippedLoot(opponent);
        }
        if (!bg->organizationId.empty()) {
            // Single documented org consequence: the org's known members
            // think less of you (-5 favor each).
            for (const auto& member : state_.world.npcs)
                if (member.alive &&
                    systems::OrganizationSystem::membership(
                        member.character, bg->organizationId) != nullptr)
                    state_.npcFavor[member.persistentId] -= 5;
        }
        if (const auto* town = townEngine_.town(bg->townId); town != nullptr)
            recordChronicle("danger",
                            bg->name + " was killed by you in " + town->name + ".", 2);
        return bg->name + " is dead. Notoriety rises." + suffix;
    }
    core::Injury injury;
    injury.id = "bg_fight_injury_" + std::to_string(state_.world.day) + "_" +
        std::to_string(character().injuries.size() + 1);
    injury.type = "beaten";
    injury.anatomyNode = "torso";
    injury.severity = core::InjurySeverity::Minor;
    injury.healingHoursRemaining = balance_.injury.minorHealingHours;
    injury.totalHealingHours = balance_.injury.minorHealingHours;
    injury.description = "Beaten by " + bg->name + ".";
    character().injuries.push_back(std::move(injury));
    const int goldLoss = std::max(0, character().goldCoins / 10);
    if (goldLoss > 0) core::pay(character(), {goldLoss, core::Currency::Gold});
    return bg->name + " beats you down and takes " + std::to_string(goldLoss) +
        " gold.";
}

std::string GameSession::applyWildBeastAttackOutcome(const std::string& actorId,
                                                     const std::string& placeId,
                                                     bool won) {
    const auto beast = findWildBeast(actorId);
    if (!beast.has_value()) return "It is gone.";
    if (won) {
        state_.wildBeastKills[placeId][actorId] = state_.world.day;
        if (const auto* profile = data_.enemy(beast->profileId); profile != nullptr)
            awardLootPile(profile->lootTableId, beast->name, profile->kind);
        if (beast->kind == "beast" || beast->kind == "spirit_beast") {
            character().fame += 1;
            state_.townPulse[state_.currentTownId].pendingBeastBounties += 1;
        }
        return beast->name + " is down. Its loot awaits.";
    }
    core::Injury injury;
    injury.id = "beast_fight_injury";
    injury.type = "beast_fight_injury";
    injury.anatomyNode = "torso";
    injury.severity = core::InjurySeverity::Minor;
    injury.healingHoursRemaining = balance_.injury.minorHealingHours;
    injury.totalHealingHours = balance_.injury.minorHealingHours;
    injury.description = "Hurt fighting " + beast->name + ".";
    character().injuries.push_back(std::move(injury));
    return beast->name + " drives you off, wounded.";
}

void GameSession::queuePendingBattle(core::Character opponent, const std::string& kind,
                                     const std::string& profileId,
                                     const std::string& npcId) {
    pendingBattle_ = {};
    pendingBattle_.active = true;
    pendingBattle_.opponentName = opponent.name;
    pendingBattle_.opponent = std::move(opponent);
    pendingBattle_.kind = kind;
    pendingBattle_.profileId = profileId;
    pendingBattle_.townId = state_.currentTownId;
    pendingBattle_.npcId = npcId;
    if (const auto pulseIt = state_.townPulse.find(state_.currentTownId);
        pulseIt != state_.townPulse.end())
        pendingBattle_.severity = std::max(1, pulseIt->second.eventSeverity);
}

void GameSession::configurePendingGroup(
        std::vector<systems::EncounterUnitInput> enemies,
        const std::string& enemyFormation, const std::string& archetype,
        const std::string& terrain, const std::string& weather) {
    if (!pendingBattle_.active || enemies.empty()) return;
    pendingBattle_.groupEnemies = std::move(enemies);
    pendingBattle_.enemyFormation = enemyFormation.empty() ? "none" : enemyFormation;
    pendingBattle_.groupArchetype = archetype.empty()
        ? pendingBattle_.kind : archetype;
    pendingBattle_.terrain = terrain.empty() ? "arena" : terrain;
    pendingBattle_.weather = weather.empty() ? "clear" : weather;
    pendingBattle_.terrainModifier = systems::EncounterEngine::defaultTerrainModifier(
        pendingBattle_.terrain, pendingBattle_.weather);
}

void GameSession::beginPendingBattleDuel() {
    if (!pendingBattle_.active) return;
    sparringSetup_ = {};
    sparringSetup_.valid = true;
    sparringSetup_.duel = true;
    // Unique signature so the sparring screen re-initializes for each duel.
    sparringSetup_.trainerId = "duel_" + std::to_string(++duelSerial_);
    sparringSetup_.trainerName = pendingBattle_.opponentName;
    sparringSetup_.aiTier = core::CombatAITier::Trained;
    pendingBattle_.manualGroupLead = !pendingBattle_.groupEnemies.empty();
}

void GameSession::autoResolvePendingBattle() {
    if (!pendingBattle_.active) return;
    if (pendingBattleIsGroup()) {
        // Group battles always run through EncounterEngine; the bool argument
        // is ignored for non-manual group resolution.
        resolvePendingBattle(true, 0);
        return;
    }
    core::Character opponent = pendingBattle_.opponent;
    int rounds = 0;
    const bool won = runAutoBout(opponent, rounds);
    resolvePendingBattle(won, rounds);
}

void GameSession::resolvePendingBattle(bool won, int rounds) {
    (void)rounds;
    if (!pendingBattle_.active) return;
    std::vector<std::string> groupSignatureDrops;
    int groupRounds = 0;
    int groupDefeated = 0;
    bool groupBattle = false;
    if (!pendingBattle_.groupEnemies.empty()) {
        groupBattle = true;
        systems::EncounterSetup setup;
        setup.archetype = pendingBattle_.groupArchetype.empty()
            ? (pendingBattle_.kind.empty() ? std::string{"bandit"}
                                           : pendingBattle_.kind)
            : pendingBattle_.groupArchetype;
        setup.terrain = pendingBattle_.terrain;
        setup.weather = pendingBattle_.weather;
        setup.terrainModifier = pendingBattle_.terrainModifier > 0.0
            ? pendingBattle_.terrainModifier
            : systems::EncounterEngine::defaultTerrainModifier(
                setup.terrain, setup.weather);
        setup.playerFormation = "wedge";
        setup.enemyFormation = pendingBattle_.enemyFormation;
        setup.bossPhases = pendingBattle_.bossPhases;
        setup.seed = systems::LootEngine::seedFor(
            "group|" + pendingBattle_.kind + "|" + pendingBattle_.opponentName +
                "|" + std::to_string(state_.world.day),
            state_.world.day,
            static_cast<unsigned>(state_.hoursIntoDay * 100.0) + duelSerial_);
        std::vector<systems::EncounterUnitInput> units = pendingBattle_.groupEnemies;
        if (pendingBattle_.manualGroupLead) {
            if (won) {
                // The player already defeated the lead in the manual duel.
                if (!units.empty()) units.erase(units.begin());
            } else {
                units.clear();
            }
        }
        if (units.empty()) {
            // Single-unit group (or manual lead only): keep the duel result.
            groupSignatureDrops.clear();
        } else {
            for (auto& unit : units) setup.enemies.push_back(std::move(unit));
            const auto outcome = resolveGroupEncounter(setup);
            won = outcome.playerWon ||
                (outcome.nonLethalYield && !outcome.playerDied);
            groupRounds = outcome.rounds;
            groupDefeated = outcome.enemiesDefeated;
            groupSignatureDrops = outcome.signatureDrops;
            for (const auto& line : outcome.log)
                if (!line.empty())
                    recordEvent(core::DomainEventType::World, line);
        }
    }
    const std::string kind = pendingBattle_.kind;
    const std::string profileId = pendingBattle_.profileId;
    const std::string opponentName = pendingBattle_.opponentName;
    const std::string townId = pendingBattle_.townId.empty()
        ? state_.currentTownId : pendingBattle_.townId;
    const std::string npcId = pendingBattle_.npcId;
    const std::string actorId = pendingBattle_.actorId;
    const std::string placeId = pendingBattle_.placeId;
    const std::string siteId = pendingBattle_.siteId;
    const int roomIndex = pendingBattle_.roomIndex;
    const bool darkPenalty = pendingBattle_.darkPenalty;
    const bool highTier = pendingBattle_.highTier;
    const int packRemaining = pendingBattle_.packRemaining;
    const std::string enemyProfileId = pendingBattle_.enemyProfileId;
    const int severity = pendingBattle_.severity;
    const core::Character opponentCharacter = pendingBattle_.opponent;
    pendingBattle_ = {};
    if (groupBattle && won && !groupSignatureDrops.empty()) {
        for (const auto& itemId : groupSignatureDrops)
            if (items_.items().contains(itemId))
                addGatheredLoot(itemId, 1, "Encounter spoils");
    }
    if (groupBattle && won && groupDefeated > 0 && groupRounds > 0) {
        recordEvent(core::DomainEventType::World,
            "Group battle resolved in " + std::to_string(groupRounds) +
                " round(s); " + std::to_string(groupDefeated) + " foe(s) defeated.");
    }
    if (kind == "npc") {
        recordEvent(core::DomainEventType::World,
            applyNpcAttackOutcome(npcId, won));
        return;
    }
    if (kind == "background_npc") {
        recordEvent(core::DomainEventType::World,
            applyBackgroundNpcAttackOutcome(actorId, won));
        return;
    }
    if (kind == "wild_beast") {
        recordEvent(core::DomainEventType::World,
            applyWildBeastAttackOutcome(actorId, placeId, won));
        return;
    }
    if (kind == "wild_lair") {
        const std::string areaId = placeId.empty()
            ? (hasWildernessArea() ? currentWildernessArea().id : std::string{})
            : placeId;
        if (won) {
            const auto* profile = data_.enemy(profileId.empty()
                ? std::string{"bandit_chief"} : profileId);
            if (profile != nullptr)
                awardLootPile(profile->lootTableId, opponentName, "bandit");
            appendEquippedLoot(opponentCharacter);
            character().fame += 2;
            const std::string cleared = areaId.empty()
                ? "The lair is cleared." : clearWildernessLair(npcId);
            recordEvent(core::DomainEventType::World, cleared);
            return;
        }
        core::Injury injury;
        injury.id = "lair_fight_injury";
        injury.type = "lair_fight_injury";
        injury.anatomyNode = "torso";
        injury.severity = core::InjurySeverity::Minor;
        injury.healingHoursRemaining = balance_.injury.minorHealingHours;
        injury.totalHealingHours = balance_.injury.minorHealingHours;
        injury.description = "Hurt assaulting a bandit lair.";
        character().injuries.push_back(std::move(injury));
        recordEvent(core::DomainEventType::World,
            "The lair defenders drive you off, wounded.");
        return;
    }
    if (kind == "wild_bandit") {
        const std::string areaId = placeId.empty()
            ? (hasWildernessArea() ? currentWildernessArea().id : std::string{})
            : placeId;
        if (!areaId.empty()) {
            auto& director = state_.wildernessDirectors[areaId];
            if (won)
                systems::WildernessDirector::recordBanditDefeat(director);
        }
        if (won) {
            defeatedWildernessActors_.insert(actorId);
            const auto* profile = data_.enemy(profileId.empty()
                ? std::string{"road_bandit"} : profileId);
            if (profile != nullptr)
                awardLootPile(profile->lootTableId, opponentName, "bandit");
            appendEquippedLoot(opponentCharacter);
            character().fame += 1;
            state_.townPulse[townId].pendingBanditBounties += 1;
            recordEvent(core::DomainEventType::World,
                opponentName + " is defeated. Bandit pressure in the area falls; "
                "their loot awaits.");
            return;
        }
        core::Injury injury;
        injury.id = "bandit_fight_injury";
        injury.type = "bandit_fight_injury";
        injury.anatomyNode = "torso";
        injury.severity = core::InjurySeverity::Minor;
        injury.healingHoursRemaining = balance_.injury.minorHealingHours;
        injury.totalHealingHours = balance_.injury.minorHealingHours;
        injury.description = "Hurt fighting " + opponentName + ".";
        character().injuries.push_back(std::move(injury));
        recordEvent(core::DomainEventType::World,
            opponentName + " drives you off, wounded.");
        return;
    }
    if (kind == "pack") {
        if (won) {
            awardLootPile(profileId, opponentName, "beast");
            appendEquippedLoot(opponentCharacter);
            const int remaining = packRemaining - 1;
            const auto* enemyProfile = data_.enemy(enemyProfileId);
            if (remaining > 0 && enemyProfile != nullptr) {
                auto next = makeProfileEnemy(*enemyProfile, severity,
                    static_cast<unsigned>(systems::LootEngine::seedFor(
                        "pack|" + enemyProfileId, state_.world.day, remaining) &
                        0xffffffffull));
                queuePendingBattle(next, "pack", profileId);
                pendingBattle_.packRemaining = remaining;
                pendingBattle_.enemyProfileId = enemyProfileId;
                pendingBattle_.severity = severity;
                recordEvent(core::DomainEventType::World,
                    "Another of the pack closes in - " + std::to_string(remaining) +
                    " left.");
                return;
            }
            recordEvent(core::DomainEventType::World, "The pack is driven off.");
            return;
        }
        core::Injury injury;
        injury.id = "hunt_injury";
        injury.type = "hunt_injury";
        injury.anatomyNode = "torso";
        injury.severity = core::InjurySeverity::Minor;
        injury.healingHoursRemaining = balance_.injury.minorHealingHours;
        injury.totalHealingHours = balance_.injury.minorHealingHours;
        injury.description = "Hurt hunting " + opponentName + ".";
        character().injuries.push_back(std::move(injury));
        recordEvent(core::DomainEventType::World,
            "The " + opponentName + " drives you off, wounded.");
        return;
    }
    if (kind == "site") {
        advanceHours(1.0);
        auto siteIt = std::find_if(state_.discoveredSites.begin(),
            state_.discoveredSites.end(),
            [&siteId](const core::DiscoveredSiteState& entry) {
                return entry.instanceId == siteId;
            });
        if (siteIt == state_.discoveredSites.end() ||
            roomIndex < 0 || roomIndex >= static_cast<int>(siteIt->rooms.size()))
            return;
        auto& room = siteIt->rooms[static_cast<std::size_t>(roomIndex)];
        if (won) {
            room.cleared = true;
            const std::string lootTable =
                room.kind == "guardian" && !room.lootTableId.empty()
                    ? room.lootTableId : profileId;
            awardLootPile(lootTable, opponentName, "guardian");
            appendEquippedLoot(opponentCharacter);
            std::string message = "You clear the chamber of " + opponentName + ".";
            if (room.kind == "guardian") {
                character().fame += 2;
                siteIt->clearedDay = state_.world.day;
                questEngine_.recordSiteClear(state_, siteIt->templateId);
                message += " The site is cleared.";
            }
            if (darkPenalty) message += " Fighting blind in the dark made it harder.";
            recordEvent(core::DomainEventType::World, message);
        } else {
            core::Injury injury;
            injury.id = "site_bout";
            injury.type = "site_bout";
            injury.anatomyNode = "torso";
            injury.severity = core::InjurySeverity::Minor;
            injury.healingHoursRemaining = balance_.injury.minorHealingHours;
            injury.totalHealingHours = balance_.injury.minorHealingHours;
            injury.description = "Hurt clearing a hidden site.";
            character().injuries.push_back(std::move(injury));
            state_.activeSiteId.clear();
            recordEvent(core::DomainEventType::World,
                "Driven back by " + opponentName + ". You retreat, wounded.");
        }
        return;
    }
    if (kind == "tournament") {
        advanceHours(2.0);
        if (won) {
            const core::CurrencyAmount prize = highTier
                ? core::CurrencyAmount{25, core::Currency::SpiritStones}
                : core::CurrencyAmount{200, core::Currency::Gold};
            core::credit(character(), prize);
            if (!npcId.empty())
                state_.npcFavor[npcId] += balance_.town.favorPerLesson * 5;
            for (auto& [styleId, style] : character().combatStyles) {
                (void)styleId;
                style.experience += 15.0;
            }
            character().fame += 3;
            questEngine_.recordTournamentWin(state_);
            recordEvent(core::DomainEventType::Training,
                "Tournament victory against " + opponentName + "! Prize: " +
                    core::formatCurrency(prize) + ".");
        } else {
            core::Injury injury;
            injury.id = "tournament_bout";
            injury.type = "tournament_bout";
            injury.anatomyNode = "torso";
            injury.severity = core::InjurySeverity::Minor;
            injury.healingHoursRemaining = balance_.injury.minorHealingHours;
            injury.totalHealingHours = balance_.injury.minorHealingHours;
            injury.description = "Bruised in the tournament bout.";
            character().injuries.push_back(std::move(injury));
            recordEvent(core::DomainEventType::Training,
                "Tournament defeat against " + opponentName + ". Entry fee lost.");
        }
        return;
    }
    const bool beast = kind == "beast";
    const bool deer = kind == "deer";
    if (won) {
        if (kind == "bandit") {
            character().fame += 2;
            applyBanditSuppression(townId);
        } else if (beast) {
            character().fame += 1;
            state_.townPulse[townId].pendingBeastBounties += 1;
        } else if (deer) {
            state_.townPulse[townId].deerSuppressedUntilDay =
                state_.world.day + std::max(1, balance_.town.banditSuppressionDays);
        } else if (kind == "patrol") {
            character().notoriety += 3;
            character().fame = std::max(0, character().fame - 2);
            auto& pulse = state_.townPulse[townId];
            pulse.activeEventKind = "bandits";
            pulse.eventSeverity = std::min(3, std::max(1, pulse.eventSeverity) + 1);
            pulse.eventExpiresDay = std::max(pulse.eventExpiresDay, state_.world.day + 3);
        } else {
            character().notoriety += 2;
            character().fame = std::max(0, character().fame - 2);
        }
        if (!profileId.empty())
            awardLootPile(profileId, opponentName, beast || deer ? "beast" : kind);
        if (!beast && !deer) appendEquippedLoot(opponentCharacter);
        recordEvent(core::DomainEventType::World,
            "You win the fight against " + opponentName + ".");
        return;
    }
    core::Injury injury;
    injury.id = "encounter_injury_" + std::to_string(state_.world.day) + "_" +
        std::to_string(character().injuries.size() + 1);
    injury.type = "encounter_injury";
    injury.anatomyNode = "torso";
    injury.severity = core::InjurySeverity::Minor;
    injury.healingHoursRemaining = balance_.injury.minorHealingHours;
    injury.totalHealingHours = balance_.injury.minorHealingHours;
    injury.description = "Hurt fighting " + opponentName + ".";
    character().injuries.push_back(std::move(injury));
    if (!beast && !deer) {
        const int goldLoss = std::max(0, character().goldCoins / 10);
        if (goldLoss > 0) core::pay(character(), {goldLoss, core::Currency::Gold});
        character().notoriety += 1;
        recordEvent(core::DomainEventType::World,
            opponentName + " beats you and takes " + std::to_string(goldLoss) + " gold.");
    } else {
        recordEvent(core::DomainEventType::World,
            opponentName + " mauls you before you scramble away.");
    }
}

bool GameSession::runAutoBout(core::Character& opponentCharacter, int& rounds) {
    for (const auto& skillId : opponentCharacter.learnedCombatSkills)
        noteEncounteredTechnique(skillId, "seen in combat");
    core::Character playerCopy = character();
    auto playerCombatant = derived_.makeCombatant(playerCopy, playerCopy.name);
    auto opponentCombatant = derived_.makeCombatant(opponentCharacter, opponentCharacter.name);
    // Round speed already includes weapon/movement multipliers from
    // DerivedStatsEngine::makeCombatant. Movement arts no longer add a flat
    // bonus to initiative; momentum and skill speed stay out of the ratio.
    const auto bestSkill = [this](const core::Character& owner,
                                  const core::Combatant& combatant) {
        std::optional<core::CombatSkill> best;
        double bestScore = -1.0;
        const auto consider = [&](const registry::TechniqueDefinition& technique) {
            if (technique.role != "offense") return;
            if (!techniqueProgression_.skillAvailability(owner, technique).usable) return;
            auto skill = combatSkill(owner, technique);
            if (!combat_.canAfford(combatant, skill)) return;
            const double score = skill.physicalDamage + skill.soulDamage - skill.qiCost * 0.05;
            if (score > bestScore) { bestScore = score; best = skill; }
        };
        for (const auto& skillId : owner.learnedCombatSkills) {
            if (const auto resolved = techniqueProgression_.resolveTechnique(owner, skillId))
                consider(*resolved);
        }
        // Innate attached skills from equipped weapons/armor.
        for (const auto& [slot, instanceId] : owner.inventory.equipmentSlots) {
            (void)slot;
            const auto* stack = owner.inventory.stackFor(instanceId);
            if (!stack) continue;
            const auto item = items_.items().find(stack->itemId);
            if (item == items_.items().end() || item->second.attachedSkillId.empty()) continue;
            if (const auto resolved = techniqueProgression_.resolveTechnique(
                    owner, item->second.attachedSkillId))
                consider(*resolved);
        }
        // Basic per-slot weapon attacks (always available while armed).
        for (const auto& basic : weaponBasicTechniques(owner)) consider(basic);
        if (!best) {
            if (const auto fallback = techniqueProgression_.resolveTechnique(
                    owner, "basic_offense"))
                best = combatSkill(owner, *fallback);
        }
        return best;
    };
    // AI reaction choice: prefer the learned matching Parry/Evade technique;
    // otherwise fall back to weak untrained physical reaction. Compares the
    // expected damage avoided by Parry versus Evade for this incoming attack.
    const auto chooseReaction = [&](const core::Character& owner,
                                    const core::Combatant& defender,
                                    const core::Combatant& attacker,
                                    const core::CombatSkill& attackSkill,
                                    core::CombatAction& outAction,
                                    std::optional<core::CombatSkill>& outSkill) {
        outAction = core::CombatAction::Endure;
        outSkill.reset();
        std::vector<core::CombatSkill> candidates;
        for (const auto& skillId : owner.learnedCombatSkills) {
            const auto resolved = techniqueProgression_.resolveTechnique(owner, skillId);
            if (!resolved || (resolved->defenseKind != "parry" &&
                resolved->defenseKind != "evade")) continue;
            if (!techniqueProgression_.skillAvailability(owner, *resolved).usable) continue;
            candidates.push_back(combatSkill(owner, *resolved));
        }
        const auto bestFor = [&](const std::string& kind) -> const core::CombatSkill* {
            const core::CombatSkill* best = nullptr;
            double bestRating = 0.0;
            for (const auto& candidate : candidates) {
                if (candidate.defenseKind != kind || !candidate.anatomyUsable) continue;
                if (!combat_.canAfford(defender, candidate)) continue;
                const double rating = kind == "parry"
                    ? std::max(candidate.physicalParry, candidate.soulParry)
                    : std::max(candidate.physicalEvade, candidate.soulEvade);
                if (rating > bestRating) {
                    bestRating = rating;
                    best = &candidate;
                }
            }
            return best;
        };
        const auto evaluate = [&](core::CombatAction action, const std::string& kind,
                                  const core::CombatSkill*& outLearned) {
            outLearned = bestFor(kind);
            const auto preview = combat_.previewReaction(defender, attacker, action,
                attackSkill.physicalDamage, attackSkill.soulDamage, outLearned);
            const double fraction = action == core::CombatAction::Parry
                ? balance_.combat.parryDamageFraction
                : balance_.combat.evadeDamageFraction;
            return (preview.physicalChance * attackSkill.physicalDamage +
                    preview.soulChance * attackSkill.soulDamage) * (1.0 - fraction);
        };
        const core::CombatSkill* parrySkill = nullptr;
        const core::CombatSkill* evadeSkill = nullptr;
        const double parryScore = evaluate(core::CombatAction::Parry, "parry", parrySkill);
        const double evadeScore = evaluate(core::CombatAction::Evade, "evade", evadeSkill);
        if (parryScore <= 1.0e-9 && evadeScore <= 1.0e-9) return;
        if (parryScore >= evadeScore) {
            outAction = core::CombatAction::Parry;
            if (parrySkill != nullptr) outSkill = *parrySkill;
        } else {
            outAction = core::CombatAction::Evade;
            if (evadeSkill != nullptr) outSkill = *evadeSkill;
        }
    };
    const auto defeated = [](const core::Combatant& combatant) {
        return combatant.physicalHp <= 0.0 || combatant.soulHp <= 0.0 || !combatant.alive;
    };
    rounds = 0;
    const auto syncOwnerAnatomy = [this](core::Character& owner,
                                     core::Combatant& combatant) {
        bloodEngine_.syncToCharacter(combatant, owner);
        combatant.bloodFactorAtCreation = bloodEngine_.combatantBloodFactor(combatant);
        for (auto& [nodeId, node] : owner.anatomy.nodes) {
            if (node.bloodNode) continue;
            if (const auto found = combatant.anatomyHealth.find(nodeId);
                found != combatant.anatomyHealth.end()) {
                node.integrity = std::clamp(found->second, 0.0, node.maximumIntegrity);
                if (node.integrity <= 0.0) {
                    if (core::anatomyDismemberableId(nodeId)) node.dismembered = true;
                    else if (!core::anatomyRegionId(nodeId) && !node.soulNode) node.destroyed = true;
                }
            }
        }
        // Live Meridian condition / effective maximum Qi follows the wounds
        // accumulated by this round's sync.
        systems::refreshEffectiveMaximumQi(owner);
    };
    for (; rounds < 25; ++rounds) {
        // Live anatomy: skill output this round reflects wounds taken so far.
        syncOwnerAnatomy(playerCopy, playerCombatant);
        syncOwnerAnatomy(opponentCharacter, opponentCombatant);
        const bool playerFirst = playerCombatant.speed >= opponentCombatant.speed;
        auto& first = playerFirst ? playerCombatant : opponentCombatant;
        auto& second = playerFirst ? opponentCombatant : playerCombatant;
        core::Character& firstOwner = playerFirst ? playerCopy : opponentCharacter;
        core::Character& secondOwner = playerFirst ? opponentCharacter : playerCopy;
        // Regression action lock: locked fighters lose their attack this round.
        const auto lockedOut = [](core::Character& owner) {
            if (owner.cultivation.pendingActionLockTurns <= 0) return false;
            --owner.cultivation.pendingActionLockTurns;
            return true;
        };
        const int extraTurns = systems::CombatSpeedRules::extraTurnsForSpeeds(
            first.speed, second.speed, balance_.combat.maxExtraTurns);
        const int attackChain = 1 + extraTurns;
        if (!lockedOut(firstOwner)) {
            for (int attackIndex = 0; attackIndex < attackChain; ++attackIndex) {
                if (defeated(first) || defeated(second)) break;
                if (const auto skill = bestSkill(firstOwner, first)) {
                    core::CombatAction reaction = core::CombatAction::Endure;
                    std::optional<core::CombatSkill> reactionSkill;
                    chooseReaction(secondOwner, second, first, *skill, reaction, reactionSkill);
                    if (reaction == core::CombatAction::Endure)
                        combat_.useOffensiveSkill(first, second, *skill, core::CombatAction::Endure);
                    else
                        combat_.useOffensiveSkillWithReaction(first, second, *skill, reaction,
                            reactionSkill ? &*reactionSkill : nullptr);
                }
                if (defeated(second) || defeated(first)) break;
            }
        }
        if (defeated(second) || defeated(first)) break;
        if (!lockedOut(secondOwner)) {
            if (const auto skill = bestSkill(secondOwner, second)) {
                core::CombatAction reaction = core::CombatAction::Endure;
                std::optional<core::CombatSkill> reactionSkill;
                chooseReaction(firstOwner, first, second, *skill, reaction, reactionSkill);
                if (reaction == core::CombatAction::Endure)
                    combat_.useOffensiveSkill(second, first, *skill, core::CombatAction::Endure);
                else
                    combat_.useOffensiveSkillWithReaction(second, first, *skill, reaction,
                        reactionSkill ? &*reactionSkill : nullptr);
            }
        }
        if (defeated(first)) break;
        combat_.restoreQiAfterRound(playerCombatant, playerCopy.cultivation.maximumQi);
        combat_.restoreQiAfterRound(opponentCombatant, opponentCharacter.cultivation.maximumQi);
        combat_.restoreStaminaAfterRound(playerCombatant, false);
        combat_.restoreStaminaAfterRound(opponentCombatant, false);
        // Per-round blood tick (once per unit per round, after both acted).
        {
            const auto playerBlood = bloodEngine_.tickCombatant(playerCombatant);
            const auto opponentBlood = bloodEngine_.tickCombatant(opponentCombatant);
            bloodEngine_.syncToCharacter(playerCombatant, playerCopy);
            bloodEngine_.syncToCharacter(opponentCombatant, opponentCharacter);
            playerCombatant.bloodFactorAtCreation =
                bloodEngine_.combatantBloodFactor(playerCombatant);
            opponentCombatant.bloodFactorAtCreation =
                bloodEngine_.combatantBloodFactor(opponentCombatant);
            if (playerBlood.lethal || opponentBlood.lethal) break;
        }
    }
    // Damage taken in the bout persists: sync anatomy integrity/injuries
    // from the combat copy (light scratches heal fully, deep wounds stick).
    injuryEngine_.syncFromCombat(character(), playerCombatant);
    // Viper bites envenom: a survived fight can still leave poison behind.
    if (opponentCharacter.name == "Viper" && rounds > 0 && rng_.chance(0.35))
        injuryEngine_.inflictAilment(character(), "toxin", core::InjurySeverity::Severe,
            "viper_bite", "Viper venom burns through your blood.");
    // Persist the player's remaining stamina; it regenerates with world time.
    character().currentPhysicalStamina = playerCombatant.physicalStamina;
    character().cultivation.pendingActionLockTurns =
        playerCopy.cultivation.pendingActionLockTurns;
    return !defeated(playerCombatant) && defeated(opponentCombatant);
}

GameSession::CraftStation GameSession::resolveCraftStation(const std::string& domain) const {
    CraftStation bench;
    const auto consider = [&bench](int tier, const std::string& source) {
        if (tier > bench.tier) {
            bench.available = true;
            bench.tier = tier;
            bench.source = source;
        }
    };
    const bool alchemy = domain != "forging";
    // A bench is required: fixtures/labs at properties in the current town, or
    // public buildings here. A carried cauldron alone never enables crafting.
    for (const auto& [propertyId, owned] : state_.ownedProperties) {
        if (owned.rented && state_.world.day > owned.rentExpiryDay) continue;
        const auto* definition = data_.property(propertyId);
        if (!definition || definition->townId != state_.currentTownId) continue;
        consider(alchemy ? definition->cauldronTier : definition->forgeTier,
            definition->name);
        if (alchemy && owned.hasReadyFacility("alchemy_lab", state_.world.day))
            consider(2, definition->name + " alchemy laboratory");
        if (!alchemy && owned.hasReadyFacility("forge_workshop", state_.world.day))
            consider(2, definition->name + " forge workshop");
    }
    // Public town stations.
    if (const auto* town = townEngine_.town(state_.currentTownId)) {
        const int tierIndex = townTierIndex(state_.currentTownId);
        for (const auto& building : town->buildings) {
            if (alchemy && building.serviceType == "alchemist")
                consider(tierIndex >= 3 ? 4 : tierIndex + 1, building.name);
            if (!alchemy && building.serviceType == "spirit_forge")
                consider(tierIndex >= 3 ? 4 : tierIndex + 1, building.name);
            if (!alchemy && building.serviceType == "weaponsmith")
                consider(std::min(3, tierIndex + 1), building.name);
        }
    }
    if (!bench.available) return bench;
    if (!alchemy) return bench;
    // At a bench, the best carried cauldron governs quality; without one the
    // bench's own vessel sets the tier.
    int carriedTier = -1;
    std::string carriedName;
    for (const auto& stack : character().inventory.stacks) {
        const auto defIt = items_.items().find(stack.itemId);
        if (defIt == items_.items().end()) continue;
        int tier = -1;
        if (defIt->second.category == "cauldron") tier = defIt->second.tier;
        else if (stack.itemId == "travel_cauldron") tier = 0;
        if (tier > carriedTier) {
            carriedTier = tier;
            carriedName = defIt->second.name;
        }
    }
    if (carriedTier >= 0) {
        bench.tier = carriedTier;
        bench.source += " with your " + carriedName;
    }
    return bench;
}

std::string GameSession::craftStationInfo(const std::string& domain) {
    const CraftStation station = resolveCraftStation(domain);
    const std::string label = domain == "forging" ? "Forge" : "Alchemy station";
    if (!station.available)
        return label + ": none available" +
            (domain == "forging" ? " (find a forge, weaponsmith, or build a forge workshop)."
                                 : " (find an alchemy bench: an alchemist, your lab, or a fixture cauldron at home).");
    return label + ": " + station.source + " (tier " + std::to_string(station.tier) + ")";
}

int GameSession::craftStationTier(const std::string& domain) {
    const CraftStation station = resolveCraftStation(domain);
    return station.available ? station.tier : -1;
}

void GameSession::applyStationQuality(core::CraftResult& result,
                                      const CraftStation& station) const {
    static const char* grades[] = {"D", "C", "B", "A", "S"};
    int gradeIndex = 1;
    for (int i = 0; i < 5; ++i)
        if (result.item.qualityGrade == grades[i]) gradeIndex = i;
    const int capIndex = std::min(4, station.tier + 1);
    gradeIndex = std::min(gradeIndex, capIndex);
    // Luck: a fine station occasionally bumps the result one grade, never
    // above its cap.
    std::mt19937_64 rng(systems::LootEngine::seedFor(
        result.item.fingerprint + "|" + station.source, state_.world.day,
        static_cast<unsigned>(station.tier + 1)));
    const double luckChance = 0.06 + 0.05 * station.tier;
    if (gradeIndex < capIndex &&
        std::uniform_real_distribution<double>(0.0, 1.0)(rng) < luckChance)
        ++gradeIndex;
    const std::string grade = grades[gradeIndex];
    result.item.qualityGrade = grade;
    result.item.quality.grade = grade;
    const bool defective = std::any_of(result.item.defects.begin(),
        result.item.defects.end(), [](const std::string& defect) {
            return defect == "cracked" || defect == "brittle";
        });
    std::string canonical = result.item.name;
    for (const char* prefix : {"Cracked ", "Peerless ", "Superior ", "Fine "}) {
        if (canonical.starts_with(prefix)) {
            canonical.erase(0, std::string(prefix).size());
            break;
        }
    }
    const char* newPrefix = defective ? "Cracked " : grade == "S" ? "Peerless " :
        grade == "A" ? "Superior " : grade == "B" ? "Fine " : "";
    result.item.name = std::string(newPrefix) + canonical;
    if (result.item.baseName.empty() || result.item.baseName == canonical ||
        canonical == result.item.name)
        result.item.baseName = canonical;
}

core::Character GameSession::makeProfileEnemy(
    const registry::EnemyProfileDefinition& profile, int tier, unsigned seed) {
    core::Character enemy = generator().generate("human", "common_human",
        data_.backgrounds().front().id, seed);
    enemy.name = profile.name;
    const int clampedTier = std::clamp(tier, profile.tierMin, profile.tierMax);
    const double scale = profile.attributeScale * (1.0 + 0.15 * clampedTier);
    for (auto& [attributeId, attributeState] : enemy.attributes) {
        (void)attributeId;
        attributeState.value *= scale;
    }
    if (profile.kind != "beast" && profile.kind != "prey") {
        systems::NpcLoadoutRequest request;
        request.actorId = profile.id;
        request.seedKey = "enemy|" + profile.id + "|" + std::to_string(seed);
        request.tier = clampedTier;
        request.budgetId = loadoutGenerator_.budgetForEnemy(profile, clampedTier);
        request.explicitTechniqueIds = profile.techniqueIds;
        const auto loadout = loadoutGenerator_.generate(enemy, request);
        loadoutGenerator_.applyLoadout(enemy, loadout);
    } else if (!profile.techniqueIds.empty()) {
        enemy.learnedCombatSkills = profile.techniqueIds;
    }
    return enemy;
}

void GameSession::addGatheredLoot(const std::string& itemId, int quantity,
                                  const std::string& sourceName) {
    if (quantity <= 0 || itemId.empty()) return;
    if (!state_.pendingLoot.active) {
        state_.pendingLoot.active = true;
        state_.pendingLoot.sourceName = sourceName;
        state_.pendingLoot.sourceKind = "gathered";
        state_.pendingLoot.townId = state_.currentTownId;
    }
    state_.pendingLoot.expiresDay = std::max(state_.pendingLoot.expiresDay,
        state_.world.day + 2);
    core::LootEntry entry;
    entry.entryId = "gather" + std::to_string(lootSaltCounter_++);
    entry.itemId = itemId;
    entry.quantity = quantity;
    state_.pendingLoot.entries.push_back(std::move(entry));
}

void GameSession::awardLootPile(const std::string& tableId, const std::string& sourceName,
                                const std::string& sourceKind,
                                const std::string& containerProfileId,
                                int lockLevel, int qualityBonus) {
    const auto* table = data_.lootTable(tableId);
    if (!table) return;
    const unsigned salt = static_cast<unsigned>(state_.world.day * 131 +
        static_cast<long long>(state_.hoursIntoDay) * 7 + lootSaltCounter_++);
    core::PendingLoot pile = systems::LootEngine::rollLoot(*table, items_.items(),
        sourceName, sourceKind, state_.currentTownId, state_.world.day, salt,
        &catalog_, &data_, containerProfileId, lockLevel, qualityBonus);
    if (!pile.active) return;
    if (state_.pendingLoot.active) {
        const std::size_t offset = state_.pendingLoot.entries.size();
        for (auto& entry : pile.entries) {
            entry.entryId = "loot" + std::to_string(offset) + "_" + entry.entryId;
            state_.pendingLoot.entries.push_back(std::move(entry));
        }
        state_.pendingLoot.expiresDay = std::max(state_.pendingLoot.expiresDay, pile.expiresDay);
    } else {
        state_.pendingLoot = std::move(pile);
    }
    recordEvent(core::DomainEventType::World,
        "Loot from " + sourceName + " awaits. Examine it before moving on.");
}

bool GameSession::updateNpcExhaustion(core::Npc& npc) {
    const double threshold = needsEngine_.sleepDebtThresholdHours(npc.character);
    if (npc.character.needs.hunger < balance_.mind.strikeClearHunger &&
        npc.character.needs.hoursAwake < threshold) {
        npc.exhaustionStrikes = 0;
        return false;
    }
    if (npc.character.needs.hunger >= 100.0 && threshold > 0.0 &&
        npc.character.needs.hoursAwake > 3.0 * threshold &&
        npc.lastStrikeDay != state_.world.day) {
        npc.lastStrikeDay = state_.world.day;
        ++npc.exhaustionStrikes;
        if (npc.exhaustionStrikes >= balance_.mind.deathStrikes) {
            npc.alive = false;
            if (npc.settlementId == state_.currentTownId)
                recordEvent(core::DomainEventType::World,
                    npc.character.name + " has starved and collapsed for the last time.");
            systems::NpcMindEngine::applyDeathRipple(state_, npc, items_);
            return true;
        }
    }
    return false;
}

const core::Npc* GameSession::findNpc(const std::string& npcId) const {
    for (const auto& npc : state_.world.npcs)
        if (npc.persistentId == npcId) return &npc;
    return nullptr;
}

void GameSession::recordChronicle(const std::string& category, const std::string& text,
                                  int importance, const std::string& townId) {
    if (text.empty()) return;
    core::ChronicleEntry entry;
    entry.day = state_.world.day;
    entry.hour = static_cast<int>(state_.hoursIntoDay);
    entry.townId = townId.empty() ? state_.currentTownId : townId;
    entry.category = category;
    entry.text = text;
    entry.importance = importance;
    state_.chronicle.push_back(std::move(entry));
    const int cap = std::max(1, balance_.social.chronicleCap);
    if (static_cast<int>(state_.chronicle.size()) > cap)
        state_.chronicle.erase(state_.chronicle.begin(),
            state_.chronicle.begin() +
                (state_.chronicle.size() - static_cast<std::size_t>(cap)));
    // Notable news becomes a fact that named locals can carry and spread.
    if (importance >= 1 && state_.hasCharacter) {
        const auto& saved = state_.chronicle.back();
        core::KnownFact fact = systems::InformationEngine::makeFact(
            "chronicle:" + std::to_string(saved.day) + ":" +
                std::to_string(state_.chronicle.size()) + ":" + saved.category,
            saved.townId, saved.text, saved.day,
            saved.category == "crime" ? -2
                : (saved.category == "festival" || saved.category == "life" ? 1 : 0));
        int seeded = 0;
        for (auto& npc : state_.world.npcs) {
            if (!npc.alive || npc.settlementId != saved.townId) continue;
            if (!npc.detailedSimulation) continue;
            systems::InformationEngine::learn(npc, fact,
                balance_.society.maxKnownFactsPerNpc);
            if (++seeded >= 6) break;
        }
    }
}

std::vector<std::string> GameSession::townDigest(const std::string& townId, int limit) const {
    std::vector<std::string> lines;
    const auto* town = townEngine_.town(townId);
    const std::string townName = town ? town->name : townId;
    if (const auto pulseIt = state_.townPulse.find(townId);
        pulseIt != state_.townPulse.end()) {
        const auto& pulse = pulseIt->second;
        if (!pulse.activeEventMessage.empty() && pulse.eventExpiresDay >= state_.world.day)
            lines.push_back(pulse.activeEventMessage);
        if (!pulse.weatherKind.empty())
            lines.push_back("Weather: " + pulse.weatherKind +
                (pulse.banditSuppressedUntilDay >= state_.world.day
                    ? ", roads quiet" : "") + ".");
    }
    for (auto it = state_.chronicle.rbegin();
         it != state_.chronicle.rend() && static_cast<int>(lines.size()) < limit; ++it) {
        if (!it->townId.empty() && it->townId != townId) continue;
        lines.push_back("Day " + std::to_string(it->day) + ": " + it->text);
    }
    if (lines.empty()) lines.push_back(townName + " is quiet today.");
    return lines;
}

const core::TownSpaceState& GameSession::townSpace() const {
    return systems::TownMapEngine::space(state_, state_.currentTownId);
}

double GameSession::townWalkSecondsPerCell() const {
    const double minutes = std::max(0.0,
        static_cast<double>(balance_.townSpace.minutesPerCell));
    const double realSecondsPerHour = balance_.world.realSecondsPerGameHour /
        std::max(0.1, worldClockSpeedMultiplier_);
    return (minutes / 60.0) * realSecondsPerHour /
        std::max(0.1, townWalkSpeedMultiplier());
}

void GameSession::cancelTownWalk() {
    townWalk_.cancel();
    if (attackApproach_.active &&
        attackApproach_.contextKey.rfind("town:", 0) == 0)
        cancelPendingAttackApproach();
}

std::string GameSession::consumeTownWalkNotice() {
    std::string notice = std::move(townWalkNotice_);
    townWalkNotice_.clear();
    return notice;
}

void GameSession::updateTownWalk(double elapsedSeconds) {
    if (!townWalk_.active()) return;
    if (!state_.hasCharacter || state_.deathPending || state_.transit.active ||
        state_.jailedUntilDay > state_.world.day ||
        (state_.activity.active && state_.activity.kind == core::ActivityKind::Sleep)) {
        cancelTownWalk();
        return;
    }
    const auto* town = townEngine_.town(state_.currentTownId);
    if (!town) {
        cancelTownWalk();
        return;
    }
    const double secondsPerCell = townWalkSecondsPerCell();
    if (!std::isfinite(elapsedSeconds) || elapsedSeconds <= 0.0 ||
        secondsPerCell <= 0.0) {
        return;
    }
    auto& space = systems::TownMapEngine::space(state_, town->id);
    // A building map path starts from the street. If a stale interior id is
    // present, drop the walk rather than moving the player through walls.
    if (!space.currentBuildingId.empty()) {
        cancelTownWalk();
        return;
    }

    townWalk_.advance(elapsedSeconds, secondsPerCell);
    const auto& walk = townWalk_.state();
    if (walk.path.empty()) return;
    // Publish the last committed cell every frame so saves and panel markers
    // follow the avatar even mid-segment.
    space.playerGridX = walk.committed.x;
    space.playerGridY = walk.committed.y;
    if (!townWalk_.consumeArrival()) return;

    const systems::GridPoint destination = walk.committed;
    const std::string pendingBuildingId = walk.pendingBuildingId;
    const std::string pendingDoorId = walk.pendingDoorId;
    const std::string pendingActorId =
        attackApproach_.active &&
        attackApproach_.contextKey.rfind("town:", 0) == 0
            ? attackApproach_.actorId : std::string{};
    townWalk_.cancel();
    if (!pendingBuildingId.empty()) {
        cancelPendingAttackApproach();
        core::Command command;
        command.type = core::CommandType::EnterBuilding;
        command.targetId = pendingBuildingId;
        command.customName = pendingDoorId;
        const auto entered = execute(command);
        townWalkNotice_ = entered.message;
        return;
    }
    if (!pendingActorId.empty()) {
        core::Command attack;
        attack.type = core::CommandType::AttackNpc;
        attack.targetId = pendingActorId;
        const auto attacked = execute(attack);
        townWalkNotice_ = attacked.message;
        return;
    }
    townWalkNotice_ = "You arrive at (" + std::to_string(destination.x) + "," +
        std::to_string(destination.y) + ").";
}

const registry::TownBuildingDefinition* GameSession::currentBuilding() const {
    const auto* town = townEngine_.town(state_.currentTownId);
    const auto& space = townSpace();
    if (!town || space.currentBuildingId.empty()) return nullptr;
    return systems::TownMapEngine::building(*town, space.currentBuildingId);
}

const registry::TownInteriorDefinition* GameSession::currentInterior() const {
    const auto* building = currentBuilding();
    return building ? data_.interior(building->interiorId) : nullptr;
}

const registry::InteriorRoomDefinition* GameSession::currentRoom() const {
    const auto* interior = currentInterior();
    const auto& space = townSpace();
    if (!interior || space.currentRoomId.empty()) return nullptr;
    return systems::TownMapEngine::room(*interior, space.currentRoomId);
}

bool GameSession::townHasItem(const std::string& itemId) const {
    if (itemId.empty()) return false;
    for (const auto& stack : character().inventory.stacks)
        if (stack.itemId == itemId && stack.quantity > 0) return true;
    return false;
}

void GameSession::updateTownDetection(const std::string& buildingId, bool noisy) {
    auto& space = systems::TownMapEngine::space(state_, state_.currentTownId);
    if (!space.trespass) {
        space.suspicion = 0;
        space.awareness = "unaware";
        return;
    }
    const auto* town = townEngine_.town(state_.currentTownId);
    if (!town) return;
    const int hour = townEngine_.currentHour(state_);
    double best = 0.0;
    for (const auto& npc : state_.world.npcs) {
        if (!npc.alive || npc.settlementId != town->id) continue;
        bool present = npc.currentLocationId == buildingId;
        if (!present && npc.workplaceId == buildingId &&
            hour >= npc.workStartHour && hour < npc.workEndHour)
            present = true;
        if (!present) continue;
        best = std::max(best, infiltrationEngine_.observerPerception(npc, noisy));
    }
    if (best <= 0.0) return;
    const double concealment =
        infiltrationEngine_.concealment(state_, character(), utilityEngine_);
    const double margin = best - concealment;
    if (margin >= 0.0)
        space.suspicion += std::max(1, static_cast<int>(std::ceil(margin)));
    else
        space.suspicion = std::max(0, space.suspicion - 1);
    const auto& tuning = balance_.townSpace;
    const std::string previous = space.awareness;
    if (space.suspicion >= tuning.suspicionConfronted) space.awareness = "confronted";
    else if (space.suspicion >= tuning.suspicionInvestigating) space.awareness = "investigating";
    else if (space.suspicion >= tuning.suspicionSuspicious) space.awareness = "suspicious";
    else space.awareness = "unaware";
    if (previous == space.awareness) return;
    if (space.awareness == "suspicious") {
        recordEvent(core::DomainEventType::World, "Someone glances your way and frowns.");
    } else if (space.awareness == "investigating") {
        recordEvent(core::DomainEventType::World,
            "Footsteps slow behind you; someone is looking for you.");
    } else if (space.awareness == "confronted") {
        recordEvent(core::DomainEventType::World,
            "A voice rings out: \"You there - stop!\" Guards move to cut you off.");
        recordChronicle("crime", "A trespasser was cornered in " +
            (town->name) + ".", 2, town->id);
    }
}

void GameSession::raiseTownAlarm(const std::string& buildingId, const std::string& reason) {
    auto& space = systems::TownMapEngine::space(state_, state_.currentTownId);
    space.alarmLevel += 1;
    space.alarmUntilDay = std::max(space.alarmUntilDay,
        state_.world.day + balance_.townSpace.alarmDecayDays);
    space.trespass = true;
    space.trespassBuildingId = buildingId;
    auto& pulse = state_.townPulse[state_.currentTownId];
    pulse.playerBounty += space.alarmLevel * 10;
    pulse.bountyUntilDay = std::max(pulse.bountyUntilDay, space.alarmUntilDay);
    const auto* town = townEngine_.town(state_.currentTownId);
    const std::string where = town ? town->name : state_.currentTownId;
    recordEvent(core::DomainEventType::World, "An alarm is raised: " + reason + ".");
    recordChronicle("crime", "An alarm was raised in " + where + " after " + reason +
        ".", 2, state_.currentTownId);
}

void GameSession::clearTownIntrusion(const std::string& townId) {
    auto& space = systems::TownMapEngine::space(state_, townId);
    space.trespass = false;
    space.trespassBuildingId.clear();
    space.currentBuildingId.clear();
    space.currentRoomId.clear();
    space.hidden = false;
    space.awareness = "unaware";
    space.suspicion = 0;
    space.alarmLevel = 0;
    space.alarmUntilDay = 0;
}

std::string GameSession::npcPresence(const core::Npc& npc) const {
    if (!npc.alive) return "deceased";
    if (npc.settlementId != state_.currentTownId)
        return "away in " + npc.settlementId;
    const std::string& spot = npc.currentLocationId;
    if (spot.empty()) return "in town";
    if (spot == npc.workplaceId) return "at work";
    if (spot == npc.homeId) return "at home";
    if (const auto* town = townEngine_.town(npc.settlementId)) {
        for (const auto& building : town->buildings)
            if (building.id == spot) return "at " + building.name;
    }
    if (const auto* location = data_.location(spot)) return "at " + location->name;
    return "in town";
}

std::string GameSession::npcMood(const core::Npc& npc) const {
    if (!npc.alive) return "Gone";
    const auto& c = npc.character;
    if (c.needs.hunger >= 80.0) return "Starving";
    if (c.needs.hoursAwake > 30.0 || c.needs.physicalFatigue < 15.0) return "Exhausted";
    if (!c.injuries.empty()) return "Hurt";
    const auto favorIt = state_.npcFavor.find(npc.persistentId);
    const int favor = favorIt == state_.npcFavor.end() ? 0 : favorIt->second;
    if (favor <= -20) return "Hostile";
    if (favor >= 20) return "Warm";
    if (npc.goal == "socialize") return "Content";
    if (npc.goal == "eat") return "Hungry";
    return "Calm";
}

std::string GameSession::npcMoodReason(const core::Npc& npc) const {
    const auto& c = npc.character;
    if (!npc.alive) return "They are dead.";
    if (c.needs.hunger >= 80.0) return "Hunger gnaws at them.";
    if (c.needs.hoursAwake > 30.0 || c.needs.physicalFatigue < 15.0)
        return "They look worn to the bone.";
    if (!c.injuries.empty()) return "They favour an old wound.";
    const auto favorIt = state_.npcFavor.find(npc.persistentId);
    const int favor = favorIt == state_.npcFavor.end() ? 0 : favorIt->second;
    if (favor <= -20) return "They plainly distrust you.";
    if (favor >= 20) return "They are glad to see you.";
    if (npc.goal == "eat") return "They are looking for a meal.";
    if (npc.goal == "socialize") return "They are enjoying company.";
    return "Nothing weighs on them just now.";
}

int GameSession::favorTier(const std::string& npcId) const {
    const auto found = state_.npcFavor.find(npcId);
    const int favor = found == state_.npcFavor.end() ? 0 : found->second;
    int tier = 0;
    for (std::size_t i = 0; i < balance_.social.favorTiers.size(); ++i)
        if (favor >= balance_.social.favorTiers[i]) tier = static_cast<int>(i) + 1;
    return tier;
}

std::string GameSession::favorTierName(int tier) const {
    switch (tier) {
    case 4: return "Kin";
    case 3: return "Trusted";
    case 2: return "Friendly";
    case 1: return "Acquaintance";
    default: return "Stranger";
    }
}

std::vector<std::pair<int, int>> GameSession::npcScheduleBlocks(const core::Npc& npc) const {
    std::vector<std::pair<int, int>> blocks;
    const int start = std::clamp(npc.workStartHour, 0, 24);
    const int end = std::clamp(npc.workEndHour, 0, 24);
    if (end > start) {
        if (start > 0) blocks.push_back({0, start});
        blocks.push_back({start, end});
        if (end < 24) blocks.push_back({end, 24});
    } else {
        blocks.push_back({0, 24});
    }
    return blocks;
}

int GameSession::witnessCount() const {
    int count = 0;
    for (const auto& npc : state_.world.npcs) {
        if (!npc.alive) continue;
        if (npc.settlementId != state_.currentTownId) continue;
        ++count;
    }
    return count;
}

bool GameSession::pursueWitnesses(std::string& message) {
    if (!state_.witnessPursuit.active) {
        message = "No witnesses are fleeing.";
        return false;
    }
    auto& pursuit = state_.witnessPursuit;
    const auto playerCombatant = derived_.makeCombatant(character(), character().name);
    const double playerSpeed = std::max(1.0, playerCombatant.speed);
    int caught = 0;
    int escaped = 0;
    for (const auto& npcId : pursuit.fleeingNpcIds) {
        auto witnessIt = std::find_if(state_.world.npcs.begin(), state_.world.npcs.end(),
            [&npcId](const core::Npc& entry) { return entry.persistentId == npcId; });
        if (witnessIt == state_.world.npcs.end() || !witnessIt->alive) continue;
        const auto witnessCombatant =
            derived_.makeCombatant(witnessIt->character, witnessIt->character.name);
        const double witnessSpeed = std::max(1.0, witnessCombatant.speed);
        const double chance = std::clamp(
            0.15 + (playerSpeed - witnessSpeed) / std::max(1.0, witnessSpeed),
            0.05, 0.95);
        if (rng_.chance(chance)) {
            ++caught;
            state_.npcFavor[npcId] -= 20;
            systems::SocietyEngine::recordRelationshipEvent(witnessIt->character.society,
                "player", "terrified", "Caught by you after witnessing a killing");
        } else {
            ++escaped;
            systems::SocietyEngine::recordRelationshipEvent(witnessIt->character.society,
                "player", "hostile", "You tried to silence them after a killing");
        }
    }
    const std::string townId = pursuit.townId;
    pursuit = {};
    if (escaped > 0) {
        auto& pulse = state_.townPulse[townId];
        pulse.playerBounty += 50 * escaped;
        pulse.bountyUntilDay = state_.world.day + 30;
        character().notoriety += 10 * escaped;
        recordChronicle("danger", std::to_string(escaped) +
            " witness(es) escaped and raised the alarm. A " +
            std::to_string(pulse.playerBounty) + " gold order for your capture is posted.",
            2);
        message = "You caught " + std::to_string(caught) + " but " +
            std::to_string(escaped) + " escaped. A city-wide order for your capture is "
            "posted (" + std::to_string(pulse.playerBounty) + " gold).";
    } else {
        message = "You catch every witness (" + std::to_string(caught) +
            "). No alarm is raised - for now.";
        recordChronicle("danger", "A killing went unseen by the wider town.", 1);
    }
    return true;
}

bool GameSession::abandonWitnesses(std::string& message) {
    if (!state_.witnessPursuit.active) {
        message = "No witnesses are fleeing.";
        return false;
    }
    const std::string townId = state_.witnessPursuit.townId;
    const int escaped = std::max(1,
        static_cast<int>(state_.witnessPursuit.fleeingNpcIds.size()));
    state_.witnessPursuit = {};
    auto& pulse = state_.townPulse[townId];
    pulse.playerBounty += 50 * escaped;
    pulse.bountyUntilDay = state_.world.day + 30;
    character().notoriety += 10 * escaped;
    recordChronicle("danger", std::to_string(escaped) +
        " witness(es) reach the authorities. A " + std::to_string(pulse.playerBounty) +
        " gold order for your capture is posted.", 2);
    message = "The witnesses get away. A city-wide order for your capture is posted (" +
        std::to_string(pulse.playerBounty) + " gold).";
    return true;
}

bool GameSession::payBounty(std::string& message) {
    auto& pulse = state_.townPulse[state_.currentTownId];
    if (pulse.playerBounty <= 0) {
        message = "No order for your capture is posted here.";
        return false;
    }
    const int amount = pulse.playerBounty;
    if (!core::pay(character(), {amount, core::Currency::Gold})) {
        message = "You cannot pay the " + std::to_string(amount) + " gold order.";
        return false;
    }
    pulse.playerBounty = 0;
    pulse.bountyUntilDay = 0;
    character().notoriety = std::max(0, character().notoriety - 20);
    message = "You pay " + std::to_string(amount) + " gold and the order is withdrawn.";
    recordChronicle("market", "A capture order was settled in " +
        state_.currentTownId + ".", 1);
    return true;
}

void GameSession::rememberNpcEvent(const std::string& npcId, const std::string& text) {
    for (auto& npc : state_.world.npcs) {
        if (npc.persistentId != npcId) continue;
        npc.rememberedEvents.push_back("Day " + std::to_string(state_.world.day) +
            ": " + text);
        constexpr std::size_t kMemoryCap = 12;
        if (npc.rememberedEvents.size() > kMemoryCap)
            npc.rememberedEvents.erase(npc.rememberedEvents.begin(),
                npc.rememberedEvents.begin() +
                    (npc.rememberedEvents.size() - kMemoryCap));
        return;
    }
}

void GameSession::noteEncounteredTechnique(const std::string& techniqueId,
                                           const std::string& source) {
    if (techniqueId.empty()) return;
    auto [it, inserted] = state_.encounteredTechniques.emplace(techniqueId, source);
    if (!inserted && !source.empty() && it->second.find(source) == std::string::npos)
        it->second += it->second.empty() ? source : ", " + source;
}

std::vector<std::string> GameSession::availableTalkTopics(const std::string& npcId) const {
    std::vector<std::string> topics{"greeting", "rumors", "news", "directions",
        "person", "ties", "about_you", "upto"};
    const core::Npc* npc = findNpc(npcId);
    if (!npc) return topics;
    if (!npc->occupation.empty()) topics.push_back("work");
    if (!npc->spouseId.empty() || !npc->fatherId.empty() || !npc->motherId.empty())
        topics.push_back("family");
    for (const auto& stack : npc->character.inventory.stacks)
        if (stack.itemId.rfind("teleport_token", 0) == 0 && stack.quantity > 0) {
            topics.push_back("token");
            break;
        }
    if (favorTier(npcId) >= 2) topics.push_back("advice");
    if (!character().society.memberships.empty()) topics.push_back("factions");
    return topics;
}

bool GameSession::readNpcMood(const std::string& npcId, std::string& message) {
    const core::Npc* npc = findNpc(npcId);
    if (npc == nullptr || !npc->alive) { message = "They cannot be found."; return false; }
    const double insight = core::effectiveAttributeValue(character(), "insight");
    message = npc->character.name + " seems " + npcMood(*npc) + ".";
    if (insight >= balance_.social.moodReadInsightThreshold)
        message += " " + npcMoodReason(*npc);
    else
        message += " (More Insight would let you read them clearly.)";
    return true;
}

bool GameSession::charmNpc(const std::string& npcId, std::string& message) {
    auto it = std::find_if(state_.world.npcs.begin(), state_.world.npcs.end(),
        [&npcId](const core::Npc& entry) { return entry.persistentId == npcId; });
    if (it == state_.world.npcs.end() || !it->alive) {
        message = "They cannot be found.";
        return false;
    }
    if (it->settlementId != state_.currentTownId) {
        message = it->character.name + " is in another town.";
        return false;
    }
    if (it->lastCharmDay == state_.world.day) {
        message = "You already made an impression on " + it->character.name + " today.";
        return false;
    }
    it->lastCharmDay = state_.world.day;
    const int level = utilityEngine_.level(character(), "charm");
    const double chance = std::clamp(0.35 + level * 0.05, 0.1, 0.9);
    utilityEngine_.award(character(), "charm", 2.0);
    if (rng_.chance(chance)) {
        const int gain = balance_.social.charmBaseGain + level;
        state_.npcFavor[npcId] += gain;
        message = "Your words land well with " + it->character.name + " (+" +
            std::to_string(gain) + " favor).";
        return true;
    }
    message = it->character.name + " is not won over today.";
    return true;
}

bool GameSession::courtNpc(const std::string& npcId, std::string& message) {
    auto it = std::find_if(state_.world.npcs.begin(), state_.world.npcs.end(),
        [&npcId](const core::Npc& entry) { return entry.persistentId == npcId; });
    if (it == state_.world.npcs.end() || !it->alive) {
        message = "They cannot be found.";
        return false;
    }
    if (it->settlementId != state_.currentTownId) {
        message = it->character.name + " is in another town.";
        return false;
    }
    if (!character().spouseId.empty() || !it->spouseId.empty()) {
        message = "One of you is already married.";
        return false;
    }
    if (character().age < balance_.character.marriageAge ||
        it->character.age < balance_.character.marriageAge) {
        message = "Courtship waits until you are both of marriageable age.";
        return false;
    }
    if (it->lastCourtDay == state_.world.day) {
        message = "You already spent the day with " + it->character.name + ".";
        return false;
    }
    it->lastCourtDay = state_.world.day;
    it->courtship = std::min(5, it->courtship + 1);
    state_.npcFavor[npcId] += 3;
    rememberNpcEvent(npcId, "you spent an hour courting them");
    const std::string name = it->character.name;
    advanceHours(1.0);
    message = "You spend an hour with " + name + " (courtship " +
        std::to_string(std::min(5, it->courtship)) + "/5, favor " +
        favorTierName(favorTier(npcId)) + ").";
    return true;
}

bool GameSession::sendLetter(const std::string& npcId, const std::string& topic,
                             std::string& message) {
    const core::Npc* npc = findNpc(npcId);
    if (npc == nullptr || !npc->alive) {
        message = "They cannot be found.";
        return false;
    }
    core::LetterState letter;
    letter.id = "letter_" + std::to_string(state_.world.day) + "_" +
        std::to_string(static_cast<long long>(state_.letters.size()));
    letter.npcId = npcId;
    letter.npcName = npc->character.name;
    letter.topic = topic;
    letter.sentDay = state_.world.day;
    letter.deliverDay = state_.world.day + 1;
    state_.letters.push_back(std::move(letter));
    message = "Your letter to " + npc->character.name +
        " is sent; a reply should arrive tomorrow.";
    return true;
}

bool GameSession::acceptNpcRequest(const std::string& npcId, std::string& message) {
    auto it = std::find_if(state_.world.npcs.begin(), state_.world.npcs.end(),
        [&npcId](const core::Npc& entry) { return entry.persistentId == npcId; });
    if (it == state_.world.npcs.end() || !it->alive) {
        message = "They cannot be found.";
        return false;
    }
    if (!it->request.active) { message = "They have nothing to ask."; return false; }
    if (it->request.accepted) { message = "You already agreed to help."; return false; }
    it->request.accepted = true;
    message = "You agree to help " + it->character.name + ".";
    return true;
}

bool GameSession::declineNpcRequest(const std::string& npcId, std::string& message) {
    auto it = std::find_if(state_.world.npcs.begin(), state_.world.npcs.end(),
        [&npcId](const core::Npc& entry) { return entry.persistentId == npcId; });
    if (it == state_.world.npcs.end() || !it->request.active) {
        message = "They have nothing to ask.";
        return false;
    }
    state_.npcFavor[npcId] -= 1;
    message = "You decline. " + it->character.name + " hides their disappointment.";
    it->request = {};
    return true;
}

bool GameSession::fulfillNpcRequest(const std::string& npcId, std::string& message) {
    auto it = std::find_if(state_.world.npcs.begin(), state_.world.npcs.end(),
        [&npcId](const core::Npc& entry) { return entry.persistentId == npcId; });
    if (it == state_.world.npcs.end() || !it->request.active) {
        message = "They have nothing to ask.";
        return false;
    }
    if (!it->request.accepted) { message = "Accept their errand first."; return false; }
    const core::NpcRequestState request = it->request;
    if (request.kind == "commission") {
        const auto* stack = [&]() -> core::InventoryStack* {
            for (const auto& crafted : state_.crafting.craftedItems) {
                if (crafted.matchedSchematicId != request.itemId) continue;
                if (auto* found = character().inventory.stackFor(crafted.instanceId))
                    return found;
            }
            return nullptr;
        }();
        if (stack == nullptr) {
            const auto* schematic = data_.crafting().schematic(request.itemId);
            message = "You have not crafted a " +
                std::string(schematic ? schematic->name : request.itemId) +
                " yet.";
            return false;
        }
        const auto defIt = items_.items().find(stack->itemId);
        const double weight = defIt == items_.items().end() ? 0.0 : defIt->second.weight;
        const std::string handedOverInstance = stack->instanceId;
        if (!character().inventory.removeInstance(handedOverInstance, stack->itemId, weight)) {
            message = "Could not hand over the commission item.";
            return false;
        }
        state_.crafting.craftedItems.erase(std::remove_if(
            state_.crafting.craftedItems.begin(), state_.crafting.craftedItems.end(),
            [&handedOverInstance](const core::CraftedItemInstance& crafted) {
                return crafted.instanceId == handedOverInstance;
            }), state_.crafting.craftedItems.end());
    } else if (request.kind == "deliver") {
        const auto itemIt = items_.items().find(request.itemId);
        if (itemIt == items_.items().end() ||
            !character().inventory.remove(request.itemId, request.quantity,
                itemIt->second.weight)) {
            message = "You still need " + std::to_string(request.quantity) + "x " +
                (itemIt == items_.items().end() ? request.itemId : itemIt->second.name) + ".";
            return false;
        }
    } else if (request.kind == "mediate") {
        const std::string targetId = request.targetNpcId;
        advanceHours(1.0);
        it = std::find_if(state_.world.npcs.begin(), state_.world.npcs.end(),
            [&npcId](const core::Npc& entry) { return entry.persistentId == npcId; });
        auto targetIt = std::find_if(state_.world.npcs.begin(), state_.world.npcs.end(),
            [&targetId](const core::Npc& entry) { return entry.persistentId == targetId; });
        if (it == state_.world.npcs.end() || targetIt == state_.world.npcs.end()) {
            message = "The quarrel has moved on before you could mediate.";
            return false;
        }
        systems::SocietyEngine::adjustRelationship(it->character.society,
            targetId, 14.0, 8.0, state_.world.day,
            "you mediated their quarrel", "acquaintance");
        systems::SocietyEngine::adjustRelationship(targetIt->character.society,
            npcId, 14.0, 8.0, state_.world.day,
            "you mediated their quarrel", "acquaintance");
        rememberNpcEvent(targetId, "you mediated a quarrel with " +
            it->character.name);
    } else {
        advanceHours(1.0);
        it = std::find_if(state_.world.npcs.begin(), state_.world.npcs.end(),
            [&npcId](const core::Npc& entry) { return entry.persistentId == npcId; });
        if (it == state_.world.npcs.end()) { message = "They are gone."; return false; }
    }
    state_.npcFavor[npcId] += request.rewardFavor;
    core::credit(character(), {request.rewardGold, core::Currency::Gold});
    it->request = {};
    rememberNpcEvent(npcId, "you completed their errand");
    message = it->character.name + " thanks you. Favor +" +
        std::to_string(request.rewardFavor) + ", gold +" +
        std::to_string(request.rewardGold) + ".";
    recordEvent(core::DomainEventType::World, message);
    return true;
}

std::string GameSession::talkToNpc(const std::string& npcId, const std::string& topic,
                                   const std::string& subjectId) const {
    const core::Npc* npc = findNpc(npcId);
    if (npc == nullptr || !npc->alive) return "They cannot be found.";
    if (npc->settlementId != state_.currentTownId)
        return npc->character.name + " is in another town.";
    if (topic == "rumors") {
        if (const auto pulseIt = state_.townPulse.find(state_.currentTownId);
            pulseIt != state_.townPulse.end() && !pulseIt->second.activeEventMessage.empty())
            return pulseIt->second.activeEventMessage;
        for (auto it = state_.chronicle.rbegin(); it != state_.chronicle.rend(); ++it) {
            if (it->townId != state_.currentTownId || it->importance <= 0) continue;
            return npc->character.name + " lowers their voice: \"" + it->text + "\"";
        }
        return "Quiet days. Stock moves, the weather turns, and little else.";
    }
    if (topic == "news") {
        const auto digest = townDigest(state_.currentTownId, 3);
        std::string text = npc->character.name + " shares the town's talk: ";
        for (std::size_t i = 0; i < digest.size(); ++i) {
            if (i > 0) text += " ";
            text += digest[i];
        }
        return text;
    }
    if (topic == "greeting") {
        if (!npc->dialogue.empty()) return npc->dialogue;
        return npc->character.name + " greets you with a " +
            (favorTier(npcId) >= 2 ? "warm smile" : "polite nod") + ".";
    }
    if (topic == "about_you") {
        std::string text = npc->character.name + " considers you. ";
        if (character().notoriety >= 150)
            text += "Your name is spoken carefully; the wanted boards carry it.";
        else if (character().fame >= 20)
            text += "They have heard of your deeds.";
        else if (character().fame > 0)
            text += "They recognize you, perhaps from the arena.";
        else
            text += "You are a stranger to them, for now.";
        text += " To them you are " + favorTierName(favorTier(npcId)) + ".";
        if (!npc->rememberedEvents.empty())
            text += " They remember: " + npc->rememberedEvents.back() + ".";
        return text;
    }
    if (topic == "factions") {
        if (character().society.memberships.empty())
            return npc->character.name + " asks whether you belong to anyone. You do not.";
        std::string text = npc->character.name + " weighs your affiliations: ";
        bool first = true;
        for (const auto& membership : character().society.memberships) {
            std::string orgName = membership.organizationId;
            for (const auto& organization : data_.organizations())
                if (organization.id == membership.organizationId) {
                    orgName = organization.name;
                    break;
                }
            if (!first) text += "; ";
            first = false;
            text += orgName + " (" + membership.rankId + ", reputation " +
                std::to_string(static_cast<int>(membership.reputation)) + ")";
            if (membership.affiliationConcealed) text += " - kept quiet";
        }
        for (const auto& [orgId, relations] : state_.organizationRelations) {
            (void)orgId;
            for (const auto& [targetId, relation] : relations) {
                if (relation <= -50) text += ". There is bad blood with " + targetId;
                else if (relation >= 50) text += ". Your people are close with " + targetId;
            }
        }
        return text + ".";
    }
    if (topic == "work") {
        std::string text = npc->character.name + " works as " + npc->occupation + ".";
        if (const auto* town = townEngine_.town(npc->settlementId)) {
            for (const auto& building : town->buildings)
                if (building.id == npc->workplaceId)
                    text += " Their post is " + building.name + ".";
        }
        return text + " " + npcPresence(*npc) + ".";
    }
    if (topic == "family") {
        std::string text = npc->character.name;
        if (!npc->spouseId.empty()) {
            if (npc->spouseId == "player") text += " is married to you";
            else if (const core::Npc* spouse = findNpc(npc->spouseId))
                text += " is married to " + spouse->character.name;
            else text += " has a spouse elsewhere";
            text += ".";
        } else {
            text += " is unmarried.";
        }
        int children = 0;
        for (const auto& other : state_.world.npcs)
            if (other.fatherId == npcId || other.motherId == npcId) ++children;
        if (children > 0) text += " They have " + std::to_string(children) + " child(ren).";
        return text;
    }
    if (topic == "advice") {
        if (npc->drive == "wealth")
            return npc->character.name + " says: \"Coin hides in things people need before they know it.\"";
        if (npc->drive == "duty")
            return npc->character.name + " says: \"A town sleeps easy because someone stays awake.\"";
        if (npc->drive == "cultivation")
            return npc->character.name + " says: \"The realm tests the patient, not the strong.\"";
        if (npc->drive == "family")
            return npc->character.name + " says: \"Blood answers blood. Keep yours close.\"";
        return npc->character.name + " says: \"Eat when you can, sleep when you must, and keep your blade dry.\"";
    }
    if (topic == "about_someone" && !subjectId.empty()) {
        const core::Npc* subject = findNpc(subjectId);
        if (subject == nullptr) return "You know no such person.";
        std::string relation;
        if (npc->spouseId == subjectId) relation = "my spouse";
        else if (npc->fatherId == subjectId) relation = "my father";
        else if (npc->motherId == subjectId) relation = "my mother";
        else if (subject->spouseId == npcId) relation = "married to me";
        else if (subject->settlementId != npc->settlementId) relation = "from another town";
        else relation = "a neighbour";
        std::string text = npc->character.name + " speaks of " + subject->character.name +
            " (" + relation + ").";
        for (const auto& rel : npc->character.society.relationships) {
            if (rel.otherCharacterId != subjectId) continue;
            text += " Their feeling runs " + rel.namedState + ".";
            if (!rel.rememberedEvents.empty())
                text += " They remember: " + rel.rememberedEvents.back() + ".";
            break;
        }
        return text;
    }
    if (topic == "directions") {
        std::string best;
        int bestHours = 1 << 30;
        if (const auto* town = townEngine_.town(state_.currentTownId)) {
            for (const auto& [townId, hours] : town->travelHours) {
                if (hours < bestHours) {
                    bestHours = hours;
                    const auto* destination = townEngine_.town(townId);
                    best = destination ? destination->name : townId;
                }
            }
        }
        if (best.empty()) return "There is nowhere nearer than here.";
        return "The nearest town is " + best + ", about " +
            std::to_string(bestHours) + " hours by road.";
    }
    if (topic == "ties") {
        return npc->character.name + "'s ties: " + npcSocialSummary(*npc);
    }
    if (topic == "person") {
        std::string realmName = npc->character.cultivation.realmId;
        for (const auto& realm : data_.realms())
            if (realm.id == realmName) realmName = realm.name;
        std::string text = npc->character.name + ", " + npc->occupation +
            ", " + std::to_string(npc->character.age) + " years old, " + realmName;
        if (!npc->goal.empty()) text += "; currently set to " + npc->goal;
        if (!npc->spouseId.empty() && npc->spouseId != "player") {
            if (const core::Npc* spouse = findNpc(npc->spouseId))
                text += "; married to " + spouse->character.name;
        } else if (npc->spouseId == "player") {
            text += "; married to you";
        }
        // Sharp-eyed counterparties may see through concealed affiliations.
        {
            const double observerDiscover =
                perceptionEngine_.discoverScore(npc->character);
            for (const auto& membership : state_.character.society.memberships) {
                if (!membership.affiliationConcealed) continue;
                const double concealment = 20.0 + membership.loyalty * 2.0;
                if (systems::SocietyEngine::isAffiliationKnown(membership, false, false,
                        observerDiscover, concealment)) {
                    text += ". " + npc->character.name +
                        " eyes you knowingly; your hidden affiliation shows through";
                    break;
                }
            }
        }
        text += ".";
        return text;
    }
    if (topic == "upto") {
        std::string text = npc->character.name + " is ";
        if (npc->goal.empty()) text += "going about their day";
        else if (npc->goal == "eat") text += "looking for food";
        else if (npc->goal == "sleep") text += "off to rest";
        else if (npc->goal == "treat") text += "seeking treatment";
        else if (npc->goal == "cultivate") text += "cultivating";
        else if (npc->goal == "socialize") text += "visiting family";
        else if (npc->goal == "teach") text += "teaching";
        else if (npc->goal == "guard") text += "keeping watch";
        else if (npc->goal == "serve") text += "tending customers";
        else text += "working";
        text += ". Driven by " + (npc->drive.empty() ? "survival" : npc->drive) + ".";
        return text;
    }
    if (topic == "token") {
        for (const auto& stack : npc->character.inventory.stacks) {
            if (stack.itemId.rfind("teleport_token", 0) == 0 && stack.quantity > 0) {
                const auto defIt = items_.items().find(stack.itemId);
                const int price = defIt == items_.items().end() ? 0
                    : static_cast<int>(std::ceil(defIt->second.value * 1.5));
                return npc->character.name + " carries a teleport token and would "
                    "part with it for " + std::to_string(price) + " (use the Buy button).";
            }
        }
        return npc->character.name + " carries no teleport token.";
    }
    if (!npc->dialogue.empty()) return npc->dialogue;
    return npc->character.name + " nods politely.";
}

int GameSession::hirePrice(const std::string& npcId) const {
    const core::Npc* npc = findNpc(npcId);
    if (npc == nullptr) return 0;
    const auto found = balance_.mind.drives.find(npc->drive);
    return found == balance_.mind.drives.end() ? 50 : found->second.hirePrice;
}

bool GameSession::giftToNpc(const std::string& npcId, const std::string& itemId,
                            std::string& message) {
    const core::Npc* npc = findNpc(npcId);
    if (npc == nullptr || !npc->alive) { message = "They cannot be found."; return false; }
    if (npc->settlementId != state_.currentTownId) {
        message = npc->character.name + " is in another town.";
        return false;
    }
    if (state_.npcFavor[npcId] <= -20) {
        message = npc->character.name + " refuses your gift.";
        return false;
    }
    const auto defIt = items_.items().find(itemId);
    if (defIt == items_.items().end()) { message = "No such item."; return false; }
    if (!character().inventory.remove(itemId, 1, defIt->second.weight)) {
        message = "That gift is not in your inventory.";
        return false;
    }
    if (itemId == core::GoldCoinItemId) core::syncGoldCoinsFromInventory(character());
    double value = static_cast<double>(defIt->second.value) /
        std::max(1.0, balance_.social.giftValueDivisor);
    const std::string& category = defIt->second.category;
    const bool matchesDrive =
        (npc->drive == "cultivation" &&
            (category == "pill" || category == "manual" || category == "weapon")) ||
        (npc->drive == "survival" && category == "food") ||
        (npc->drive == "wealth" &&
            (category == "material" || category == "treasure" || category == "currency")) ||
        (npc->drive == "duty" &&
            (category == "weapon" || category == "armor")) ||
        (npc->drive == "family" && category == "food");
    if (matchesDrive) value *= 1.0 + balance_.social.giftPreferenceBonus;
    const int gained = std::max(1, static_cast<int>(std::lround(value)));
    state_.npcFavor[npcId] += gained;
    utilityEngine_.award(character(), "charm", 2.0);
    message = "You give the " + defIt->second.name + " to " + npc->character.name +
        " (+" + std::to_string(gained) + " favor)." +
        (matchesDrive ? " They clearly treasure it." : "");
    for (auto& entry : state_.world.npcs) {
        if (entry.persistentId != npcId) continue;
        systems::SocietyEngine::recordRelationshipEvent(entry.character.society,
            "player", "gifted", "Received " + defIt->second.name);
        break;
    }
    rememberNpcEvent(npcId, "received " + defIt->second.name + " from you");
    recordEvent(core::DomainEventType::Item, message);
    return true;
}

void GameSession::appendEquippedLoot(const core::Character& owner) {
    // Drop the actual equipped items (including generated signature gear) with
    // their instance identity and durability. Never duplicate an item already
    // in the pending pile from the rolled loot table.
    std::set<std::string> already;
    if (state_.pendingLoot.active)
        for (const auto& entry : state_.pendingLoot.entries)
            if (!entry.itemId.empty()) already.insert(entry.itemId);
    if (!state_.pendingLoot.active) {
        state_.pendingLoot.active = true;
        state_.pendingLoot.sourceName = owner.name;
        state_.pendingLoot.sourceKind = "npc";
        state_.pendingLoot.townId = state_.currentTownId;
        state_.pendingLoot.expiresDay = state_.world.day + 2;
    }
    for (const auto& [slot, equipped] : owner.inventory.equipmentSlots) {
        (void)slot;
        if (equipped.empty()) continue;
        const core::InventoryStack* stack = nullptr;
        for (const auto& candidate : owner.inventory.stacks)
            if (candidate.itemId == equipped ||
                (!candidate.instanceId.empty() && candidate.instanceId == equipped)) {
                stack = &candidate;
                break;
            }
        if (stack == nullptr) continue;
        const auto itemFound = items_.items().find(stack->itemId);
        if (itemFound == items_.items().end()) continue;
        if (!already.insert(stack->itemId).second) continue;
        core::LootEntry entry;
        entry.entryId = "equiploot" + std::to_string(state_.pendingLoot.entries.size());
        entry.itemId = stack->itemId;
        entry.quantity = 1;
        entry.instanceId = stack->instanceId;
        entry.durability = stack->durability;
        state_.pendingLoot.entries.push_back(std::move(entry));
    }
}

void GameSession::awardNpcInventoryPile(const core::Npc& npc) {
    core::PendingLoot pile;
    pile.active = true;
    pile.sourceName = npc.character.name;
    pile.sourceKind = "npc";
    pile.townId = state_.currentTownId;
    pile.expiresDay = state_.world.day + 2;
    std::size_t index = 0;
    for (const auto& stack : npc.character.inventory.stacks) {
        if (stack.quantity <= 0 || stack.itemId == core::GoldCoinItemId) continue;
        core::LootEntry entry;
        entry.entryId = "loot" + std::to_string(index++);
        entry.itemId = stack.itemId;
        entry.quantity = stack.quantity;
        entry.instanceId = stack.instanceId;
        entry.durability = stack.durability;
        pile.entries.push_back(std::move(entry));
    }
    if (npc.character.goldCoins > 0) {
        core::LootEntry entry;
        entry.entryId = "loot" + std::to_string(index++);
        entry.quantity = npc.character.goldCoins;
        entry.currency = core::Currency::Gold;
        entry.isCurrency = true;
        pile.entries.push_back(entry);
    }
    if (npc.character.spiritStones > 0) {
        core::LootEntry entry;
        entry.entryId = "loot" + std::to_string(index++);
        entry.quantity = npc.character.spiritStones;
        entry.currency = core::Currency::SpiritStones;
        entry.isCurrency = true;
        pile.entries.push_back(entry);
    }
    if (pile.entries.empty()) return;
    if (state_.pendingLoot.active) {
        std::size_t offset = state_.pendingLoot.entries.size();
        for (auto& entry : pile.entries) {
            entry.entryId = "loot" + std::to_string(offset++) + "_" + entry.entryId;
            state_.pendingLoot.entries.push_back(std::move(entry));
        }
        state_.pendingLoot.expiresDay = std::max(state_.pendingLoot.expiresDay,
            pile.expiresDay);
    } else {
        state_.pendingLoot = std::move(pile);
    }
    recordEvent(core::DomainEventType::World,
        "Everything " + npc.character.name + " carried is on the ground. Examine the loot.");
}

void GameSession::awardBackgroundLootPile(const core::Npc& npc) {
    std::string tableId = "traveler";
    if (npc.occupation.find("Guard") != std::string::npos ||
        npc.occupation.find("Captain") != std::string::npos)
        tableId = "road_patrol";
    else if (npc.occupation.find("Merchant") != std::string::npos ||
             npc.occupation.find("Caravan") != std::string::npos)
        tableId = "merchant_caravan";
    else if (npc.realmTier >= 2)
        tableId = "rogue_cultivator";
    awardLootPile(tableId, npc.character.name, "npc");
    // Rare surprise: one out-of-table low-tier item.
    if (rng_.chance(0.05)) {
        std::vector<std::string> candidates;
        for (const auto& [itemId, definition] : items_.items()) {
            if (definition.tier <= 1 && !definition.unique &&
                definition.category != "combat_skill" &&
                definition.category != "material_codex")
                candidates.push_back(itemId);
        }
        if (!candidates.empty()) {
            const std::string& pick =
                candidates[static_cast<std::size_t>(
                    rng_.rangeInt(0, static_cast<int>(candidates.size()) - 1))];
            if (state_.pendingLoot.active) {
                core::LootEntry entry;
                entry.entryId = "loot_surprise_" +
                    std::to_string(state_.pendingLoot.entries.size());
                entry.itemId = pick;
                entry.quantity = 1;
                state_.pendingLoot.entries.push_back(std::move(entry));
                recordEvent(core::DomainEventType::World,
                    "Something unexpected turns up among " + npc.character.name +
                    "'s possessions.");
            }
        }
    }
}

bool GameSession::takeLootEntry(const std::string& entryId, int quantity, std::string& message) {
    auto& pile = state_.pendingLoot;
    if (!pile.active) {
        message = "There is no loot to take.";
        return false;
    }
    const auto it = std::find_if(pile.entries.begin(), pile.entries.end(),
        [&entryId](const core::LootEntry& entry) { return entry.entryId == entryId; });
    if (it == pile.entries.end()) {
        message = "That loot is no longer there.";
        return false;
    }
    if (it->isCurrency) {
        const int amount = quantity <= 0 ? it->quantity : std::min(quantity, it->quantity);
        core::credit(character(), {amount, it->currency});
        it->quantity -= amount;
        message = "Took " + core::formatCurrency({amount, it->currency}) + ".";
        if (it->quantity <= 0) pile.entries.erase(it);
    } else {
        const auto defIt = items_.items().find(it->itemId);
        if (defIt == items_.items().end()) {
            message = "That item is no longer registered.";
            return false;
        }
        const core::ItemDefinition& definition = defIt->second;
        const bool instanced = !it->instanceId.empty() ||
            definition.category == "weapon" || definition.category == "armor" ||
            definition.stackLimit <= 1;
        if (instanced) {
            const std::string instanceId = it->instanceId.empty()
                ? character().inventory.newInstanceId(it->itemId) : it->instanceId;
            const int durability = it->durability > 0 ? it->durability
                : definition.maximumDurability;
            if (!character().inventory.addInstance(definition, instanceId, durability)) {
                message = "The pack cannot hold " + definition.name + " (too heavy).";
                return false;
            }
            if (definition.id == core::GoldCoinItemId)
                core::syncGoldCoinsFromInventory(character());
            if (pile.stolen) {
                if (auto* stack = character().inventory.stackFor(instanceId)) {
                    stack->stolen = true;
                    stack->stolenDay = state_.world.day;
                }
            }
            message = "Took " + definition.name + ".";
            pile.entries.erase(it);
        } else {
            const int amount = quantity <= 0 ? it->quantity
                : std::min(quantity, it->quantity);
            if (!character().inventory.add(definition, amount)) {
                message = "The pack cannot hold " + definition.name + " (too heavy).";
                return false;
            }
            if (definition.id == core::GoldCoinItemId)
                core::syncGoldCoinsFromInventory(character());
            if (pile.stolen) {
                for (auto& stack : character().inventory.stacks)
                    if (stack.itemId == it->itemId) {
                        stack.stolen = true;
                        stack.stolenDay = state_.world.day;
                    }
            }
            it->quantity -= amount;
            message = "Took " + std::to_string(amount) + "x " + definition.name + ".";
            if (it->quantity <= 0) pile.entries.erase(it);
        }
    }
    if (pile.entries.empty()) {
        pile.active = false;
        pile.sourceName.clear();
        pile.sourceKind.clear();
    }
    return true;
}

void GameSession::discardLootOnTravel() {
    if (!state_.pendingLoot.active) return;
    if (!state_.pendingLoot.entries.empty())
        recordEvent(core::DomainEventType::World,
            "You leave the " + state_.pendingLoot.sourceName + " loot behind.");
    state_.pendingLoot = {};
}

bool GameSession::atProperty(const std::string& propertyId) const {
    if (propertyId.empty() || presentPropertyId_ != propertyId) return false;
    const auto* property = data_.property(propertyId);
    return property != nullptr && property->townId == state_.currentTownId &&
        state_.ownedProperties.contains(propertyId) &&
        state_.currentLocationId.empty() && !state_.inLocalArea;
}

bool GameSession::isOrganicMaterial(const std::string& itemId) const {
    const auto* material = data_.crafting().material(itemId);
    if (!material) return false;
    static const char* organicComposition[] = {"plant", "fungus", "beast", "blood"};
    for (const char* key : organicComposition)
        if (material->composition.contains(key) && material->composition.at(key) > 0.0)
            return true;
    if (material->category == "fungus" || material->category == "herb" ||
        material->category == "plant")
        return true;
    return std::find(material->tags.begin(), material->tags.end(), "edible") !=
        material->tags.end();
}

GameSession::RawFoodProfile GameSession::rawFoodProfile(const std::string& itemId) const {
    RawFoodProfile profile;
    const auto* material = data_.crafting().material(itemId);
    if (!material || !isOrganicMaterial(itemId)) return profile;
    profile.organic = true;
    double digestible = 0.0;
    for (const char* key : {"plant", "fungus", "beast", "blood"})
        if (material->composition.contains(key))
            digestible += material->composition.at(key);
    // Raw organic matter is poor fare: enough to ward off hunger, never a
    // replacement for cooked dishes. Refined/cooked items keep their data.
    profile.hungerReduction = std::clamp(3.0 + material->mass * 60.0 * digestible +
        material->potency * 2.0, 3.0, 28.0);
    const auto trait = [material](const char* key) {
        const auto found = material->traits.find(key);
        return found == material->traits.end() ? 0.0 : found->second;
    };
    const double spiritual = trait("spiritualDensity") + trait("qiConductivity") * 0.5 +
        trait("spiritResonance") * 0.5;
    // Raw material benefits stay far below cooked/pill values and the Eat gate
    // still requires meaningful hunger.
    profile.qiRecoveryPercent = std::clamp(spiritual * 0.8, 0.0, 5.0);
    profile.fatigueRecovery = std::clamp(trait("tonic") + trait("medicinal") * 0.5,
        0.0, 4.0);
    profile.toxicity = trait("toxicity") + trait("poison");
    if (profile.toxicity >= 1.0) profile.risk = "Toxic unless prepared";
    else if (!material->traits.empty()) profile.risk = "Raw: weaker than cooked food";
    return profile;
}

std::string GameSession::weatherKindFor(const std::string& townId) const {
    const auto it = state_.townPulse.find(townId);
    if (it == state_.townPulse.end() || it->second.weatherKind.empty()) return "clear";
    return it->second.weatherKind;
}

GameSession::TravelQuote GameSession::finishTravelQuote(TravelQuote quote) const {
    quote.weatherMultiplier = weatherTravelMultiplier(state_.currentTownId);
    quote.mountMultiplier = mountTravelFactor();
    double moveFactor = movementTravelFactor();
    quote.usesMovementArt = moveFactor < 1.0;
    quote.movementArtBlocked = false;
    quote.divineSenseCost = 0.0;
    if (quote.usesMovementArt && quote.baseMinutes > 0) {
        const double estimated = quote.baseMinutes * quote.weatherMultiplier *
            quote.mountMultiplier * quote.ropeMultiplier * moveFactor;
        const double cost = movementTravelDivineSenseCost(estimated);
        // Read-only mirror of NeedsEngine::spendDivineSense (which first
        // clamps the pool to its maximum): afford iff clamped current pays.
        const double available = std::min(character().divineSense.current,
            needsEngine_.divineSenseMaximum(character()));
        if (cost > 0.0 && available + 1.0e-9 < cost) {
            moveFactor = 1.0;
            quote.movementArtBlocked = true;
            quote.usesMovementArt = false;
        } else {
            quote.divineSenseCost = cost;
        }
    }
    quote.movementMultiplier = moveFactor;
    quote.effectiveMinutes = quote.baseMinutes <= 0 ? 0
        : std::max(1, static_cast<int>(std::ceil(quote.baseMinutes *
              quote.weatherMultiplier * quote.mountMultiplier *
              quote.movementMultiplier * quote.ropeMultiplier)));
    quote.usesTransit = quote.effectiveMinutes > balance_.world.instantTravelMaxMinutes;
    quote.valid = true;
    return quote;
}

GameSession::TravelQuote GameSession::quoteTravelToTown(const std::string& townId) const {
    TravelQuote quote;
    quote.destinationId = townId;
    quote.toTown = true;
    if (townEngine_.town(townId) == nullptr) return quote;
    int travelHours = 4;
    if (const auto* origin = townEngine_.town(state_.currentTownId)) {
        const auto found = origin->travelHours.find(townId);
        if (found != origin->travelHours.end()) travelHours = std::max(0, found->second);
    }
    int remainingBaseMinutes = travelHours * 60;
    if (!state_.roadSegmentFromTown.empty() && !state_.roadSegmentToTown.empty()) {
        if (townId == state_.roadSegmentToTown)
            remainingBaseMinutes = std::max(30, travelHours * 60 -
                state_.roadSegmentTraveledMinutes);
        else if (townId == state_.roadSegmentFromTown)
            remainingBaseMinutes =
                std::max(30, state_.roadSegmentTraveledMinutes);
    }
    quote.baseMinutes = remainingBaseMinutes;
    return finishTravelQuote(quote);
}

GameSession::TravelQuote GameSession::quoteTravelToLocation(const std::string& locationId) const {
    TravelQuote quote;
    quote.destinationId = locationId;
    quote.toTown = false;
    const auto* location = data_.location(locationId);
    if (!location || location->townId != state_.currentTownId) return quote;
    const int cumulativeMinutes = location->travelMinutes > 0
        ? location->travelMinutes : std::max(0, location->travelHours) * 60;
    int baseMinutes = cumulativeMinutes;
    const auto* previousLocation = state_.currentLocationId.empty()
        ? nullptr : data_.location(state_.currentLocationId);
    if (previousLocation != nullptr && previousLocation->kind == "waystation" &&
        location->kind == "waystation" &&
        ((previousLocation->townId == location->townId &&
          previousLocation->routeToTownId == location->routeToTownId) ||
         (previousLocation->townId == location->routeToTownId &&
          previousLocation->routeToTownId == location->townId))) {
        const int prevCumulative = previousLocation->travelMinutes > 0
            ? previousLocation->travelMinutes
            : std::max(0, previousLocation->travelHours) * 60;
        int prevFromDestTown = prevCumulative;
        if (previousLocation->townId != location->townId) {
            int totalMinutes = 0;
            if (const auto* destTown = townEngine_.town(location->townId)) {
                const auto found = destTown->travelHours.find(
                    location->routeToTownId);
                if (found != destTown->travelHours.end())
                    totalMinutes = found->second * 60;
            }
            if (totalMinutes > 0) prevFromDestTown = totalMinutes - prevCumulative;
        }
        baseMinutes = std::max(30, std::abs(cumulativeMinutes - prevFromDestTown));
    }
    quote.baseMinutes = baseMinutes;
    const bool ropeHelps = (location->kind == "cliffside" || location->kind == "peak") &&
        [this] {
            const auto slotIt =
                character().inventory.equipmentSlots.find("tool_climbing");
            if (slotIt == character().inventory.equipmentSlots.end()) return false;
            const auto* stack = character().inventory.stackFor(slotIt->second);
            return stack != nullptr && stack->durability > 0;
        }();
    quote.ropeMultiplier = ropeHelps ? 0.8 : 1.0;
    return finishTravelQuote(quote);
}

GameSession::TravelQuote GameSession::quoteLeaveLocation() const {
    TravelQuote quote;
    quote.destinationId = state_.currentTownId;
    quote.toTown = true;
    const auto* location = state_.currentLocationId.empty()
        ? nullptr : data_.location(state_.currentLocationId);
    if (location == nullptr) return quote;
    quote.baseMinutes = location->travelMinutes > 0
        ? location->travelMinutes
        : std::max(0, location->travelHours) * 60;
    // Rope/climbing aid applies only when leaving a cliffside/peak location,
    // never to town-to-town routes.
    const bool ropeHelps = location != nullptr &&
        (location->kind == "cliffside" || location->kind == "peak") &&
        [this] {
            const auto slotIt =
                character().inventory.equipmentSlots.find("tool_climbing");
            if (slotIt == character().inventory.equipmentSlots.end()) return false;
            const auto* stack = character().inventory.stackFor(slotIt->second);
            return stack != nullptr && stack->durability > 0;
        }();
    quote.ropeMultiplier = ropeHelps ? 0.8 : 1.0;
    return finishTravelQuote(quote);
}

double GameSession::weatherTravelMultiplier(const std::string& townId) const {
    const std::string weather = weatherKindFor(townId);
    const auto equippedId = [this](const char* slot) -> std::string {
        const auto slotIt = character().inventory.equipmentSlots.find(slot);
        if (slotIt == character().inventory.equipmentSlots.end()) return {};
        const auto* stack = character().inventory.stackFor(slotIt->second);
        return stack != nullptr && stack->durability > 0 ? stack->itemId : std::string{};
    };
    if (weather == "storm") return equippedId("body") == "rain_cloak" ? 1.25 : 1.5;
    if (weather == "rain") return equippedId("body") == "rain_cloak" ? 1.0 : 1.25;
    if (weather == "snow") return equippedId("accessory") == "winter_boots" ? 1.0 : 1.25;
    return 1.0;
}

double GameSession::guardStaffingFactor(const std::string& townId) const {
    const auto it = state_.townPulse.find(townId);
    if (it == state_.townPulse.end()) return 1.0;
    return std::clamp(1.0 - it->second.completedGuardShifts * 0.1, 0.3, 1.0);
}

std::vector<GameSession::ClinicInfo> GameSession::currentTownClinics() const {
    std::vector<ClinicInfo> clinics;
    const auto* town = townEngine_.town(state_.currentTownId);
    if (!town) return clinics;
    const auto& tiers = balance_.injury.doctorTiers;
    for (const auto& building : town->buildings) {
        if (building.serviceType != "clinic" && building.serviceType != "healing_clinic") continue;
        ClinicInfo info;
        info.buildingId = building.id;
        info.name = building.name;
        const int tierIndex = std::clamp(building.doctorTier, 1,
            std::max(1, static_cast<int>(tiers.size()))) - 1;
        const auto& tier = tiers.empty()
            ? config::InjuryBalance::DoctorTierBalance{"novice", "Novice Physician", 0.8, 1.0}
            : tiers[static_cast<std::size_t>(tierIndex)];
        info.doctorTier = tierIndex + 1;
        info.doctorName = tier.name;
        info.minNodeIntegrity = tier.minNodeIntegrity;
        info.fee = std::max(1, static_cast<int>(std::ceil(
            balance_.injury.clinicTreatmentFee * tier.feeMultiplier)));
        std::string reason;
        info.open = townEngine_.serviceAvailable(state_, *town, building.id, reason);
        info.reason = info.open ? "" : (reason.empty() ? "No doctor is on duty." : reason);
        clinics.push_back(std::move(info));
    }
    std::sort(clinics.begin(), clinics.end(), [](const ClinicInfo& a, const ClinicInfo& b) {
        return a.doctorTier > b.doctorTier;
    });
    return clinics;
}

bool GameSession::isInsideClinic(const std::string& buildingId) const {
    if (buildingId.empty() || state_.currentTownId.empty()) return false;
    const auto* town = townEngine_.town(state_.currentTownId);
    if (!town) return false;
    const auto* building = townEngine_.townBuilding(*town, buildingId);
    if (!building || (building->serviceType != "clinic" &&
                      building->serviceType != "healing_clinic"))
        return false;
    return systems::TownMapEngine::space(state_, state_.currentTownId).currentBuildingId ==
        buildingId;
}

bool GameSession::injuryTreatableAtClinic(const core::Injury& injury, const ClinicInfo& clinic,
                                          std::string& reason) const {
    const auto nodeIt = character().anatomy.nodes.find(injury.anatomyNode);
    if (nodeIt == character().anatomy.nodes.end()) {
        reason = "The injured body part cannot be found.";
        return false;
    }
    const auto& node = nodeIt->second;
    if (node.dismembered || node.destroyed || node.maximumIntegrity <= 0.0 ||
        node.integrity <= 0.0) {
        reason = "That body part is permanently lost and cannot be restored.";
        return false;
    }
    const double fraction = node.integrity / std::max(0.001, node.maximumIntegrity);
    if (fraction + 1.0e-9 < clinic.minNodeIntegrity) {
        reason = "Requires " + std::to_string(static_cast<int>(
            std::ceil(clinic.minNodeIntegrity * 100.0))) +
            "% node health or better; " + node.name + " is at " +
            std::to_string(static_cast<int>(std::floor(fraction * 100.0))) + "%.";
        return false;
    }
    if (!injury.requiresTreatment && injury.healingHoursRemaining <= 0.0) {
        reason = "That injury is already healing normally.";
        return false;
    }
    reason.clear();
    return true;
}

double GameSession::propertyBedQuality(const std::string& propertyId) const {
    const auto* definition = data_.property(propertyId);
    double quality = definition ? definition->bedQuality : 1.0;
    const auto ownedIt = state_.ownedProperties.find(propertyId);
    if (ownedIt != state_.ownedProperties.end() &&
        ownedIt->second.hasReadyFacility("guest_rooms", state_.world.day))
        quality += 0.3;
    return quality;
}

int GameSession::propertyStorageCapacity(const std::string& propertyId) const {
    const auto* definition = data_.property(propertyId);
    if (!definition) return 0;
    int capacity = definition->storageCapacity;
    const auto ownedIt = state_.ownedProperties.find(propertyId);
    if (ownedIt != state_.ownedProperties.end() &&
        ownedIt->second.hasReadyFacility("storage_warehouse", state_.world.day))
        capacity += 120;
    return capacity;
}

TrainingFacilityInfo GameSession::trainingFacilityInfo(
        const std::string& activityId, const std::string& buildingId,
        const std::string& locationId) const {
    TrainingFacilityInfo info;
    const auto* activity = activityDefinition(activityId);
    if (activity == nullptr || activity->category != "training")
        return info;
    info.training = true;

    // Home facilities: the training room's grade sets the multiplier and a
    // small upkeep fee covers chalk, pads, and wear.
    if (!buildingId.empty()) {
        const auto ownedIt = state_.ownedProperties.find(buildingId);
        if (ownedIt != state_.ownedProperties.end()) {
            for (const auto& facility : ownedIt->second.facilities) {
                if (state_.world.day < facility.readyDay) continue;
                const auto* definition = data_.facility(facility.facilityId);
                if (definition == nullptr || definition->trainingBonusPerGrade <= 0.0)
                    continue;
                const auto* property = data_.property(buildingId);
                const int grade = std::max(1, facility.grade);
                info.facility = true;
                info.name = (property ? property->name : std::string{"Home"}) + " - " +
                    definition->name;
                info.costPerHour = definition->trainingCostPerHour;
                info.currency = definition->currency;
                info.xpMultiplier = 1.0 + definition->trainingBonusPerGrade * grade;
                return info;
            }
            info.costPerHour = 0;
            info.xpMultiplier = 1.0;
            return info;
        }
    }

    // Town training halls charge by the hour and improve with town tier.
    const auto* town = townEngine_.town(state_.currentTownId);
    if (town != nullptr && !buildingId.empty()) {
        const auto* building = townEngine_.townBuilding(*town, buildingId);
        if (building != nullptr) {
            const auto definition = std::find_if(data_.buildings().begin(),
                data_.buildings().end(), [&building](const auto& entry) {
                    return entry.id == building->buildingId;
                });
            const bool trainingBuilding = building->serviceType == "training_arena" ||
                (definition != data_.buildings().end() &&
                 definition->facilityType == "training");
            if (trainingBuilding) {
                int tierIndex = 0;
                const auto tierIt = std::find_if(data_.townTiers().begin(),
                    data_.townTiers().end(), [town](const auto& entry) {
                        return entry.id == town->tierId;
                    });
                if (tierIt != data_.townTiers().end())
                    tierIndex = static_cast<int>(std::distance(
                        data_.townTiers().begin(), tierIt));
                info.facility = true;
                info.name = building->name;
                info.costPerHour = 2 + tierIndex;
                info.xpMultiplier = 1.10 + 0.05 * tierIndex;
                return info;
            }
        }
    }

    // Wilderness and other open ground: free practice at normal rates.
    info.name = locationId.empty() ? "Open ground" : "Wilderness";
    info.xpMultiplier = 1.0;
    return info;
}

int GameSession::penUsedUnits(const core::OwnedPropertyState& owned) const {
    int used = 0;
    for (const auto& animal : owned.animals) {
        const auto* def = data_.animal(animal.speciesId);
        used += def != nullptr ? def->capacityCost : 1;
    }
    return used;
}

bool GameSession::banditSuppressed(const std::string& townId) const {
    const auto it = state_.townPulse.find(townId);
    return it != state_.townPulse.end() && it->second.banditSuppressedUntilDay > 0 &&
        state_.world.day <= it->second.banditSuppressedUntilDay;
}

void GameSession::applyBanditSuppression(const std::string& townId) {
    auto& pulse = state_.townPulse[townId];
    pulse.pendingBanditBounties += 1;
    const long long until = state_.world.day +
        std::max(1, balance_.town.banditSuppressionDays);
    if (until > pulse.banditSuppressedUntilDay) {
        pulse.banditSuppressedUntilDay = until;
        recordEvent(core::DomainEventType::World,
            "Word spreads that the roads are cleared of bandits for a while.");
    }
}

int GameSession::bountyAmount(const std::string& townId, const std::string& kind) const {
    const auto it = state_.townPulse.find(townId);
    const bool found = it != state_.townPulse.end();
    if (kind == "bandit") {
        if (found && it->second.banditSuppressedUntilDay > 0 &&
            state_.world.day <= it->second.banditSuppressedUntilDay) return 0;
        return found && it->second.activeEventKind == "bandits"
            ? 100 * std::max(1, it->second.eventSeverity) : 40;
    }
    if (kind == "beast")
        return found && it->second.activeEventKind == "beast"
            ? 80 * std::max(1, it->second.eventSeverity) : 30;
    return 0;
}

double GameSession::mountTravelFactor() const {
    if (!hasCharacter()) return 1.0;
    double factor = 1.0;
    if (hasMount()) {
        factor = 0.6;
        for (const auto& buff : character().activeBuffs)
            if (buff.id == "horse_fed") factor *= 0.85;
        if (character().inventory.stackFor("saddle") != nullptr) factor *= 0.92;
        if (character().inventory.stackFor("horseshoe_set") != nullptr) factor *= 0.92;
        factor = std::max(0.4, factor);
    }
    // Hidden body-speed attribute: stronger, faster characters travel faster.
    // Realm speed divides the travel time along the game's core-attribute
    // power curve, so high realms cross cities in minutes while long
    // interplanetary roads still take real time.
    factor *= systems::bodySpeedFactor(character(), balance_);
    const double realmSpeed = systems::realmSpeedMultiplier(character(), data_);
    return realmSpeed > 0.0 ? factor / realmSpeed : factor;
}

double GameSession::physicalLaborSpeed() const {
    if (!hasCharacter()) return 1.0;
    return systems::physicalLaborSpeed(character(), balance_, data_);
}

double GameSession::townWalkSpeedMultiplier() const {
    return std::clamp(physicalLaborSpeed(), 1.0,
        std::max(1.0, balance_.townSpace.maxWalkSpeedMultiplier));
}

double GameSession::movementTravelFactor() const {
    if (!hasCharacter()) return 1.0;
    // Mounts override on-foot travel skills entirely (no leg-damage bypass
    // stacking): callers multiply by mountTravelFactor() separately.
    if (hasMount()) return 1.0;
    const auto effectiveFor = [this](const registry::TechniqueDefinition& tech) {
        const auto stateIt = character().techniqueMastery.find(tech.id);
        const int level = stateIt == character().techniqueMastery.end()
            ? 0 : stateIt->second.masteryLevel;
        const double masteryBoost = 1.0 + level * balance_.technique.masterySpeedPerLevel;
        return std::clamp(1.0 - (1.0 - tech.travelSpeedFactor) * masteryBoost, 0.25, 1.0);
    };
    const auto nodeCondition = [this](const char* nodeId) {
        const auto found = character().anatomy.nodes.find(nodeId);
        if (found == character().anatomy.nodes.end()) return 0.0;
        return std::clamp(found->second.integrity /
                              std::max(0.001, found->second.maximumIntegrity),
                          0.0, 1.0);
    };
    // Persisted selection wins when usable; legs/wings condition taxes it.
    const std::string& selected = character().selectedTravelSkillId;
    if (!selected.empty()) {
        if (const auto resolved =
                techniqueProgression_.resolveTechnique(character(), selected);
            resolved.has_value() && resolved->travelCapable &&
            techniqueProgression_.skillAvailability(character(), *resolved).usable) {
            double factor = effectiveFor(*resolved);
            if (selected == "flying") {
                const double wings = nodeCondition("wings");
                if (wings >= 0.35) {
                    factor *= 1.0 + (1.0 - wings) * 0.8;
                    return std::clamp(factor, 0.25, 1.0);
                }
            } else {
                double legs = 1.0;
                bool anyLeg = false;
                for (const char* legId : {"left_leg", "right_leg"}) {
                    if (character().anatomy.nodes.contains(legId)) {
                        legs = anyLeg ? std::min(legs, nodeCondition(legId))
                                      : nodeCondition(legId);
                        anyLeg = true;
                    }
                }
                if (anyLeg) factor *= 1.0 + (1.0 - legs) * 0.6;
                return std::clamp(factor, 0.25, 1.0);
            }
        }
    }
    double best = 1.0;
    for (const auto& skillId : character().learnedCombatSkills) {
        const auto resolved = techniqueProgression_.resolveTechnique(character(), skillId);
        if (!resolved || resolved->travelSpeedFactor >= 1.0) continue;
        if (!techniqueProgression_.skillAvailability(character(), *resolved).usable) continue;
        best = std::min(best, effectiveFor(*resolved));
    }
    return best;
}

double GameSession::movementTravelDivineSenseCost(double minutes) const {
    if (!hasCharacter() || minutes <= 0.0 || movementTravelFactor() >= 1.0) return 0.0;
    if (!character().selectedTravelSkillId.empty()) {
        if (const auto resolved = techniqueProgression_.resolveTechnique(
                character(), character().selectedTravelSkillId);
            resolved.has_value() && resolved->travelCapable &&
            techniqueProgression_.skillAvailability(character(), *resolved).usable)
            return resolved->divineSenseCost * (minutes / 60.0);
    }
    double bestCostPerHour = 0.0;
    bool any = false;
    for (const auto& skillId : character().learnedCombatSkills) {
        const auto resolved = techniqueProgression_.resolveTechnique(character(), skillId);
        if (!resolved || resolved->travelSpeedFactor >= 1.0) continue;
        if (!techniqueProgression_.skillAvailability(character(), *resolved).usable) continue;
        if (!any || resolved->divineSenseCost < bestCostPerHour) {
            bestCostPerHour = resolved->divineSenseCost;
            any = true;
        }
    }
    return any ? bestCostPerHour * (minutes / 60.0) : 0.0;
}

bool GameSession::hasLight() const {
    const auto slotIt = character().inventory.equipmentSlots.find("tool_light");
    if (slotIt == character().inventory.equipmentSlots.end()) return false;
    const auto* stack = character().inventory.stackFor(slotIt->second);
    return stack != nullptr && stack->durability > 0;
}

bool GameSession::hasCompass() const {
    return character().inventory.stackFor("spirit_compass") != nullptr;
}

bool GameSession::hasSpyglass() const {
    return character().inventory.stackFor("spyglass") != nullptr;
}

int GameSession::butcheryTier() const {
    const auto slotIt = character().inventory.equipmentSlots.find("tool_butchery");
    if (slotIt == character().inventory.equipmentSlots.end()) return -1;
    const auto* stack = character().inventory.stackFor(slotIt->second);
    if (stack == nullptr || stack->durability <= 0) return -1;
    const auto defIt = items_.items().find(stack->itemId);
    return defIt == items_.items().end() ? -1 : defIt->second.tier;
}

bool GameSession::hasMount() const {
    return character().inventory.stackFor("riding_horse") != nullptr ||
        character().inventory.stackFor("packhorse") != nullptr;
}

int GameSession::townTierIndex(const std::string& townId) const {
    const auto* town = townEngine_.town(townId);
    if (!town) return 0;
    const auto& tiers = data_.townTiers();
    for (std::size_t i = 0; i < tiers.size(); ++i)
        if (tiers[i].id == town->tierId) return static_cast<int>(i);
    return 0;
}

void GameSession::generateSiteRooms(core::DiscoveredSiteState& site,
                                    const registry::HiddenSiteTemplateDefinition& tmpl,
                                    unsigned seed) {
    std::mt19937_64 rng(systems::LootEngine::seedFor(site.instanceId, site.clearedDay + 1000, seed));
    site.rooms.clear();
    const int depth = std::uniform_int_distribution<int>(tmpl.depthMin, tmpl.depthMax)(rng);
    site.ancient = tmpl.kind != "camp" &&
        std::uniform_real_distribution<double>(0.0, 1.0)(rng) < tmpl.ancientChance;
    const char* inscriptions[] = {
        "\"We kept the stores sealed and the dead unquiet.\" The hand is centuries old.",
        "A pilgrim's tally: names, offerings, and one repeated warning about the deep rooms.",
        "\"What rested here was loved. What rests here now is only waiting.\"",
        "Survey marks map this place to a road that vanished long ago."};
    const std::string enemyProfile = tmpl.kind == "ruin" ? "rogue_cultivator" : "wild_beast";
    for (int i = 0; i < depth; ++i) {
        core::SiteRoomState room;
        const bool last = i == depth - 1;
        if (site.ancient) {
            if (i == 0) {
                room.kind = "lore";
                room.inscription = inscriptions[std::uniform_int_distribution<std::size_t>(
                    0, 3)(rng)];
            } else if (last || i % 2 == 1) {
                room.kind = "chest";
                room.lootTableId = tmpl.chestTableId;
                room.lockLevel = i >= 2 ? 2 : 1;
            } else {
                room.kind = "empty";
            }
        } else if (last) {
            room.kind = "guardian";
            room.enemyProfileId = tmpl.guardianProfileId;
            room.lootTableId = tmpl.lootTableId;
        } else {
            const double roll = std::uniform_real_distribution<double>(0.0, 1.0)(rng);
            if (roll < 0.35) {
                room.kind = "enemy";
                room.enemyProfileId = enemyProfile;
            } else if (roll < 0.60) {
                room.kind = "chest";
                room.lootTableId = tmpl.chestTableId;
                room.lockLevel = i >= 2 ? 2 : 1;
            } else if (roll < 0.70) {
                room.kind = "shrine";
            } else if (roll < 0.82) {
                room.kind = "trap";
            } else if (roll < 0.92) {
                room.kind = "puzzle";
                room.lootTableId = tmpl.chestTableId;
            } else {
                room.kind = "empty";
                room.cleared = true;
            }
        }
        site.rooms.push_back(std::move(room));
    }
    if (!site.rooms.empty() && site.rooms.front().kind == "empty")
        site.rooms.front().cleared = true;
}

const registry::HiddenSiteTemplateDefinition* GameSession::pickSiteTemplate(
    const std::string& parentKind, int tierIndex, bool ruinsOnly, unsigned seed) const {
    std::vector<const registry::HiddenSiteTemplateDefinition*> candidates;
    for (const auto& tmpl : data_.hiddenSites()) {
        if (tierIndex < tmpl.minTier || tierIndex > tmpl.maxTier) continue;
        if (ruinsOnly && tmpl.kind != "ruin") continue;
        if (!parentKind.empty() &&
            std::find(tmpl.parentKinds.begin(), tmpl.parentKinds.end(), parentKind) ==
                tmpl.parentKinds.end() &&
            parentKind != "town")
            continue;
        candidates.push_back(&tmpl);
    }
    if (candidates.empty()) return nullptr;
    std::sort(candidates.begin(), candidates.end(),
        [](const auto* a, const auto* b) { return a->id < b->id; });
    std::mt19937_64 rng(seed);
    return candidates[std::uniform_int_distribution<std::size_t>(
        0, candidates.size() - 1)(rng)];
}

bool GameSession::revealSite(const registry::HiddenSiteTemplateDefinition& tmpl,
                             const std::string& parentId, const std::string& townId,
                             std::string& message) {
    const long long window = tmpl.respawnDays > 0
        ? state_.world.day / tmpl.respawnDays : state_.world.day;
    const std::string instanceId = tmpl.id + "@" + parentId + "@" + std::to_string(window);
    for (const auto& site : state_.discoveredSites) {
        if (site.instanceId == instanceId) {
            message = "You already know this place.";
            return false;
        }
    }
    core::DiscoveredSiteState site;
    site.instanceId = instanceId;
    site.templateId = tmpl.id;
    site.parentId = parentId;
    site.townId = townId;
    site.clearedDay = -1;
    const unsigned seed = static_cast<unsigned>(
        systems::LootEngine::seedFor(instanceId, 0, 7) & 0xffffffffull);
    generateSiteRooms(site, tmpl, seed);
    state_.discoveredSites.push_back(site);
    message = "Discovered: " + tmpl.name + " near " + parentId +
        (site.ancient ? ". It feels long dead and undisturbed." : ".");
    recordEvent(core::DomainEventType::World, message);
    return true;
}

std::string GameSession::maybeRevealSiteByLuck(const std::string& locationId) {
    const auto* location = data_.location(locationId);
    if (!location) return {};
    const double divineSense = effectiveAttribute(character(), "divine_sense");
    std::mt19937_64 rng(systems::LootEngine::seedFor("luck|" + locationId,
        state_.world.day, 99));
    const double chance = std::clamp(
        0.04 + divineSense * 0.002 + (hasCompass() ? 0.02 : 0.0), 0.0, 0.25);
    if (std::uniform_real_distribution<double>(0.0, 1.0)(rng) >= chance) return {};
    const auto* tmpl = pickSiteTemplate(location->kind, townTierIndex(location->townId),
        false, static_cast<unsigned>(rng()));
    if (!tmpl) return {};
    std::string message;
    if (!revealSite(*tmpl, locationId, location->townId, message)) return {};
    return " You notice a hidden spot nearby: " + tmpl->name + " (see the Travel tab).";
}

void GameSession::startTransit(const std::string& fromId, const std::string& fromKind,
                               const std::string& toId, const std::string& toKind,
                               const std::string& townId, const std::string& finalTownId,
                               int totalMinutes) {
    auto& transit = state_.transit;
    transit = core::TransitState{};
    transit.active = true;
    transit.fromId = fromId;
    transit.toId = toId;
    transit.fromKind = fromKind;
    transit.toKind = toKind;
    transit.townId = townId;
    transit.finalTownId = finalTownId;
    transit.totalMinutes = std::max(1, totalMinutes);
    {
        const std::string& selected = character().selectedTravelSkillId;
        if (!selected.empty()) {
            if (const auto resolved =
                    techniqueProgression_.resolveTechnique(character(), selected);
                resolved.has_value() && resolved->travelCapable &&
                techniqueProgression_.skillAvailability(character(), *resolved).usable)
                transit.travelSkillId = selected;
        }
        if (transit.travelSkillId.empty() &&
            std::find(character().learnedCombatSkills.begin(),
                      character().learnedCombatSkills.end(), "running") !=
                character().learnedCombatSkills.end())
            transit.travelSkillId = "running";
    }
    // Route bookkeeping for stop interrupts on town journeys.
    const bool townJourney = !finalTownId.empty();
    transit.routeFromTownId = townJourney && !state_.roadSegmentFromTown.empty()
        ? state_.roadSegmentFromTown : townId;
    transit.routeStartMinutes = townJourney ? state_.roadSegmentTraveledMinutes : 0;
    if (const auto* destination = data_.location(toId)) {
        const int cumulative = destination->travelMinutes > 0
            ? destination->travelMinutes
            : std::max(0, destination->travelHours) * 60;
        transit.cumulativeMinutes =
            (destination->townId == transit.routeFromTownId)
                ? cumulative
                : std::max(0, transit.routeStartMinutes + totalMinutes);
    }
    discardLootOnTravel();
    std::string destinationName = toId;
    if (const auto* town = townEngine_.town(toId)) destinationName = town->name;
    else if (const auto* loc = data_.location(toId)) destinationName = loc->name;
    recordEvent(core::DomainEventType::World,
        "You set out for " + destinationName + " (" +
        formatDurationMinutes(totalMinutes) + " on foot).");
}

void GameSession::arriveFromTransit() {
    const core::TransitState transit = state_.transit;
    state_.transit.active = false;
    if (transit.toKind == "town") {
        const auto* town = townEngine_.town(transit.toId);
        state_.currentTownId = transit.toId;
        enterTownRegion(state_.currentTownId);
        state_.currentLocationId.clear();
        state_.roadSegmentFromTown.clear();
        state_.roadSegmentToTown.clear();
        state_.roadSegmentTraveledMinutes = 0;
        state_.checkpoint = {true, character(), state_.crafting};
        state_.transit.finalTownId.clear();
        questEngine_.recordTravel(state_, state_.currentTownId);
        recordEvent(core::DomainEventType::World,
            "Arrived in " + (town ? town->name : transit.toId) + ".");
        return;
    }
    const auto* location = data_.location(transit.toId);
    state_.currentLocationId = transit.toId;
    state_.worldRegionTownId = state_.currentTownId;
    state_.inLocalArea = false;
    state_.localAreaLayer = "surface";
    for (const auto& node : travelMapNodes()) {
        if (node.id != transit.toId) continue;
        state_.worldGridX = node.gridX;
        state_.worldGridY = node.gridY;
        break;
    }
    if (location != nullptr &&
        std::find(state_.visitedLocationIds.begin(), state_.visitedLocationIds.end(),
            location->id) == state_.visitedLocationIds.end())
        state_.visitedLocationIds.push_back(location->id);
    if (location != nullptr && location->kind == "waystation" &&
        !location->routeToTownId.empty()) {
        state_.roadSegmentFromTown = location->townId;
        state_.roadSegmentToTown = location->routeToTownId;
        state_.roadSegmentTraveledMinutes = transit.cumulativeMinutes;
    } else {
        state_.roadSegmentFromTown.clear();
        state_.roadSegmentToTown.clear();
        state_.roadSegmentTraveledMinutes = 0;
        state_.transit.finalTownId.clear();
    }
    // Movement training from the journey itself.
    {
        std::string bestArt;
        double bestFactor = 1.0;
        for (const auto& skillId : character().learnedCombatSkills) {
            const auto resolved =
                techniqueProgression_.resolveTechnique(character(), skillId);
            if (!resolved || resolved->travelSpeedFactor >= 1.0) continue;
            if (!techniqueProgression_.skillAvailability(character(), *resolved).usable)
                continue;
            if (resolved->travelSpeedFactor < bestFactor) {
                bestFactor = resolved->travelSpeedFactor;
                bestArt = resolved->id;
            }
        }
        if (!bestArt.empty()) techniqueProgression_.awardUse(character(), bestArt);
    }
    recordEvent(core::DomainEventType::World,
        "Arrived at " + (location ? location->name : transit.toId) + ".");
    if (location != nullptr) {
        if (const std::string reveal = maybeRevealSiteByLuck(location->id);
            !reveal.empty())
            recordEvent(core::DomainEventType::World, reveal);
    }
}

double GameSession::transitRealSecondsPerGameMinute() const {
    if (!state_.transit.active || state_.transit.totalMinutes <= 0) return 0.0;
    const double legSeconds = std::clamp(
        state_.transit.totalMinutes * balance_.world.travelRealSecondsPerGameMinute,
        balance_.world.travelLegRealSecondsMin, balance_.world.travelLegRealSecondsMax);
    return legSeconds / static_cast<double>(state_.transit.totalMinutes);
}

std::string GameSession::resolveTravelEncounter(const std::string& townId, double chanceScale) {
    const auto pulseIt = state_.townPulse.find(townId);
    const bool pulseApplicable = pulseIt != state_.townPulse.end() &&
        (pulseIt->second.activeEventKind == "bandits" ||
         pulseIt->second.activeEventKind == "beast") &&
        state_.world.day <= pulseIt->second.eventExpiresDay;
    if (pulseApplicable) {
    const auto& pulse = pulseIt->second;
    const double weatherScale = pulse.weatherKind == "snow" ? 1.5 : 1.0;
    const double suppressionScale =
        pulse.activeEventKind == "bandits" && pulse.banditSuppressedUntilDay > 0 &&
                state_.world.day <= pulse.banditSuppressedUntilDay
            ? 0.25 : 1.0;
    const double guardScale =
        pulse.activeEventKind == "bandits" ? guardStaffingFactor(townId) : 1.0;
    const double compassScale = hasCompass() ? 0.9 : 1.0;
    const double chance = std::clamp(
        pulse.eventSeverity * 0.15 * chanceScale * weatherScale * suppressionScale *
            guardScale * compassScale,
        0.0, 1.0);
    if (std::bernoulli_distribution(chance)(rng_)) {
    const bool beast = pulse.activeEventKind == "beast";
    const auto* profile = data_.enemy(beast ? "wild_beast" : "road_bandit");
    // Dangerous roads field small warbands/packs through the real encounter
    // engine; the lead still anchors manual play and the pending summary.
    const int groupSize = std::clamp(1 + std::max(1, pulse.eventSeverity),
        2, beast ? 3 : 4);
    std::vector<systems::EncounterUnitInput> units;
    for (int index = 0; index < groupSize; ++index) {
        core::Character opponent;
        if (profile) {
            opponent = makeProfileEnemy(*profile, pulse.eventSeverity,
                static_cast<unsigned>(state_.world.day * 31 +
                    pulse.eventSeverity * 7 + townId.size() + index * 17));
        } else {
            opponent = generator().generate("human", "common_human",
                data_.backgrounds().front().id,
                static_cast<unsigned>(state_.world.day * 31 +
                    pulse.eventSeverity * 7 + townId.size() + index * 17));
        }
        opponent.name = (beast ? "Wild Beast " : "Road Bandit ") +
            std::string(1, static_cast<char>('A' + index));
        systems::EncounterUnitInput unit;
        unit.character = std::move(opponent);
        unit.archetype = beast ? "beast" : "bandit";
        units.push_back(std::move(unit));
    }
    core::Character opponent = units.front().character;
    if (units.size() <= 1) {
        // Fallback if a profile ever requests a single foe: keep the old 1v1.
        if (!state_.autoResolveFights) {
            queuePendingBattle(opponent, beast ? "beast" : "bandit",
                profile ? profile->lootTableId : std::string{});
            return "A fight begins with " + opponent.name +
                ". Choose to fight yourself or auto-resolve.";
        }
    } else if (!state_.autoResolveFights) {
        queuePendingBattle(opponent, beast ? "beast" : "bandit",
            profile ? profile->lootTableId : std::string{});
        configurePendingGroup(units, beast ? "skirmish" : "wedge",
            beast ? "beast" : "bandit", "wilds", pulse.weatherKind);
        return "A " + std::string(beast ? "beast pack" : "bandit warband") +
            " of " + std::to_string(units.size()) + " closes in. Choose to fight yourself or auto-resolve.";
    }
    systems::EncounterOutcome outcome;
    outcome.rounds = 0;
    bool won = false;
    if (units.size() > 1) {
        systems::EncounterSetup setup;
        setup.archetype = beast ? "beast" : "bandit";
        setup.terrain = "wilds";
        setup.weather = pulse.weatherKind;
        setup.terrainModifier = systems::EncounterEngine::defaultTerrainModifier(
            setup.terrain, setup.weather);
        setup.playerFormation = "wedge";
        setup.enemyFormation = beast ? "skirmish" : "wedge";
        setup.enemies = units;
        setup.seed = systems::LootEngine::seedFor(
            "travel|group|" + townId + "|" + std::to_string(state_.world.day),
            state_.world.day, static_cast<unsigned>(state_.hoursIntoDay * 100.0));
        outcome = resolveGroupEncounter(setup);
        won = outcome.playerWon || (outcome.nonLethalYield && !outcome.playerDied);
        for (const auto& drop : outcome.signatureDrops)
            if (items_.items().contains(drop))
                addGatheredLoot(drop, 1, "Encounter spoils");
    } else {
        int rounds = 0;
        won = runAutoBout(opponent, rounds);
        outcome.rounds = rounds + 1;
    }
    if (won) {
        std::string message = beast ? "Beast pack driven off" : "Bandit warband broken";
        message += " in " + std::to_string(std::max(1, outcome.rounds)) + " rounds.";
        if (!beast) {
            character().fame += 2;
            applyBanditSuppression(townId);
        } else {
            state_.townPulse[townId].pendingBeastBounties += 1;
        }
        if (profile) {
            for (int i = 0; i < std::max(1, outcome.enemiesDefeated); ++i)
                awardLootPile(profile->lootTableId, opponent.name, profile->kind);
            if (state_.pendingLoot.active)
                message += " Its loot awaits â€” examine it before moving on.";
        }
        recordEvent(core::DomainEventType::World, message);
        return message;
    }
    const int loss = std::max(0, character().goldCoins / 10);
    if (loss > 0) core::pay(character(), {loss, core::Currency::Gold});
    if (!beast) character().notoriety += 1;
    core::Injury injury;
    injury.id = "ambush_injury";
    injury.type = "ambush_injury";
    injury.anatomyNode = "torso";
    injury.severity = core::InjurySeverity::Minor;
    injury.healingHoursRemaining = balance_.injury.minorHealingHours;
    injury.totalHealingHours = balance_.injury.minorHealingHours;
    injury.description = beast ? "Mauled by a beast pack." : "Beaten by road bandits.";
    character().injuries.push_back(std::move(injury));
    const std::string message = std::string(beast ? "The beast pack mauls you" : "Bandits ambush you") +
        " and you barely escape after " + std::to_string(std::max(1, outcome.rounds)) +
        " rounds" + (loss > 0 ? "; " + std::to_string(loss) + " gold is gone." : ".");
    recordEvent(core::DomainEventType::World, message);
    return message;
    }
    }
    // Ambient travel events (Phase O): the road itself answers with forage,
    // weather, shrines, travelers, and the occasional wrong turn. Chance
    // grows with remoteness (town tier distance from the heartland).
    const double ambientChance = std::clamp(
        0.04 * chanceScale * (1.0 + std::max(0, townTierIndex(townId)) * 0.5), 0.0, 0.5);
    if (!rng_.chance(ambientChance)) return {};
    const int pick = rng_.rangeInt(0, 4);
    std::string message;
    if (pick == 0) {
        const auto rationIt = items_.items().find("travel_ration");
        if (rationIt != items_.items().end() &&
            character().inventory.add(rationIt->second, 1))
            message = "You forage a travel ration from the roadside.";
        else
            message = "You find windfall along the road, but nothing edible.";
    } else if (pick == 1) {
        needsEngine_.refreshDivineSense(character());
        character().divineSense.current = std::min(character().divineSense.maximum,
            character().divineSense.current + 5.0);
        character().needs.physicalFatigue =
            std::min(100.0, character().needs.physicalFatigue + 15.0);
        message = "A quiet roadside shrine lends you a moment of rest.";
    } else if (pick == 2) {
        if (rng_.chance(0.5)) {
            character().fame += 1;
            message = "You share food with a stranded traveler, who blesses your road (+fame).";
        } else {
            core::credit(character(), {25, core::Currency::Gold});
            character().notoriety += 2;
            message = "A lone traveler is far too trusting; their purse is lighter now (+notoriety).";
        }
    } else if (pick == 3) {
        advanceHours(2.0);
        message = "Weather turns foul and slows the road.";
    } else {
        if (hasCompass()) {
            const auto rationIt = items_.items().find("travel_ration");
            if (rationIt != items_.items().end() &&
                character().inventory.add(rationIt->second, 1))
                message = "Your compass holds the line, and the detour turns up a forageable cache.";
            else
                message = "Your compass holds the line through the confusion.";
        } else {
            advanceHours(2.0);
            message = "The trail forks treacherously; you lose hours finding the way again.";
        }
    }
    recordEvent(core::DomainEventType::World, message);
    return message;
}

bool GameSession::save(std::string& message) {
    if (state_.hardcoreMode) {
        message = "Hardcore mode: manual saves are disabled.";
        return false;
    }
    if (pendingBattle_.active) {
        message = "Finish the fight first: choose to fight or auto-resolve.";
        return false;
    }
    state_.rngState = rng_.state;
    std::string error;
    if (!systems::SaveManager::save(state_, savePath_, error)) {
        message = "Save failed: " + error;
        return false;
    }
    message = "Game saved to " + savePath_ + ".";
    recordEvent(core::DomainEventType::Save, message);
    return true;
}

void GameSession::ensureInventoryInstances() {
    auto& inventory = state_.character.inventory;
    std::vector<core::InventoryStack> normalized;
    normalized.reserve(inventory.stacks.size());
    for (auto stack : inventory.stacks) {
        const auto item = items_.items().find(stack.itemId);
        if (item == items_.items().end()) {
            normalized.push_back(std::move(stack));
            continue;
        }
        const bool requiresInstance = item->second.category == "weapon" ||
            item->second.category == "armor" || item->second.stackLimit <= 1;
        if (!requiresInstance) {
            normalized.push_back(std::move(stack));
            continue;
        }
        // Split legacy non-stackable stacks so each physical object can be
        // equipped, repaired, socketed, sold, or dropped independently.
        while (stack.quantity > 0) {
            core::InventoryStack single = stack;
            single.quantity = 1;
            if (single.instanceId.empty()) single.instanceId = inventory.newInstanceId(single.itemId);
            normalized.push_back(std::move(single));
            --stack.quantity;
        }
    }
    inventory.stacks = std::move(normalized);

    // Convert legacy slot -> itemId references to slot -> instanceId. When
    // duplicates exist, the first matching stack is chosen deterministically.
    for (auto& [slot, identifier] : inventory.equipmentSlots) {
        (void)slot;
        if (inventory.stackFor(identifier) &&
            inventory.stackFor(identifier)->instanceId == identifier)
            continue;
        for (const auto& stack : inventory.stacks) {
            if (stack.itemId == identifier && !stack.instanceId.empty()) {
                identifier = stack.instanceId;
                break;
            }
        }
    }
}

bool GameSession::load(std::string& message) {
    std::string error;
    if (!systems::SaveManager::load(state_, savePath_, error)) {
        message = "Load failed: " + error;
        return false;
    }
    resetTransientRunState();
    ensureInventoryInstances();
    if (!state_.character.anatomy.nodes.contains("torso")) {
        if (const auto* torso = data_.anatomyNode("torso")) {
            core::AnatomyNodeState node;
            node.id = torso->id;
            node.name = torso->name;
            node.category = torso->category;
            node.weight = torso->weight;
            node.soulNode = torso->soulNode;
            node.secondary = torso->secondary;
            node.protectedBy = torso->protectedBy;
            node.defenseAllocation = torso->defenseAllocation >= 0.0
                ? torso->defenseAllocation : core::defaultAnatomyDefenseAllocation(torso->id);
            node.healthPool = torso->healthPool;
            node.targetable = torso->targetable;
            node.meridianChannel = torso->meridianChannel;
            node.integrity = 100.0;
            node.maximumIntegrity = 100.0;
            node.efficiency = 1.0;
            node.effects = torso->effects;
            state_.character.anatomy.nodes.emplace(node.id, std::move(node));
        }
    }
    progression_.beginCombatEncounter();
    for (auto& method : state_.character.cultivation.methods) {
        if (method.talentMultiplier <= 0.0) {
            const auto* definition = data_.method(method.id);
            method.talentMultiplier = systems::methodTalentFallback(
                balance_, definition ? definition->grade : "C");
        }
    }
    if (state_.character.cultivation.lastBreakthroughQiCost <= 0.0)
        state_.character.cultivation.lastBreakthroughQiCost = balance_.cultivation.startingBreakthroughQiCost;
    systems::refreshEffectiveMaximumQi(state_.character);
    state_.character.cultivation.qiRecoveryPerDay =
        cultivation_.calculateQiRecoveryPerDay(state_.character);
    // Recompute cached realm ranks and refresh recovery pools (older saves
    // may carry stale/zero ranks).
    const auto refreshPools = [this](core::Character& subject) {
        for (std::size_t i = 0; i < data_.realms().size(); ++i)
            if (data_.realms()[i].id == subject.cultivation.realmId)
                subject.cultivation.realmRank = static_cast<int>(i);
        needsEngine_.refreshDivineSense(subject);
    };
    refreshPools(state_.character);
    for (auto& npc : state_.world.npcs) refreshPools(npc.character);
    ensureTownContent();
    for (const auto& town : data_.towns()) {
        if (!state_.townSpace.contains(town.id)) continue;
        clampTownPlayerPosition(town);
    }
    clearWildernessReveal();
    defeatedWildernessActors_.clear();
    clampWildernessPlayerPosition();
    ensureTravelSkills();
    updateNpcLocations();
    townWalk_.cancel();
    townWalkNotice_.clear();
    needsEngine_.refreshCondition(state_.character);
    for (auto& npc : state_.world.npcs) needsEngine_.refreshCondition(npc.character);
    refreshCarryCapacity();
    recordEncounteredMaterials();
    advanceFires();
    events_.clear();
    message = "Game loaded from " + savePath_ + ".";
    recordEvent(core::DomainEventType::Load, message);
    if (state_.activity.active) {
        const std::string resume = "Resumed " + std::string(core::activityKindId(state_.activity.kind)) +
            " at " + std::to_string(state_.activity.completedHours) + "/" +
            std::to_string(state_.activity.totalHours) + " hours.";
        message += " " + resume;
        recordEvent(core::DomainEventType::World, resume);
    }
    return true;
}

bool GameSession::saveExists() const {
    return systems::SaveManager::exists(savePath_);
}

} // namespace terra::app
