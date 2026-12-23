#include "app/GameSession.h"
#include "app/GameSessionInternal.h"

#include "systems/BodySpeed.h"
#include "systems/InformationEngine.h"
#include "systems/LootEngine.h"
#include "systems/MarketEngine.h"
#include "systems/GatheringResolver.h"
#include "systems/NpcSimulationEngine.h"
#include "systems/NpcSocialEngine.h"
#include "systems/OrganizationSystem.h"
#include "systems/PlaceLayout.h"
#include "systems/SocietyEngine.h"
#include "systems/SaveManager.h"

#include <algorithm>
#include <cctype>
#include <cstdint>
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

void GameSession::updateNpcLocations() {
    const int hour = static_cast<int>(std::floor(std::fmod(state_.hoursIntoDay, 24.0)));
    if (hour == lastNpcLocationHour_) return; // locations only change by the hour
    lastNpcLocationHour_ = hour;
    for (auto& npc : state_.world.npcs) {
        if (!npc.alive) continue;
        const bool working = npc.workStartHour <= npc.workEndHour
            ? hour >= npc.workStartHour && hour < npc.workEndHour
            : hour >= npc.workStartHour || hour < npc.workEndHour;
        if (working) {
            npc.currentLocationId = npc.workplaceId;
            continue;
        }
        const registry::TownDefinition* town = townEngine_.town(npc.settlementId);
        if (town != nullptr) {
            npc.currentLocationId = systems::NpcSocialEngine::leisureVenue(
                npc, *town, hour, state_.world.day);
            // Some townsfolk wander into the local wilds instead of a venue.
            // Their location is real simulated state: the same marker drives
            // the visitor markers drawn on local maps.
            const std::size_t roll = static_cast<std::size_t>(
                systems::stableSeed(npc.persistentId + ":wander:" +
                                     std::to_string(state_.world.day) + ":" +
                                     std::to_string(hour)));
            if (roll % 100u < 18u) {
                const auto& region = worldRegion();
                const int span = 3;
                for (int attempt = 0; attempt < 6; ++attempt) {
                    const std::size_t mixed = roll / 100u +
                        static_cast<std::size_t>(attempt) * 2654435761u;
                    const int x = region.townX + static_cast<int>(mixed % (2u * span + 1u)) -
                        span;
                    const int y = region.townY + static_cast<int>((mixed / 7u) %
                        (2u * span + 1u)) - span;
                    const auto* cell = region.cell(x, y);
                    if (cell == nullptr || !cell->inRegion || !cell->walkable ||
                        cell->hasTown)
                        continue;
                    npc.currentLocationId = cell->locationId.empty()
                        ? systems::WorldRegionEngine::localAreaId(
                            npc.settlementId, x, y)
                        : cell->locationId;
                    break;
                }
            }
        } else {
            npc.currentLocationId = npc.homeId;
        }
    }
}


void GameSession::advanceNpcEmployment() {
    const long long day = state_.world.day;
    for (const auto& town : data_.towns()) {
        // Deterministic turnover: a small fraction of hired NPCs quit each day.
        for (auto& npc : state_.world.npcs) {
            if (!npc.alive || npc.settlementId != town.id || npc.jobId.empty()) continue;
            const auto* activity = activityDefinition(npc.jobId);
            if (activity == nullptr || activity->jobType != "contract") continue;
            const std::uint64_t hash = systems::LootEngine::seedFor(
                "npcquit|" + npc.persistentId + "|" + npc.jobId, day, 91);
            if ((hash % 1000) >= 25) continue;
            npc.jobId.clear();
            npc.jobType.clear();
            npc.workplaceId.clear();
            npc.dailyWage = 0;
            npc.jobSeeking = true;
            npc.occupation = "Resident";
            recordEvent(core::DomainEventType::World,
                npc.character.name + " leaves their post, looking for other work.");
        }
        // Hire jobless adults into free contract slots.
        for (const auto& building : town.buildings) {
            for (const auto& jobId : townEngine_.activityIdsForBuilding(town, building.id)) {
                const auto* activity = activityDefinition(jobId);
                if (activity == nullptr || activity->jobType != "contract" ||
                    activity->jobSlots <= 0) continue;
                int staff = 0;
                for (const auto& npc : state_.world.npcs)
                    if (npc.alive && npc.settlementId == town.id &&
                        npc.jobId == jobId && npc.workplaceId == building.id)
                        ++staff;
                int free = activity->jobSlots - staff;
                if (free <= 0) continue;
                struct Candidate {
                    core::Npc* npc{nullptr};
                    double score{0.0};
                };
                std::vector<Candidate> candidates;
                std::string governing = activity->governingAttribute;
                if (governing.empty() && !activity->attributeIds.empty())
                    governing = activity->attributeIds.front();
                for (auto& npc : state_.world.npcs) {
                    if (!npc.alive || npc.settlementId != town.id) continue;
                    if (!npc.jobId.empty() || !npc.workplaceId.empty()) continue;
                    if (npc.character.age < 16 || npc.lifeStage == "child") continue;
                    const double attribute = governing.empty() ? 5.0
                        : core::effectiveAttributeValue(npc.character, governing);
                    const double jitter = static_cast<double>(
                        systems::LootEngine::seedFor(
                            "npchire|" + npc.persistentId + "|" + jobId + "|" +
                                building.id, day, 37) % 1000) / 1000.0;
                    candidates.push_back({&npc, attribute + jitter * 2.0});
                }
                std::sort(candidates.begin(), candidates.end(),
                    [](const Candidate& a, const Candidate& b) {
                        return a.score > b.score;
                    });
                for (const auto& candidate : candidates) {
                    if (free-- <= 0) break;
                    auto& npc = *candidate.npc;
                    npc.jobId = jobId;
                    npc.jobType = "contract";
                    npc.workplaceId = building.id;
                    npc.workStartHour = activity->shiftStartHour;
                    npc.workEndHour = activity->shiftEndHour;
                    npc.dailyWage = contractSalaryFor(*activity);
                    npc.occupation = activity->name;
                    npc.jobHiredDay = day;
                    npc.jobStanding = 50;
                    npc.jobSeeking = false;
                    recordEvent(core::DomainEventType::World,
                        npc.character.name + " is hired as " + activity->name + " at " +
                            building.name + ".");
                }
            }
        }
    }
    updateNpcLocations();
}

systems::FarmActionPreview GameSession::previewFarmAction(
    const core::Command& command) const {
    systems::FarmActionPreview preview;
    if (!hasCharacter()) {
        preview.error = "No character is active.";
        return preview;
    }
    const std::string targetId = !command.buildingId.empty()
        ? command.buildingId : command.actorId;
    if (!canWorkFarm(targetId, &preview.error)) return preview;
    const core::FarmState* farmState = farm(targetId);
    if (farmState == nullptr) {
        preview.error = "Open the farm first.";
        return preview;
    }
    const auto* town = farmTargetTown(targetId);
    return farmSystem_.preview(*farmState, targetId, character(),
        command.farmAction, command.farmCellIndices, command.targetId,
        state_.world.day, town != nullptr ? town->ambientQi : 0.0,
        physicalLaborSpeed());
}

double GameSession::projectedFarmYield(const core::FarmCellState& cell,
                                       const registry::FarmCropDefinition& crop) const {
    return farmSystem_.projectedYield(cell, crop);
}

void GameSession::advanceDay() {
    systems::NpcSimulationEngine::advanceDay(state_.world);
    refreshNpcProgression();
    advanceNpcEmployment();
    if (state_.playerJob.active) {
        if (state_.world.day > state_.playerJob.hiredDay + 1 &&
            state_.playerJob.lastShiftDay < state_.world.day - 1) {
            ++state_.playerJob.missedShifts;
            state_.playerJob.standing = std::clamp(
                state_.playerJob.standing - 8, 0, 100);
            recordEvent(core::DomainEventType::World,
                "Missed shift as " + state_.playerJob.jobId + " (" +
                std::to_string(state_.playerJob.missedShifts) + "/3).");
            if (state_.playerJob.missedShifts >= 3 ||
                state_.playerJob.standing <= 10) {
                recordEvent(core::DomainEventType::World,
                    "You are dismissed from " + state_.playerJob.jobId + ".");
                state_.playerJob = {};
            }
        }
    }
    summarizeDistantNpcs();
    if (state_.pendingLoot.active && state_.world.day > state_.pendingLoot.expiresDay) {
        if (!state_.pendingLoot.entries.empty())
            recordEvent(core::DomainEventType::World,
                "The " + state_.pendingLoot.sourceName + " loot is gone, scattered or taken.");
        state_.pendingLoot = {};
    }
    for (const auto& message : townPulseEngine_.advanceDay(state_))
        recordEvent(core::DomainEventType::World, message);
    // Relationship-driven family pulse (weekly): warmth brings the household
    // together; estrangement weighs on both partners.
    if (state_.world.day > 0 && state_.world.day % 7 == 0 &&
        !state_.character.spouseId.empty()) {
        auto spouseIt = std::find_if(state_.world.npcs.begin(), state_.world.npcs.end(),
            [this](const core::Npc& entry) {
                return entry.persistentId == state_.character.spouseId;
            });
        if (spouseIt != state_.world.npcs.end() && spouseIt->alive) {
            const int favor = state_.npcFavor.contains(spouseIt->persistentId)
                ? state_.npcFavor[spouseIt->persistentId] : 0;
            double affinity = 0.0;
            for (const auto& relationship : spouseIt->character.society.relationships)
                if (relationship.otherCharacterId == "player")
                    affinity = std::max(affinity, relationship.affinity);
            const bool warm = favor >= 20 || affinity >= 20.0;
            const bool cold = favor <= -10 || affinity <= -10.0;
            if (warm) {
                state_.character.needs.mentalFatigue =
                    std::min(100.0, state_.character.needs.mentalFatigue + 10.0);
                spouseIt->character.needs.mentalFatigue =
                    std::min(100.0, spouseIt->character.needs.mentalFatigue + 10.0);
                state_.npcFavor[spouseIt->persistentId] = favor + 1;
                recordChronicle("family",
                    "A warm family meal at the " + state_.character.familyId +
                        " household lifts everyone's spirits.", 1, state_.currentTownId);
            } else if (cold) {
                state_.character.needs.mentalFatigue =
                    std::max(0.0, state_.character.needs.mentalFatigue - 5.0);
                spouseIt->character.needs.mentalFatigue =
                    std::max(0.0, spouseIt->character.needs.mentalFatigue - 5.0);
                recordChronicle("family",
                    "Estrangement settles over the " + state_.character.familyId +
                        " household.", 1, state_.currentTownId);
            }
            // A child's small milestone raises (or tests) family bonds.
            for (const auto& childId : state_.character.childIds) {
                auto childIt = std::find_if(state_.world.npcs.begin(), state_.world.npcs.end(),
                    [&childId](const core::Npc& entry) {
                        return entry.persistentId == childId;
                    });
                if (childIt == state_.world.npcs.end() || !childIt->alive) continue;
                if (warm) state_.npcFavor[childId] += 2;
                else if (cold) state_.npcFavor[childId] -= 2;
            }
            if (warm || cold)
                recordEvent(core::DomainEventType::World,
                    warm ? "Your household shares a warm family meal."
                         : "A cold silence hangs over your household.");
        }
    }
    for (auto it = state_.farms.begin(); it != state_.farms.end();) {
        const std::string& targetId = it->first;
        if (farmBuilding(targetId) == nullptr) {
            const auto ownedIt = state_.ownedProperties.find(targetId);
            if (ownedIt == state_.ownedProperties.end() ||
                !ownedIt->second.hasReadyFacility("farm_plot", state_.world.day)) {
                it = state_.farms.erase(it);
                continue;
            }
        }
        ensureExistingFarmShape(targetId, it->second);
        // Pond irrigation (v4): a ready pond on the same owned parcel waters
        // every bed before growth is resolved for the day.
        const auto ownedPondIt = state_.ownedProperties.find(targetId);
        if (ownedPondIt != state_.ownedProperties.end() &&
            ownedPondIt->second.hasReadyFacility("pond", state_.world.day)) {
            for (auto& cell : it->second.cells) {
                cell.moisture = std::clamp(cell.moisture + 15.0, 0.0, 100.0);
                if (cell.moisture > 50.0) cell.moisture = std::min(cell.moisture, 100.0);
            }
        }
        farmSystem_.advanceDay(it->second, targetId, state_.world.day,
            weatherKindFor(it->second.townId));
        ++it;
    }
    for (auto& [townId, pulse] : state_.townPulse) {
        (void)townId;
        if (pulse.playerBounty > 0 && state_.world.day > pulse.bountyUntilDay) {
            pulse.playerBounty = 0;
            pulse.bountyUntilDay = 0;
        }
    }
    rollNpcRequests();
    deliverLetters();
    // Invitation-only organizations send a standing written invitation once
    // their contact trusts the player enough.
    for (const auto& organization : data_.organizations()) {
        if (!organization.invitationOnly || organization.inviteNpcId.empty())
            continue;
        if (systems::OrganizationSystem::isMember(character(), organization.id))
            continue;
        const auto favorIt = state_.npcFavor.find(organization.inviteNpcId);
        const int favor = favorIt == state_.npcFavor.end() ? 0 : favorIt->second;
        if (favor < static_cast<int>(std::ceil(organization.minimumInviteFavor)))
            continue;
        const bool alreadyInvited = std::any_of(state_.letters.begin(),
            state_.letters.end(), [&organization](const core::LetterState& letter) {
                return letter.topic == "invitation" &&
                    letter.reply.find(organization.name) != std::string::npos;
            });
        if (alreadyInvited) continue;
        const auto* contact = findNpc(organization.inviteNpcId);
        core::LetterState letter;
        letter.id = "invite_" + organization.id;
        letter.npcId = organization.inviteNpcId;
        letter.npcName = contact ? contact->character.name : organization.inviteNpcId;
        letter.topic = "invitation";
        letter.reply = organization.name + " invites you to apply. " +
            (contact ? contact->character.name : "Its contact") +
            " will speak for you at the headquarters.";
        letter.sentDay = state_.world.day;
        letter.deliverDay = state_.world.day;
        letter.delivered = true;
        letter.read = false;
        state_.letters.push_back(std::move(letter));
        recordEvent(core::DomainEventType::World,
            "An invitation arrives from " + organization.name + ".");
    }
    spreadInformation();
    {
        std::string stipendMessage;
        if (systems::OrganizationSystem::payDailyStipends(state_, data_, character(),
                state_.world.day, stipendMessage) > 0) {
            recordEvent(core::DomainEventType::Item, stipendMessage);
            recordChronicle("society", stipendMessage, 0, state_.currentTownId);
        }
        std::vector<std::pair<std::string, std::string>> ranksBefore;
        for (const auto& membership : character().society.memberships)
            ranksBefore.emplace_back(membership.organizationId, membership.rankId);
        systems::OrganizationSystem::refreshRanks(data_, character(), state_.world.day);
        for (const auto& membership : character().society.memberships)
            for (const auto& [organizationId, previousRank] : ranksBefore)
                if (organizationId == membership.organizationId)
                    grantPromotionKits(organizationId, previousRank, membership.rankId);
    }
    decayStolenGoods();
    {
        const auto economy = systems::SocietyEngine::advanceEconomy(state_, balance_, data_);
        if (economy.wages > 0 || economy.produced > 0)
            recordChronicle("economy",
                std::to_string(economy.wages) + " gold in wages circulate; " +
                    std::to_string(economy.produced) + " goods reach the shelves.", 0);
        if (state_.world.day % 7 == 0) {
            std::unordered_map<std::string, std::string> npcRanksBefore;
            for (const auto& npc : state_.world.npcs)
                if (!npc.character.society.memberships.empty())
                    npcRanksBefore[npc.persistentId] =
                        npc.character.society.memberships.front().rankId;
            const int organizationEvents = systems::SocietyEngine::advanceOrganizations(
                state_, balance_, data_, rng_);
            for (auto& npc : state_.world.npcs) {
                if (!npc.alive || npc.character.society.memberships.empty()) continue;
                const auto before = npcRanksBefore.find(npc.persistentId);
                const std::string& rankNow =
                    npc.character.society.memberships.front().rankId;
                if (before != npcRanksBefore.end() && before->second != rankNow)
                    upgradeNpcLoadout(npc.persistentId, "organization rank promotion");
            }
            const int projectEvents = systems::OrganizationSystem::advanceWeek(
                state_, data_, balance_, rng_);
            const int marriages = systems::NpcSocialEngine::advanceCourtship(
                state_, state_.world.day, rng_);
            const int mentors = systems::NpcSocialEngine::assignMentors(
                state_, state_.world.day, rng_);
            const int bouts = systems::NpcSocialEngine::advancePublicBout(
                state_, state_.world.day, rng_);
            if (organizationEvents + projectEvents + marriages + mentors + bouts > 0)
                recordChronicle("society",
                    "Organizations stirred: " +
                        std::to_string(organizationEvents + projectEvents) +
                        " memberships/projects changed, " +
                        std::to_string(marriages) + " courtships concluded, " +
                        std::to_string(mentors) + " apprenticeships formed, " +
                        std::to_string(bouts) + " exhibition bouts held.", 0);
        }
    }
    runPlayerShop();
    // A small deterministic slice of town life each day, kept as flavour.
    {
        static const char* vignettes[] = {
            "Children race past the well, shrieking.",
            "A merchant argues prices with a farmer.",
            "Crows gather over the east fields.",
            "Someone practices a blade behind the tavern.",
            "A drunk is helped home by two friends.",
            "Laundry snaps in the wind between houses.",
            "A dog follows the guard patrol, uninvited.",
            "Two elders trade news on a shaded bench."
        };
        const unsigned seed = static_cast<unsigned>(systems::LootEngine::seedFor(
            "vignette|" + state_.currentTownId, state_.world.day, 0));
        recordChronicle("life",
            vignettes[seed % (sizeof(vignettes) / sizeof(vignettes[0]))], 0);
    }
    // Epidemic days can sicken the player where they stand.
    if (const auto pulseIt = state_.townPulse.find(state_.currentTownId);
        pulseIt != state_.townPulse.end() && pulseIt->second.activeEventKind == "epidemic" &&
        rng_.chance(0.15) &&
        injuryEngine_.inflictAilment(character(), "sickness",
            core::InjurySeverity::Minor, "epidemic",
            "Fever from the epidemic takes hold."))
        recordEvent(core::DomainEventType::World,
            "You catch the sickness going around town.");
    if (townEngine_.restockIfDue(state_))
        recordEvent(core::DomainEventType::World, "Town merchants restocked their shelves.");
    townPulseEngine_.applyEventStockEffects(state_);
    for (const auto& message : systems::MarketEngine::advanceDay(
            state_, data_, items_, catalog_, balance_))
        recordEvent(core::DomainEventType::World, message);
    systems::GatheringResolver::advanceDay(state_);
    for (const auto& message : questEngine_.advanceDay(state_))
        recordEvent(core::DomainEventType::World, message);
    questEngine_.ensureBoard(state_, state_.currentTownId);
    {
        std::vector<std::string> expiredRentals;
        for (const auto& [propertyId, owned] : state_.ownedProperties)
            if (owned.rented && state_.world.day > owned.rentExpiryDay)
                expiredRentals.push_back(propertyId);
        for (const auto& propertyId : expiredRentals) {
            const auto* definition = data_.property(propertyId);
            state_.ownedProperties.erase(propertyId);
            state_.farms.erase(propertyId);
            recordEvent(core::DomainEventType::World,
                "Your rental at " + (definition ? definition->name : propertyId) +
                " has ended. Stored items remain there until you rent or buy again.");
        }
    }
    if (state_.world.day > 0 && state_.world.day % 30 == 0) {
        for (const auto& [propertyId, owned] : state_.ownedProperties) {
            if (owned.rented) continue; // rent replaces upkeep
            const auto* definition = data_.property(propertyId);
            if (!definition) continue;
            const int upkeep = static_cast<int>(std::ceil(definition->price *
                balance_.town.propertyUpkeepFraction));
            if (upkeep <= 0) continue;
            if (core::pay(character(), {upkeep, definition->currency}))
                recordEvent(core::DomainEventType::World,
                    "Monthly upkeep for " + definition->name + ": " +
                    core::formatCurrency({upkeep, definition->currency}) + ".");
            else
                recordEvent(core::DomainEventType::World,
                    "Upkeep for " + definition->name + " is overdue.");
        }
    }
    for (auto& [propertyId, owned] : state_.ownedProperties) {
        if (!owned.hasReadyFacility("pond", state_.world.day)) continue;
        if (owned.pondNextYieldDay <= 0) owned.pondNextYieldDay = state_.world.day + 3;
        if (state_.world.day < owned.pondNextYieldDay) continue;
        auto& stock = state_.propertyStorage[propertyId];
        const auto fishIt = items_.items().find("fresh_fish");
        if (fishIt == items_.items().end()) continue;
        auto found = std::find_if(stock.begin(), stock.end(),
            [](const core::InventoryStack& stack) {
                return stack.itemId == "fresh_fish" && stack.instanceId.empty();
            });
        if (found != stock.end()) {
            found->quantity += 1;
            if (found->storedDay < 0) found->storedDay = state_.world.day;
        } else {
            core::InventoryStack stack;
            stack.itemId = "fresh_fish";
            stack.quantity = 1;
            stack.storedDay = state_.world.day;
            stock.push_back(stack);
        }
        owned.pondNextYieldDay = state_.world.day + 3;
        recordEvent(core::DomainEventType::World,
            "The pond at your property yields a fresh fish (stored).");
    }
    if (balance_.food.pantrySpoilage) {
        for (auto& [propertyId, stock] : state_.propertyStorage) {
            for (auto it = stock.begin(); it != stock.end();) {
                int shelfDays = 0;
                if (const auto itemIt = items_.items().find(it->itemId);
                    itemIt != items_.items().end()) {
                    if (itemIt->second.category == "food") shelfDays = 4;
                    else if (isOrganicMaterial(it->itemId)) shelfDays = 3;
                }
                if (it->storedDay >= 0 && shelfDays > 0 &&
                    state_.world.day - it->storedDay >= shelfDays) {
                    recordEvent(core::DomainEventType::World,
                        it->itemId + " spoiled in property storage.");
                    it = stock.erase(it);
                    continue;
                }
                ++it;
            }
        }
    }
    for (auto& [propertyId, owned] : state_.ownedProperties) {
        const auto* property = data_.property(propertyId);
        if (!property) continue;
        const int wages = owned.maids * 2 + owned.stewards * 5;
        if (wages > 0) {
            if (core::pay(character(), {wages, core::Currency::Gold}))
                recordEvent(core::DomainEventType::World,
                    "Household wages at " + property->name + ": " + std::to_string(wages) + " gold.");
            else {
                recordEvent(core::DomainEventType::World,
                    "Unpaid household staff leave " + property->name + ".");
                owned.maids = 0;
                owned.stewards = 0;
            }
        }
        if (owned.stewards > 0 && owned.restockBudget > 0 &&
            owned.lastRestockDay != state_.world.day) {
            owned.lastRestockDay = state_.world.day;
            int remaining = owned.restockBudget;
            int spent = 0;
            int bought = 0;
            auto& stock = state_.propertyStorage[propertyId];
            auto townStockIt = state_.townStock.find(property->townId);
            if (townStockIt != state_.townStock.end()) {
                for (int pass = 0; pass < 8; ++pass) {
                    std::string bestKey;
                    int bestValue = 1 << 30;
                    for (const auto& [key, count] : townStockIt->second) {
                        if (count <= 0) continue;
                        const auto sep = key.find(':');
                        if (sep == std::string::npos) continue;
                        const std::string itemId = key.substr(sep + 1);
                        const auto itemIt = items_.items().find(itemId);
                        if (itemIt == items_.items().end()) continue;
                        if (itemIt->second.currency != core::Currency::Gold) continue;
                        const bool food = itemIt->second.category == "food" ||
                            itemIt->second.category == "ingredient" || isOrganicMaterial(itemId);
                        if (!food || itemIt->second.value <= 0 ||
                            itemIt->second.value > remaining) continue;
                        if (itemIt->second.value < bestValue) {
                            bestValue = itemIt->second.value;
                            bestKey = key;
                        }
                    }
                    if (bestKey.empty()) break;
                    const std::string itemId = bestKey.substr(bestKey.find(':') + 1);
                    if (!core::pay(character(), {bestValue, core::Currency::Gold})) break;
                    --townStockIt->second[bestKey];
                    remaining -= bestValue;
                    spent += bestValue;
                    ++bought;
                    auto found = std::find_if(stock.begin(), stock.end(),
                        [&itemId](const core::InventoryStack& stack) {
                            return stack.itemId == itemId && stack.instanceId.empty();
                        });
                    if (found != stock.end()) {
                        ++found->quantity;
                        if (found->storedDay < 0) found->storedDay = state_.world.day;
                        else found->storedDay = std::min(found->storedDay, state_.world.day);
                    } else {
                        core::InventoryStack stack;
                        stack.itemId = itemId;
                        stack.quantity = 1;
                        stack.storedDay = state_.world.day;
                        stock.push_back(stack);
                    }
                }
            }
            owned.lastRestockReceipt = "Bought " + std::to_string(bought) + " item(s) for " +
                std::to_string(spent) + " gold";
            recordEvent(core::DomainEventType::World,
                "Steward restocked " + property->name + ": " + owned.lastRestockReceipt + ".");
        }
    }
    for (auto& [propertyId, owned] : state_.ownedProperties) {
        if (owned.arrayTier <= 0) continue;
        if (owned.arrayLastUpkeepDay == state_.world.day) continue;
        owned.arrayLastUpkeepDay = state_.world.day;
        if (!owned.arrayEnabled) continue;
        const int minGrade = owned.arrayTier >= 3 ? 2 : owned.arrayTier >= 2 ? 1 : 0;
        const double drain = owned.arrayTier >= 3 ? 100.0
            : owned.arrayTier >= 2 ? 10.0 : 1.0;
        static const char* gradeIds[] = {"spirit_stone_low", "spirit_stone_mid",
            "spirit_stone_high", "spirit_stone_supreme"};
        static const double gradeUnits[] = {1.0, 10.0, 100.0, 1000.0};
        auto& stock = state_.propertyStorage[propertyId];
        while (owned.arrayChargeUnits + 1.0e-9 < drain) {
            bool ate = false;
            for (int grade = minGrade; grade < 4; ++grade) {
                for (auto it = stock.begin(); it != stock.end(); ++it) {
                    if (it->itemId != gradeIds[grade] || it->quantity <= 0) continue;
                    owned.arrayChargeUnits += gradeUnits[grade];
                    if (--it->quantity <= 0) stock.erase(it);
                    ate = true;
                    break;
                }
                if (ate) break;
            }
            if (!ate) {
                owned.arrayChargeUnits = 0.0;
                break;
            }
        }
        if (owned.arrayChargeUnits + 1.0e-9 >= drain)
            owned.arrayChargeUnits = std::max(0.0, owned.arrayChargeUnits - drain);
    }
    for (auto& [propertyId, owned] : state_.ownedProperties) {
        int dailyIncome = 0;
        for (auto& built : owned.facilities) {
            if (built.pendingGrade > built.grade && built.upgradeReadyDay > 0 &&
                state_.world.day >= built.upgradeReadyDay) {
                built.grade = built.pendingGrade;
                built.pendingGrade = 0;
                built.upgradeReadyDay = 0;
                const auto* facility = data_.facility(built.facilityId);
                const auto* property = data_.property(propertyId);
                recordEvent(core::DomainEventType::World,
                    (facility ? facility->name : built.facilityId) + " at " +
                    (property ? property->name : propertyId) +
                    " finishes expanding to grade " + std::to_string(built.grade) + ".");
            }
            if (state_.world.day < built.readyDay) continue;
            const auto* facility = data_.facility(built.facilityId);
            const auto* property = data_.property(propertyId);
            if (!facility || !property) continue;
            if (facility->id != "forge_workshop" && facility->id != "alchemy_lab" &&
                facility->id != "guest_rooms")
                continue;
            double incomeBase = facility->price * 0.02 *
                (1.0 + ambientForTown(property->townId));
            // Steward automation improves facility throughput (staffed trade).
            if (owned.stewards > 0) incomeBase *= 1.25;
            const int income = std::max(1, static_cast<int>(std::ceil(incomeBase)));
            core::credit(character(), {income, facility->currency});
            dailyIncome += income;
            recordEvent(core::DomainEventType::World,
                facility->name + " at " + property->name + " earned " +
                core::formatCurrency({income, facility->currency}) +
                (owned.stewards > 0 ? " (steward-managed +25%)." : "."));
        }
        if (dailyIncome > 0) {
            owned.lastFacilityIncome = dailyIncome;
            owned.lastFacilityIncomeDay = state_.world.day;
            owned.facilityIncomeLifetime += dailyIncome;
        }
    }
    // Livestock: fed animals grow; adult pairs breed up to pen capacity.
    for (auto& [propertyId, owned] : state_.ownedProperties) {
        if (!owned.hasReadyFacility("animal_pen", state_.world.day)) continue;
        for (auto& animal : owned.animals) {
            const auto* def = data_.animal(animal.speciesId);
            if (def && animal.fedThroughDay >= state_.world.day - 1 &&
                animal.growthDays < def->growDays)
                ++animal.growthDays;
        }
        std::map<std::string, int> adultsBySpecies;
        for (const auto& animal : owned.animals) {
            const auto* def = data_.animal(animal.speciesId);
            if (def && animal.growthDays >= def->growDays)
                adultsBySpecies[animal.speciesId] += 1;
        }
        for (const auto& [speciesId, adultCount] : adultsBySpecies) {
            if (adultCount < 2) continue;
            const auto* def = data_.animal(speciesId);
            if (!def || def->breedDays <= 0) continue;
            bool due = false;
            for (auto& animal : owned.animals)
                if (animal.speciesId == speciesId && animal.nextBreedDay <= state_.world.day)
                    due = true;
            if (!due) continue;
            if (penUsedUnits(owned) + def->capacityCost > 20) continue;
            core::PenAnimalState offspring;
            offspring.speciesId = speciesId;
            offspring.acquiredDay = state_.world.day;
            offspring.fedThroughDay = state_.world.day;
            offspring.nextProduceDay = state_.world.day + def->growDays;
            offspring.nextBreedDay = state_.world.day + def->breedDays;
            owned.animals.push_back(offspring);
            for (auto& animal : owned.animals)
                if (animal.speciesId == speciesId)
                    animal.nextBreedDay = state_.world.day + def->breedDays;
            const auto* property = data_.property(propertyId);
            if (property && property->townId == state_.currentTownId)
                recordEvent(core::DomainEventType::World,
                    "A " + def->name + " is born at " + property->name + ".");
        }
    }
    // Snare traps check once per day.
    for (auto trapIt = state_.placedTraps.begin(); trapIt != state_.placedTraps.end();) {
        if (trapIt->placedDay >= state_.world.day) {
            ++trapIt;
            continue;
        }
        bool broke = false;
        if (rng_.chance(trapIt->tier >= 2 ? 0.5 : 0.35)) {
            const auto* trapLocation = data_.location(trapIt->locationId);
            std::string catchId = "rabbit_meat";
            if (trapLocation != nullptr && trapLocation->kind == "riverbank")
                catchId = "fresh_fish";
            else if (rng_.chance(0.3))
                catchId = "hare_pelt";
            const auto catchIt = items_.items().find(catchId);
            if (catchIt != items_.items().end() &&
                character().inventory.add(catchIt->second, 1) &&
                trapLocation != nullptr &&
                trapLocation->townId == state_.currentTownId)
                recordEvent(core::DomainEventType::World,
                    "A snare at " + trapLocation->name + " caught " +
                        catchIt->second.name + ".");
            broke = rng_.chance(0.2);
        }
        if (broke) {
            const auto* trapLocation = data_.location(trapIt->locationId);
            if (trapLocation != nullptr && trapLocation->townId == state_.currentTownId)
                recordEvent(core::DomainEventType::World,
                    "A snare at " + trapLocation->name + " broke.");
            trapIt = state_.placedTraps.erase(trapIt);
        } else {
            ++trapIt;
        }
    }
    auto& player = character();
    ++player.elapsedDaysInYear;
    if (player.elapsedDaysInYear >= 365) {
        player.elapsedDaysInYear = 0;
        ++player.age;
    }
    player.lifeStage = player.age < 6 ? "child" : player.age < 16 ? "youth"
        : player.age < 60 ? "adult" : "elder";
    if (!state_.masterMode && player.maximumLifespan > 0 &&
        player.age >= player.maximumLifespan) {
        handleLethalDeath("old age");
        return;
    }
    const double recovered = cultivation_.restoreQi(player, 24.0, false);
    if (recovered > 0.0) {
        recordEvent(core::DomainEventType::World,
            "A day passes. Passive Qi recovery: +" + std::to_string(recovered) + ".");
    } else {
        recordEvent(core::DomainEventType::World, "A day passes.");
    }
}


void GameSession::applyNpcMinds() {
    const int hour = static_cast<int>(std::floor(std::fmod(state_.hoursIntoDay, 24.0)));
    int detailedEvaluated = 0;
    int socialEvaluations = 0;
    for (auto& npc : state_.world.npcs) {
        if (!npc.alive) continue;
        if (npc.detailedSimulation) {
            if (detailedEvaluated >= balance_.society.detailedNpcBudget) continue;
            ++detailedEvaluated;
        }
        const bool named = npc.persistentId.rfind("born_", 0) != 0;
        if (npc.settlementId != state_.currentTownId && !named) continue;
        if (!named) {
            // Evaluation budget (Phase M4): background townsfolk evaluate
            // every other hour, staggered by identity hash.
            std::size_t hash = 0;
            for (char ch : npc.persistentId) hash = hash * 31 + static_cast<unsigned char>(ch);
            if ((hash + static_cast<std::size_t>(hour)) % 2 == 1) continue;
        }
        const auto decision = mindEngine_.evaluate(state_, npc, state_.world.day, hour);
        const std::string intent = systems::NpcMindEngine::nextPlanAction(npc, decision.intent,
            state_.world.day, hour, balance_.society.maxPlanSteps);
        npc.goal = intent;
        if (updateNpcExhaustion(npc)) {
            npc.plan = {};
            continue;
        }
        auto& character = npc.character;
        if (intent == "eat") {
            if (npc.purchasesDay != state_.world.day) {
                npc.purchasesDay = state_.world.day;
                npc.purchasesToday = 0;
            }
            if (npc.larder <= 0 && balance_.society.npcRationPrice > 0 &&
                npc.character.goldCoins >= balance_.society.npcRationPrice &&
                npc.purchasesToday < balance_.mind.maxDailyPurchases) {
                core::pay(npc.character, {balance_.society.npcRationPrice, core::Currency::Gold});
                state_.townTreasury[npc.settlementId] += balance_.society.npcRationPrice;
                npc.larder = std::max(1, balance_.society.npcLarderCap);
                ++npc.purchasesToday;
            }
            if (npc.larder > 0) {
                const auto larderIt = items_.items().find("travel_ration");
                if (larderIt != items_.items().end()) {
                    --npc.larder;
                    needsEngine_.eat(character, larderIt->second.hungerReduction);
                    continue;
                }
            }
            if (npc.purchasesDay != state_.world.day) {
                npc.purchasesDay = state_.world.day;
                npc.purchasesToday = 0;
            }
            const auto rationIt = items_.items().find("travel_ration");
            if (rationIt != items_.items().end()) {
                bool ate = false;
                if (character.inventory.stackFor("travel_ration") != nullptr &&
                    character.inventory.remove("travel_ration", 1,
                        rationIt->second.weight)) {
                    needsEngine_.eat(character, rationIt->second.hungerReduction);
                    ate = true;
                } else if (const auto* town = townEngine_.town(npc.settlementId)) {
                    if (npc.purchasesToday < balance_.mind.maxDailyPurchases)
                    for (const auto& building : town->buildings) {
                        if (building.serviceType != "general_store" &&
                            building.serviceType != "market")
                            continue;
                        const std::string key = building.id + ":travel_ration";
                        auto& stock = state_.townStock[npc.settlementId][key];
                        if (stock <= 0) continue;
                        const auto price = townEngine_.buyPriceQuote(state_,
                            npc.settlementId, character, rationIt->second, stock,
                            std::max(1, stock));
                        if (!core::pay(character, {price.amount, price.currency})) continue;
                        --stock;
                        needsEngine_.eat(character, rationIt->second.hungerReduction);
                        ate = true;
                        ++npc.purchasesToday;
                        if (npc.settlementId == state_.currentTownId)
                            recordEvent(core::DomainEventType::World,
                                character.name + " buys a travel ration.");
                        break;
                    }
                }
                if (!ate && !npc.spouseId.empty()) {
                    // Household pooling (Phase M3): a fed spouse shares rations.
                    for (auto& spouse : state_.world.npcs) {
                        if (spouse.persistentId != npc.spouseId || !spouse.alive) continue;
                        if (spouse.character.inventory.stackFor("travel_ration") != nullptr &&
                            spouse.character.inventory.remove("travel_ration", 1,
                                rationIt->second.weight)) {
                            needsEngine_.eat(character, rationIt->second.hungerReduction);
                            if (npc.settlementId == state_.currentTownId)
                                recordEvent(core::DomainEventType::World,
                                    character.name + " eats a ration shared by their spouse.");
                        }
                        break;
                    }
                }
            }
        } else if (intent == "treat") {
            const auto* town = townEngine_.town(npc.settlementId);
            const registry::TownBuildingDefinition* clinic = nullptr;
            if (town != nullptr)
                for (const auto& building : town->buildings)
                    if (building.serviceType == "clinic") clinic = &building;
            std::string reason;
            if (town != nullptr && clinic != nullptr &&
                townEngine_.serviceAvailable(state_, *town, clinic->id, reason)) {
                const int fee = static_cast<int>(
                    std::ceil(balance_.injury.clinicTreatmentFee));
                if (core::pay(character, {fee, core::Currency::Gold})) {
                    bool treated = false;
                    for (auto it = character.ailments.begin();
                         it != character.ailments.end(); ++it) {
                        if (it->kind == "curse") continue;
                        if (it->kind == "soul") {
                            it->hoursRemaining *= (1.0 - std::clamp(
                                balance_.injury.clinicSoulRecoveryFraction, 0.0, 1.0));
                            if (it->hoursRemaining <= 0.0) character.ailments.erase(it);
                        } else {
                            character.ailments.erase(it);
                        }
                        treated = true;
                        break;
                    }
                    if (!treated && !character.injuries.empty()) {
                        auto& injury = character.injuries.front();
                        injury.treated = true;
                        injury.requiresTreatment = false;
                        injury.healingHoursRemaining = std::max(0.0,
                            injury.healingHoursRemaining *
                                (1.0 - balance_.injury.treatmentHealingFraction));
                        treated = true;
                    }
                    if (treated && npc.settlementId == state_.currentTownId)
                        recordEvent(core::DomainEventType::World,
                            character.name + " visits the clinic.");
                }
            }
        } else if (intent == "organize") {
            // Autonomous organization politics: NPC members build standing in
            // their own faction and quietly shift patron/rival influence.
            for (auto& entry : npc.character.society.memberships) {
                if (entry.organizationId.empty()) continue;
                entry.loyalty = std::min(100.0, entry.loyalty + 0.25);
                entry.contribution = std::min(1000000.0, entry.contribution + 0.15);
                entry.reputation = std::min(100.0, entry.reputation + 0.10);
                auto& orgWorld = state_.organizationWorld[entry.organizationId];
                if (orgWorld.politicalStability <= 0.0)
                    orgWorld.politicalStability = 50.0;
                if (npc.persistentId == orgWorld.patronNpcId) {
                    orgWorld.patronInfluence =
                        std::clamp(orgWorld.patronInfluence + 0.15, 0.0, 100.0);
                    orgWorld.politicalStability =
                        std::clamp(orgWorld.politicalStability + 0.2, 0.0, 100.0);
                } else if (npc.persistentId == orgWorld.internalRivalNpcId) {
                    orgWorld.rivalInfluence =
                        std::clamp(orgWorld.rivalInfluence + 0.15, 0.0, 100.0);
                    orgWorld.politicalStability =
                        std::clamp(orgWorld.politicalStability - 0.2, 0.0, 100.0);
                }
            }
        } else if (intent == "care") {
            // Family care: restore mood, strengthen the bond, and warm the
            // player's household relationship when married to them.
            character.needs.mentalFatigue =
                std::min(100.0, character.needs.mentalFatigue + 8.0);
            if (!npc.spouseId.empty()) {
                for (auto& kin : state_.world.npcs) {
                    if (kin.persistentId != npc.spouseId || !kin.alive) continue;
                    kin.character.needs.mentalFatigue =
                        std::min(100.0, kin.character.needs.mentalFatigue + 5.0);
                    systems::SocietyEngine::recordRelationshipEvent(
                        npc.character.society, kin.persistentId, "family time",
                        "shared a quiet meal and checked in");
                    systems::SocietyEngine::recordRelationshipEvent(
                        kin.character.society, npc.persistentId, "family time",
                        "shared a quiet meal and checked in");
                    if (kin.persistentId == "player" && state_.world.day % 7 == 0) {
                        state_.npcFavor[npc.persistentId] += 1;
                        if (npc.settlementId == state_.currentTownId)
                            recordEvent(core::DomainEventType::World,
                                npc.character.name + " makes time for the family at home.");
                    }
                    break;
                }
            }
        } else if (intent == "trade") {
            // Independent side trade: modest coin from the local economy,
            // capped by the same daily purchase/activity budget as other minds.
            if (npc.purchasesDay != state_.world.day) {
                npc.purchasesDay = state_.world.day;
                npc.purchasesToday = 0;
            }
            if (npc.purchasesToday < balance_.mind.maxDailyPurchases) {
                const int earned = 2 + std::max(0, npc.realmTier);
                if (state_.townTreasury.contains(npc.settlementId))
                    state_.townTreasury[npc.settlementId] =
                        std::max<long long>(0,
                            state_.townTreasury[npc.settlementId] - earned);
                core::credit(character, {earned, core::Currency::Gold});
                ++npc.purchasesToday;
            }
        } else if (intent == "socialize") {
            if (socialEvaluations >= balance_.society.socialEvaluationsPerHour) continue;
            ++socialEvaluations;
            core::Npc* partner = systems::NpcSocialEngine::choosePartner(
                state_, npc, state_.world.day);
            if (partner != nullptr) {
                const auto result = systems::NpcSocialEngine::socialize(
                    state_, npc, *partner, balance_, state_.world.day);
                if (result.notable && npc.settlementId == state_.currentTownId)
                    recordChronicle("society", result.description, 1,
                        npc.settlementId);
            }
        }
    }
}

void GameSession::summarizeDistantNpcs() {
    for (auto& npc : state_.world.npcs) {
        if (!npc.alive || npc.settlementId == state_.currentTownId) continue;
        if (updateNpcExhaustion(npc)) continue;
        auto& character = npc.character;
        if (character.needs.hunger > 70.0) {
            const auto rationIt = items_.items().find("travel_ration");
            bool ate = false;
            if (rationIt != items_.items().end() &&
                character.inventory.stackFor("travel_ration") != nullptr &&
                character.inventory.remove("travel_ration", 1, rationIt->second.weight)) {
                needsEngine_.eat(character, rationIt->second.hungerReduction);
                ate = true;
            }
            if (!ate && rationIt != items_.items().end() &&
                npc.purchasesDay != state_.world.day) {
                npc.purchasesDay = state_.world.day;
                npc.purchasesToday = 0;
            }
            if (!ate && rationIt != items_.items().end() &&
                npc.purchasesToday < balance_.mind.maxDailyPurchases) {
                if (const auto* town = townEngine_.town(npc.settlementId)) {
                    for (const auto& building : town->buildings) {
                        if (building.serviceType != "general_store" &&
                            building.serviceType != "market")
                            continue;
                        const std::string key = building.id + ":travel_ration";
                        auto& stock = state_.townStock[npc.settlementId][key];
                        if (stock <= 0) continue;
                        const auto price = townEngine_.buyPriceQuote(state_,
                            npc.settlementId, character, rationIt->second, stock,
                            std::max(1, stock));
                        if (!core::pay(character, {price.amount, price.currency}))
                            continue;
                        --stock;
                        ++npc.purchasesToday;
                        needsEngine_.eat(character, rationIt->second.hungerReduction);
                        break;
                    }
                }
            }
        }
        if (!character.injuries.empty()) {
            const int fee = static_cast<int>(
                std::ceil(balance_.injury.clinicTreatmentFee));
            if (core::pay(character, {fee, core::Currency::Gold})) {
                auto& injury = character.injuries.front();
                injury.treated = true;
                injury.requiresTreatment = false;
                injury.healingHoursRemaining =
                    std::max(0.0, injury.healingHoursRemaining - 12.0);
            }
        }
        if (character.needs.limitingFatigue() < 30.0) {
            character.needs.physicalFatigue =
                std::min(100.0, character.needs.physicalFatigue + 40.0);
            character.needs.mentalFatigue =
                std::min(100.0, character.needs.mentalFatigue + 40.0);
        }
    }
}

void GameSession::spreadInformation() {
    const int cap = balance_.society.maxKnownFactsPerNpc;
    int spreads = 0;
    for (std::size_t index = 0; index < state_.world.npcs.size(); ++index) {
        if (spreads >= balance_.society.factSpreadsPerDay) break;
        auto& npc = state_.world.npcs[index];
        if (!npc.alive) continue;
        systems::InformationEngine::decay(npc, balance_.society.factConfidenceDecay,
            balance_.society.factMinimumConfidence);
        if (npc.knownFacts.empty()) continue;
        // Whole-jurisdiction spread: towns the player is in run daily; distant
        // towns aggregate weekly on a deterministic tick.
        if (npc.settlementId != state_.currentTownId && state_.world.day % 7 != 0)
            continue;
        if (!rng_.chance(balance_.society.factSpreadChance)) continue;
        const auto* fact = systems::InformationEngine::mostShareable(npc);
        if (fact == nullptr) continue;
        std::string targetId = npc.spouseId;
        if (targetId.empty() && !npc.character.society.relationships.empty()) {
            const auto& relationships = npc.character.society.relationships;
            targetId = relationships[
                (index + static_cast<std::size_t>(state_.world.day)) %
                    relationships.size()].otherCharacterId;
        }
        if (targetId.empty() || targetId == npc.persistentId) continue;
        for (auto& other : state_.world.npcs) {
            if (other.persistentId != targetId || !other.alive) continue;
            systems::InformationEngine::learn(other, *fact, cap);
            ++spreads;
            break;
        }
    }
}

void GameSession::decayStolenGoods() {
    if (!hasCharacter()) return;
    for (auto& stack : character().inventory.stacks) {
        if (!stack.stolen) continue;
        if (state_.world.day - stack.stolenDay < balance_.society.stolenDecayDays)
            continue;
        const auto itemIt = items_.items().find(stack.itemId);
        const bool highValue = itemIt != items_.items().end() &&
            (itemIt->second.value >= balance_.society.stolenHighValueThreshold ||
             itemIt->second.tier >= balance_.society.stolenHighValueTier);
        if (!highValue) stack.stolen = false;
    }
}


void GameSession::deliverLetters() {
    for (auto& letter : state_.letters) {
        if (letter.delivered || state_.world.day < letter.deliverDay) continue;
        letter.delivered = true;
        letter.read = false;
        const core::Npc* npc = findNpc(letter.npcId);
        const std::string name = npc ? npc->character.name : letter.npcName;
        const auto favorIt = state_.npcFavor.find(letter.npcId);
        const int favor = favorIt == state_.npcFavor.end() ? 0 : favorIt->second;
        const std::string tone = favor >= 30 ? "warmly"
            : favor <= -20 ? "coldly" : "politely";
        if (letter.topic == "news") {
            std::string digest;
            for (const auto& line : townDigest(
                     npc ? npc->settlementId : state_.currentTownId, 2)) {
                if (!digest.empty()) digest += " ";
                digest += line;
            }
            letter.reply = name + " writes " + tone + ": \"" + digest + "\"";
        } else if (letter.topic == "favor") {
            letter.reply = name + " writes " + tone + ": \"" +
                (favor >= 20 ? "You have done right by me. Name what you need."
                             : "We hardly know each other. Come see me in person.") + "\"";
        } else if (letter.topic == "business") {
            letter.reply = name + " writes " + tone +
                ": \"Prices move with the roads. If you have goods, bring them to " +
                (npc ? npc->settlementId : std::string("town")) + ".\"";
        } else {
            letter.reply = name + " writes " + tone + ": \"Your words reached me. "
                "The days are " + (npc ? npcMood(*npc) : std::string("quiet")) +
                " here.\"";
        }
        if ((letter.topic == "favor" || letter.topic == "business") &&
            favor >= 30 && letter.attachmentItemId.empty()) {
            std::size_t salt = 0;
            for (unsigned char ch : letter.id) salt = salt * 131 + ch;
            const char* enclosure = (salt % 2 == 0) ? "healing_pill" : "travel_ration";
            if (items_.items().contains(enclosure)) {
                letter.attachmentItemId = enclosure;
                letter.attachmentQuantity = 1;
                letter.reply += " They enclose a small gift.";
            }
        }
    }
}

void GameSession::runPlayerShop() {
    auto& shop = state_.shop;
    if (!shop.open) return;
    const auto* town = townEngine_.town(shop.townId);
    if (!town) return;
    // Steward-run supply chain: stored property goods top the stall up daily.
    if (shop.autoSupplyEnabled && !shop.supplyPropertyId.empty() &&
        shop.lastAutoSupplyDay != state_.world.day) {
        shop.lastAutoSupplyDay = state_.world.day;
        shop.autoSuppliedLast = 0;
        const auto ownedIt = state_.ownedProperties.find(shop.supplyPropertyId);
        const auto* property = data_.property(shop.supplyPropertyId);
        const auto storageIt = state_.propertyStorage.find(shop.supplyPropertyId);
        if (ownedIt != state_.ownedProperties.end() && property != nullptr &&
            property->townId == shop.townId && ownedIt->second.stewards > 0 &&
            storageIt != state_.propertyStorage.end()) {
            auto& storage = storageIt->second;
            const int target = std::clamp(shop.autoSupplyTarget, 1, 50);
            for (auto stackIt = storage.begin(); stackIt != storage.end();) {
                if (stackIt->quantity <= 0 || stackIt->itemId == core::GoldCoinItemId ||
                    !stackIt->instanceId.empty()) {
                    ++stackIt;
                    continue;
                }
                const auto defIt = items_.items().find(stackIt->itemId);
                if (defIt == items_.items().end()) {
                    ++stackIt;
                    continue;
                }
                const int have = shop.stock[stackIt->itemId];
                const int move = std::min(stackIt->quantity, std::max(0, target - have));
                if (move <= 0) {
                    ++stackIt;
                    continue;
                }
                shop.stock[stackIt->itemId] += move;
                if (!shop.prices.contains(stackIt->itemId))
                    shop.prices[stackIt->itemId] = std::max(1, defIt->second.value);
                shop.autoSuppliedLast += move;
                stackIt->quantity -= move;
                if (stackIt->quantity <= 0) stackIt = storage.erase(stackIt);
                else ++stackIt;
            }
            if (shop.autoSuppliedLast > 0) {
                recordChronicle("market",
                    "Steward moved " + std::to_string(shop.autoSuppliedLast) +
                        " item(s) from " + property->name + " to your stall.",
                    1, shop.townId);
            }
        }
    }
    std::vector<std::pair<std::string, int>> sales;
    for (auto& [itemId, quantity] : shop.stock) {
        if (quantity <= 0) continue;
        const auto defIt = items_.items().find(itemId);
        if (defIt == items_.items().end()) continue;
        const int price = shop.prices.contains(itemId) ? shop.prices[itemId]
                                                      : defIt->second.value;
        // NPC customer traffic compares the asking price with the current
        // living-market value rather than a static base value.
        const double localMarketValue = static_cast<double>(defIt->second.value) *
            systems::MarketEngine::priceMultiplier(state_, shop.townId, defIt->second);
        const double valueRatio = localMarketValue / std::max(1, price);
        const double chance = std::clamp(0.01 + town->population / 4000.0, 0.0, 0.5) *
            std::clamp(valueRatio, 0.1, 2.0);
        if (!rng_.chance(chance)) continue;
        const int sold = std::min(quantity, valueRatio >= 1.5 ? 2 : 1);
        quantity -= sold;
        core::credit(character(), {price * sold, core::Currency::Gold});
        shop.goldEarned += price * sold;
        systems::MarketEngine::recordPlayerTrade(state_, shop.townId, defIt->second,
            sold, false);
        sales.push_back({defIt->second.name, sold});
    }
    for (const auto& [name, sold] : sales)
        recordChronicle("market", "A customer bought " + std::to_string(sold) + "x " +
            name + " at your stall.", 1, shop.townId);
}

void GameSession::rollNpcRequests() {
    if (!state_.hasCharacter) return;
    for (auto& npc : state_.world.npcs) {
        if (!npc.alive || npc.persistentId.rfind("born_", 0) == 0) continue;
        if (npc.settlementId != state_.currentTownId) continue;
        if (npc.request.active) {
            if (state_.world.day > npc.request.expiresDay) npc.request = {};
            continue;
        }
        if (!rng_.chance(balance_.social.requestChancePerNamedNpcPerDay)) continue;
        core::NpcRequestState request;
        request.active = true;
        request.offeredDay = state_.world.day;
        request.expiresDay = state_.world.day +
            std::max(1, balance_.social.requestDurationDays);
        request.rewardFavor = balance_.social.requestRewardFavor;
        request.rewardGold = balance_.social.requestRewardGoldBase + npc.realmTier * 4;
        std::string rivalId;
        for (const auto& relationship : npc.character.society.relationships) {
            if (relationship.namedState != "rival" &&
                relationship.namedState != "enemy") continue;
            const auto* rival = findNpc(relationship.otherCharacterId);
            if (rival != nullptr && rival->alive &&
                rival->settlementId == state_.currentTownId)
                rivalId = rival->persistentId;
        }
        if (!rivalId.empty() && rng_.chance(0.35)) {
            const auto* rival = findNpc(rivalId);
            request.kind = "mediate";
            request.targetNpcId = rivalId;
            request.rewardFavor += 2;
            request.text = "Would you help me make peace with " +
                (rival ? rival->character.name : rivalId) +
                "? An hour of your time could mend it.";
        } else if (npc.drive == "survival" || npc.character.needs.hunger >= 50.0) {
            request.kind = "deliver";
            request.itemId = "travel_ration";
            request.quantity = 2;
            request.text = "I am hungry. Bring me 2 travel rations and I will not forget it.";
        } else if ((npc.drive == "wealth" || npc.drive == "cultivation") &&
                   rng_.chance(0.35) &&
                   !data_.crafting().balance().starterSchematicIds.empty()) {
            const auto& starters = data_.crafting().balance().starterSchematicIds;
            const std::string& schematicId = starters[static_cast<std::size_t>(
                rng_.rangeInt(0, static_cast<int>(starters.size()) - 1))];
            const auto* schematic = data_.crafting().schematic(schematicId);
            request.kind = "commission";
            request.itemId = schematicId;
            request.quantity = 1;
            request.rewardGold += 25;
            request.text = "Commission: craft me a " +
                (schematic ? schematic->name : schematicId) + " and I will pay well.";
        } else if (npc.drive == "wealth") {
            request.kind = "deliver";
            request.itemId = "ember_herb";
            request.quantity = 2;
            request.text = "Bring me 2 ember herbs; I have buyers waiting.";
        } else if (npc.drive == "duty" || npc.drive == "cultivation") {
            request.kind = "errand";
            request.text =
                "Give me an hour of your time - drills, stories, or an extra pair of hands.";
        } else {
            request.kind = "errand";
            request.text = "Would you help me for an hour? Family matters weigh on me.";
        }
        request.id = "req_" + npc.persistentId + "_" + std::to_string(state_.world.day);
        npc.request = std::move(request);
        recordChronicle("life", npc.character.name + " has an errand to ask of you.", 1);
    }
}


} // namespace terra::app
