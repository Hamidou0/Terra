#include "TownPulseEngine.h"

#include "systems/TownEngine.h"
#include "systems/NpcMindEngine.h"

#include "systems/CharacterGenerator.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <random>
#include <set>

namespace terra::systems {
namespace {

std::mt19937 rngFor(long long day, const std::string& key, std::uint32_t salt) {
    const auto hashed = std::hash<std::string>{}(key);
    std::uint32_t seed = static_cast<std::uint32_t>(hashed);
    seed ^= static_cast<std::uint32_t>(day) * 2654435761u;
    seed ^= salt * 40503u + 0x9e3779b9u;
    return std::mt19937(seed);
}

std::string weatherFor(long long day, const std::string& townId) {
    const long long dayOfYear = ((day % 360) + 360) % 360;
    const long long season = dayOfYear / 90; // 0 spring .. 3 winter
    double clear = 0.55, rain = 0.35, storm = 0.10, snow = 0.0;
    if (season == 1) { clear = 0.45; rain = 0.30; storm = 0.25; }
    else if (season == 2) { clear = 0.65; rain = 0.30; storm = 0.05; }
    else if (season == 3) { clear = 0.55; rain = 0.05; storm = 0.10; snow = 0.30; }
    auto rng = rngFor(day, townId, 77);
    const double roll = std::uniform_real_distribution<double>(0.0, 1.0)(rng);
    if (roll < clear) return "clear";
    if (roll < clear + rain) return "rain";
    if (roll < clear + rain + storm) return "storm";
    return snow > 0.0 ? "snow" : "rain";
}

std::string stockKey(const std::string& buildingId, const std::string& itemId) {
    return buildingId + ":" + itemId;
}

const char* eventLabel(const std::string& kind) {
    if (kind == "shortage") return "shortage";
    if (kind == "bandits") return "bandit activity";
    if (kind == "merchant") return "merchant caravan";
    if (kind == "beast") return "beast sighting";
    if (kind == "epidemic") return "sickness";
    if (kind == "festival") return "market festival";
    return "trouble";
}

// Civic jobs whose pay rises while the matching event is active.
const std::set<std::string>& jobsBoostedBy(const std::string& kind) {
    static const std::set<std::string> bandits{"guarding", "caravan_guard", "city_watch"};
    static const std::set<std::string> shortage{"hauling", "courier", "dock_work", "market_porter"};
    static const std::set<std::string> merchant{"shopkeeping", "market_porter", "clerk_work"};
    static const std::set<std::string> beast{"guarding", "city_watch", "caravan_guard"};
    static const std::set<std::string> festival{"shopkeeping", "ring_fighting", "market_porter"};
    static const std::set<std::string> none;
    if (kind == "bandits") return bandits;
    if (kind == "shortage") return shortage;
    if (kind == "merchant") return merchant;
    if (kind == "beast") return beast;
    if (kind == "festival") return festival;
    return none;
}

std::vector<std::string> shuffledSample(std::mt19937& rng,
                                        const std::vector<std::string>& values,
                                        std::size_t count) {
    std::vector<std::string> result = values;
    std::shuffle(result.begin(), result.end(), rng);
    if (result.size() > count) result.resize(count);
    return result;
}

std::string joinNames(const std::vector<std::string>& values, std::size_t maximum) {
    std::string out;
    for (std::size_t i = 0; i < values.size() && i < maximum; ++i) {
        if (i > 0) out += ", ";
        out += values[i];
    }
    if (values.size() > maximum) out += ", ...";
    return out;
}

} // namespace

TownPulseEngine::TownPulseEngine(const registry::GameDataRegistry& data,
                                 const registry::ItemRegistry& items,
                                 const config::BalanceConfig& balance)
    : data_(data), items_(items), balance_(balance) {}

void TownPulseEngine::ensure(core::GameState& state) const {
    const long long day = state.world.day;
    for (const auto& town : data_.towns()) {
        auto& pulse = state.townPulse[town.id];
        pulse.weatherKind = weatherFor(day, town.id);
        if (pulse.postedJobIds.empty()) {
            auto rng = rngFor(day, town.id, 1);
            pulse.postedJobIds = shuffledSample(
                rng, town.jobBoardActivityIds,
                static_cast<std::size_t>(std::max(0, balance_.town.pulseJobBoardSize)));
            pulse.jobPayMultipliers.clear();
            std::uniform_real_distribution<double> pay(
                balance_.town.pulseJobPayMultiplierMinimum,
                balance_.town.pulseJobPayMultiplierMaximum);
            for (const auto& jobId : pulse.postedJobIds)
                pulse.jobPayMultipliers[jobId] = pay(rng);
            pulse.jobsPostedDay = day;
        }
    }
    if (state.organizationTaskPostings.empty()) {
        for (const auto& organization : data_.organizations()) {
            if (organization.tasks.empty()) continue;
            std::vector<std::string> taskIds;
            for (const auto& task : organization.tasks) taskIds.push_back(task.id);
            auto rng = rngFor(day, organization.id, 21);
            state.organizationTaskPostings[organization.id] = shuffledSample(
                rng, taskIds,
                static_cast<std::size_t>(std::max(0, balance_.town.pulseOrganizationTaskBoardSize)));
        }
        state.organizationTasksPostedDay = day;
    }
}

double TownPulseEngine::jobPayMultiplier(const core::GameState& state,
                                         const std::string& townId,
                                         const std::string& jobId) const {
    const auto pulse = state.townPulse.find(townId);
    if (pulse == state.townPulse.end()) return 1.0;
    const auto found = pulse->second.jobPayMultipliers.find(jobId);
    if (found == pulse->second.jobPayMultipliers.end()) return 1.0;
    return std::clamp(found->second, 0.05, 5.0);
}

namespace {

void boostEventJobs(core::TownPulseState& pulse, const std::string& kind, int severity,
                    double configuredBoost) {
    const double boost = 1.0 + (configuredBoost - 1.0) * std::max(1, severity) / 2.0;
    for (auto& [jobId, multiplier] : pulse.jobPayMultipliers) {
        if (jobsBoostedBy(kind).contains(jobId))
            multiplier = std::max(multiplier, boost);
    }
}

int drainForEpidemic(core::GameState& state, const registry::TownDefinition& town,
                     long long day, int severity) {
    int affected = 0;
    const double chance = std::min(0.35, 0.08 * std::max(1, severity));
    for (auto& npc : state.world.npcs) {
        if (!npc.alive || npc.settlementId != town.id) continue;
        auto rng = rngFor(day, npc.persistentId, 11);
        if (!std::bernoulli_distribution(chance)(rng)) continue;
        npc.character.needs.physicalFatigue =
            std::max(0.0, npc.character.needs.physicalFatigue - 12.0);
        npc.character.needs.mentalFatigue =
            std::max(0.0, npc.character.needs.mentalFatigue - 8.0);
        ++affected;
    }
    return affected;
}

} // namespace

std::vector<std::string> TownPulseEngine::advanceDay(core::GameState& state) const {
    std::vector<std::string> messages;
    ensure(state);
    const long long day = state.world.day;
    const auto& townBalance = balance_.town;

    // NPC life: deaths at lifespan end, monthly migration, periodic births.
    for (auto& npc : state.world.npcs) {
        if (!npc.alive) continue;
        if (npc.character.maximumLifespan > 0 &&
            npc.character.age >= npc.character.maximumLifespan) {
            npc.alive = false;
            if (npc.settlementId == state.currentTownId)
                messages.push_back(npc.character.name + " has died of old age.");
            NpcMindEngine::applyDeathRipple(state, npc, items_);
        }
    }
    // Drive drift (Phase M3): personalities evolve with age, seeded yearly.
    if (day > 0 && day % 360 == 0) {
        for (auto& npc : state.world.npcs) {
            if (!npc.alive || npc.persistentId.rfind("born_", 0) == 0) continue;
            auto driftRng = rngFor(day, npc.persistentId, 101);
            if (!std::bernoulli_distribution(0.2)(driftRng)) continue;
            const int age = npc.character.age;
            const bool hasFamily = !npc.spouseId.empty() || !npc.fatherId.empty() ||
                !npc.motherId.empty();
            std::string preferred;
            if (age < 25) preferred = npc.realmTier >= 1 ? "cultivation" : "survival";
            else if (age < 50) preferred = hasFamily ? "family" : "wealth";
            else preferred = "duty";
            npc.drive = preferred;
        }
    }
    // Hybrid goals (Phase F): named NPCs carry one bounded daily goal,
    // assigned deterministically from occupation and identity.
    for (auto& npc : state.world.npcs) {
        if (!npc.alive || !npc.goal.empty() ||
            npc.persistentId.rfind("born_", 0) == 0)
            continue;
        const std::string& occ = npc.occupation;
        const auto has = [&occ](const char* needle) {
            return occ.find(needle) != std::string::npos;
        };
        if (!npc.fightingGroup.empty() || has("Trainer") || has("Master"))
            npc.goal = "teach";
        else if (has("Healer") || has("Physician") || has("Herbalist"))
            npc.goal = "serve";
        else if (has("Guard") || has("Captain"))
            npc.goal = "guard";
        else if (npc.realmTier >= 2)
            npc.goal = "cultivate";
        else
            npc.goal = "work";
    }
    // Marriages grow out of the social web (NpcSocialEngine courtship). A
    // small monthly fallback represents arranged matches when no strong
    // affinity has formed yet.
    if (day > 0 && day % 30 == 7) {
        for (const auto& town : data_.towns()) {
            std::vector<core::Npc*> singles;
            for (auto& npc : state.world.npcs)
                if (npc.alive && npc.settlementId == town.id && npc.spouseId.empty() &&
                    npc.character.age >= balance_.character.marriageAge &&
                    npc.character.age < 60)
                    singles.push_back(&npc);
            if (singles.size() < 2) continue;
            auto rng = rngFor(day, town.id, 31);
            std::shuffle(singles.begin(), singles.end(), rng);
            for (std::size_t i = 0; i + 1 < singles.size(); i += 2) {
                core::Npc* first = singles[i];
                core::Npc* second = singles[i + 1];
                first->spouseId = second->persistentId;
                second->spouseId = first->persistentId;
                if (first->character.familyId.empty())
                    first->character.familyId = second->character.familyId.empty()
                        ? "family_" + first->persistentId
                        : second->character.familyId;
                if (second->character.familyId.empty())
                    second->character.familyId = first->character.familyId;
                if (town.id == state.currentTownId)
                    messages.push_back(first->character.name + " and " +
                        second->character.name + " were married in " + town.name + ".");
            }
        }
    }
    // Organization relations drift monthly (seeded, bounded).
    if (day > 0 && day % 30 == 0) {
        const auto& orgs = data_.organizations();
        for (std::size_t i = 0; i < orgs.size(); ++i) {
            for (std::size_t j = i + 1; j < orgs.size(); ++j) {
                auto rng = rngFor(day, orgs[i].id + "|" + orgs[j].id, 71);
                const int drift = std::uniform_int_distribution<int>(-3, 3)(rng);
                const int current = state.organizationRelations[orgs[i].id][orgs[j].id];
                const int next = std::clamp(current + drift, -100, 100);
                state.organizationRelations[orgs[i].id][orgs[j].id] = next;
                state.organizationRelations[orgs[j].id][orgs[i].id] = next;
            }
        }
    }
    if (day > 0 && day % 30 == 0) {
        const auto& towns = data_.towns();
        for (std::size_t townIndex = 0; townIndex < towns.size(); ++townIndex) {
            const auto& town = towns[townIndex];
            std::vector<core::Npc*> adults;
            for (auto& npc : state.world.npcs)
                if (npc.alive && npc.settlementId == town.id && npc.character.age >= 16)
                    adults.push_back(&npc);
            if (adults.empty() || towns.size() < 2) continue;
            auto rng = rngFor(day, town.id, 21);
            std::uniform_int_distribution<int> pickNpc(0, static_cast<int>(adults.size()) - 1);
            std::uniform_int_distribution<int> pickTown(0, static_cast<int>(towns.size()) - 2);
            int destinationIndex = pickTown(rng);
            if (static_cast<std::size_t>(destinationIndex) >= townIndex) ++destinationIndex;
            const auto& destination = towns[static_cast<std::size_t>(destinationIndex)];
            core::Npc* mover = adults[static_cast<std::size_t>(pickNpc(rng))];
            const std::string moverName = mover->character.name;
            mover->settlementId = destination.id;
            mover->workplaceId.clear();
            mover->currentLocationId = destination.npcs.empty()
                ? std::string{} : destination.npcs.front().homeId;
            if (town.id == state.currentTownId || destination.id == state.currentTownId)
                messages.push_back(moverName + " moved from " + town.name + " to " +
                    destination.name + ".");
        }
    }
    if (day > 0 && day % 30 == 15) {
        const auto& towns = data_.towns();
        for (std::size_t townIndex = 0; townIndex < towns.size(); ++townIndex) {
            const auto& town = towns[townIndex];
            long long aliveCount = 0;
            for (const auto& npc : state.world.npcs)
                if (npc.alive && npc.settlementId == town.id) ++aliveCount;
            const long long cap = town.population / 1000 + 16;
            if (aliveCount >= cap) continue;
            CharacterGenerator generator(data_, items_, balance_);
            const auto profileOf = [](const core::Character& parent) {
                core::ParentProfile profile;
                profile.record.name = parent.name;
                profile.record.raceId = parent.raceId;
                profile.record.raceName = parent.raceName;
                profile.record.subraceId = parent.subraceId;
                profile.record.subraceName = parent.subraceName;
                for (const auto& [attrId, attr] : parent.attributes)
                    profile.attributeGrades[attrId] = attr.potentialGrade;
                profile.spiritualRootGrade = parent.spiritualRoot.grade;
                return profile;
            };
            // Prefer a real couple (the player's family first, then any
            // married pair here); fall back to a foundling generation.
            const core::Character* motherChar = nullptr;
            const core::Character* fatherChar = nullptr;
            std::string motherId;
            std::string fatherId;
            const auto eligibleAge = [](int age) { return age >= 18 && age <= 45; };
            if (town.id == state.currentTownId && !state.character.spouseId.empty() &&
                eligibleAge(state.character.age)) {
                for (const auto& npc : state.world.npcs) {
                    if (npc.persistentId != state.character.spouseId || !npc.alive ||
                        !eligibleAge(npc.character.age))
                        continue;
                    // Relationship-driven family life: a child is conceived only
                    // when the marriage bond is warm (favor or affinity).
                    const auto favorIt = state.npcFavor.find(npc.persistentId);
                    const int favor = favorIt == state.npcFavor.end() ? 0 : favorIt->second;
                    double affinity = 0.0;
                    for (const auto& relationship : npc.character.society.relationships)
                        if (relationship.otherCharacterId == "player")
                            affinity = std::max(affinity, relationship.affinity);
                    if (favor < 20 && affinity < 20.0) break;
                    motherChar = &npc.character;
                    motherId = npc.persistentId;
                    fatherChar = &state.character;
                    fatherId = "player";
                    break;
                }
            }
            if (motherChar == nullptr) {
                for (const auto& npc : state.world.npcs) {
                    if (!npc.alive || npc.settlementId != town.id ||
                        npc.spouseId.empty() || npc.spouseId == "player" ||
                        !eligibleAge(npc.character.age))
                        continue;
                    const auto partner = std::find_if(state.world.npcs.begin(),
                        state.world.npcs.end(), [&npc](const core::Npc& entry) {
                            return entry.persistentId == npc.spouseId;
                        });
                    if (partner == state.world.npcs.end() || !partner->alive ||
                        !eligibleAge(partner->character.age))
                        continue;
                    motherChar = &npc.character;
                    motherId = npc.persistentId;
                    fatherChar = &partner->character;
                    fatherId = partner->persistentId;
                    break;
                }
            }
            core::Character child;
            const unsigned seed = static_cast<unsigned>(
                day * 100 + static_cast<long long>(townIndex) * 7 + 3);
            if (motherChar != nullptr && fatherChar != nullptr) {
                child = generator.generateFromParents(profileOf(*motherChar),
                    profileOf(*fatherChar), data_.backgrounds().front().id,
                    static_cast<int>(seed));
                child.familyId = motherChar->familyId.empty()
                    ? fatherChar->familyId : motherChar->familyId;
            } else {
                child = generator.generate("human", "common_human",
                    data_.backgrounds().front().id, seed);
            }
            child.age = 0;
            child.lifeStage = "child";
            core::Npc newborn;
            newborn.persistentId = "born_" + town.id + "_" + std::to_string(day);
            newborn.motherId = motherId;
            newborn.fatherId = fatherId;
            if (fatherId == "player")
                state.character.childIds.push_back(newborn.persistentId);
            newborn.character = std::move(child);
            newborn.settlementId = town.id;
            newborn.occupation = "Child";
            std::string inheritedHome;
            for (const auto& npc : state.world.npcs) {
                if (!motherId.empty() && npc.persistentId == motherId)
                    inheritedHome = npc.homeId;
                else if (inheritedHome.empty() && !fatherId.empty() && fatherId != "player" &&
                         npc.persistentId == fatherId)
                    inheritedHome = npc.homeId;
            }
            newborn.homeId = inheritedHome.empty()
                ? (town.npcs.empty() ? std::string{} : town.npcs.front().homeId)
                : inheritedHome;
            newborn.currentLocationId = newborn.homeId;
            newborn.lifeStage = "child";
            const std::string childName = newborn.character.name;
            {
                // Drive inheritance (Phase M): children usually take a
                // parent's drive, sometimes mutating to a fresh roll.
                auto birthRng = rngFor(day, town.id + "|drive", 97);
                std::string inherited;
                for (const auto& npc : state.world.npcs) {
                    if (!motherId.empty() && npc.persistentId == motherId &&
                        !npc.drive.empty())
                        inherited = npc.drive;
                    else if (!fatherId.empty() && fatherId != "player" &&
                             npc.persistentId == fatherId && inherited.empty() &&
                             !npc.drive.empty())
                        inherited = npc.drive;
                }
                newborn.drive = (inherited.empty() ||
                        std::bernoulli_distribution(0.25)(birthRng))
                    ? NpcMindEngine::deriveDrive("Child", 0, "", true)
                    : inherited;
            }
            state.world.npcs.push_back(std::move(newborn));
            if (town.id == state.currentTownId)
                messages.push_back("A child, " + childName + ", is born in " + town.name + ".");
        }
    }

    for (const auto& town : data_.towns()) {
        auto& pulse = state.townPulse[town.id];
        pulse.weatherKind = weatherFor(day, town.id);
        pulse.completedGuardShifts = 0;
        const bool currentTown = town.id == state.currentTownId;

        // Expire yesterday's event before rolling a new one.
        if (!pulse.activeEventKind.empty() && day > pulse.eventExpiresDay) {
            if (currentTown)
                messages.push_back(town.name + ": the " +
                    std::string(eventLabel(pulse.activeEventKind)) + " has passed.");
            pulse.activeEventKind.clear();
            pulse.activeEventMessage.clear();
            pulse.eventSeverity = 0;
            pulse.eventExpiresDay = 0;
        }

        // Calendar festivals by town, then the weekly market day.
        {
            const long long dayOfYear = ((day % 360) + 360) % 360;
            const char* festivalName = nullptr;
            long long festivalEnd = day;
            if (town.id == "green_river_town" && dayOfYear >= 270 && dayOfYear <= 278) {
                festivalName = "Harvest Festival";
                festivalEnd = day + (278 - dayOfYear);
            } else if (town.id == "cloudstep_market" && dayOfYear >= 40 && dayOfYear <= 47) {
                festivalName = "Lantern Festival";
                festivalEnd = day + (47 - dayOfYear);
            } else if (town.id == "azure_cloud_city" && dayOfYear >= 180 && dayOfYear <= 187) {
                festivalName = "Founding Day";
                festivalEnd = day + (187 - dayOfYear);
            }
            if (festivalName && pulse.activeEventKind.empty()) {
                pulse.activeEventKind = "festival";
                pulse.eventSeverity = 2;
                pulse.eventExpiresDay = festivalEnd;
                boostEventJobs(pulse, "festival", pulse.eventSeverity,
                    townBalance.pulseEventJobPayMultiplier);
                pulse.activeEventMessage = town.name + ": the " + festivalName +
                    " fills the streets with stalls and music.";
                if (currentTown) messages.push_back(pulse.activeEventMessage);
            }
            if (day % 7 == 0) {
                auto& stock = state.townStock[town.id];
                for (const auto& building : town.buildings) {
                    const auto stocked = TownEngine::stockedItemIds(
                        state, town.id, building);
                    for (const auto& itemId : stocked) {
                        int& quantity = stock[stockKey(building.id, itemId)];
                        quantity = std::min(townBalance.restockQuantity * 3, quantity + 1);
                    }
                }
                if (currentTown)
                    messages.push_back(town.name + ": weekly market day brings extra stalls.");
            }
        }

        // Keeper NPCs produce stock for their own shelves on some days.
        for (const auto& building : town.buildings) {
            const auto stocked = TownEngine::stockedItemIds(state, town.id, building);
            if (stocked.empty() || building.npcId.empty()) continue;
            std::string keeperId = building.npcId;
            if (const auto overrideIt =
                    state.serviceKeeperOverrides.find(town.id + ":" + building.id);
                overrideIt != state.serviceKeeperOverrides.end())
                keeperId = overrideIt->second;
            const auto keeper = std::find_if(state.world.npcs.begin(), state.world.npcs.end(),
                [&keeperId](const core::Npc& npc) {
                    return npc.persistentId == keeperId;
                });
            if (keeper == state.world.npcs.end() || !keeper->alive ||
                keeper->character.needs.limitingFatigue() <= 20.0)
                continue;
            auto productionRng = rngFor(day, building.id, 9);
            bool lowStock = false;
            for (const auto& itemId : stocked) {
                const auto stockIt = state.townStock[town.id].find(
                    stockKey(building.id, itemId));
                if (stockIt == state.townStock[town.id].end() || stockIt->second <= 0)
                    lowStock = true;
            }
            if (!std::bernoulli_distribution(lowStock ? 0.6 : 0.35)(productionRng))
                continue;
            auto& stock = state.townStock[town.id];
            for (const auto& itemId : stocked) {
                int& quantity = stock[stockKey(building.id, itemId)];
                quantity = std::min(townBalance.restockQuantity * 3, quantity + 1);
            }
        }

        // Daily sales quietly draw down shelves (festival days are an
        // exception: crowds buy, but caravans also arrive, so stock holds).
        if (pulse.activeEventKind != "festival") {
            const double saleChance = std::clamp(
                static_cast<double>(std::max(0, town.population)) / 25000.0 *
                    townBalance.pulseStockSaleChanceAt25kPopulation,
                0.0, 1.0);
            auto& stock = state.townStock[town.id];
            std::vector<std::string> soldOut;
            for (const auto& building : town.buildings) {
                const auto stocked = TownEngine::stockedItemIds(
                    state, town.id, building);
                for (const auto& itemId : stocked) {
                    const std::string key = stockKey(building.id, itemId);
                    const auto entry = stock.find(key);
                    if (entry == stock.end() || entry->second <= 0) continue;
                    auto rng = rngFor(day, town.id + ":" + key, 7);
                    if (!std::bernoulli_distribution(saleChance)(rng)) continue;
                    if (--entry->second == 0) {
                        const auto item = items_.items().find(itemId);
                        soldOut.push_back(item == items_.items().end() ? itemId : item->second.name);
                    }
                }
            }
            if (currentTown && !soldOut.empty())
                messages.push_back(town.name + " rumor: " + joinNames(soldOut, 3) +
                    " sold out today.");
        }

        // An ongoing epidemic keeps wearing townsfolk down.
        if (pulse.activeEventKind == "epidemic")
            drainForEpidemic(state, town, day, pulse.eventSeverity);

        // Rotate the civic board on its own cadence.
        if (pulse.postedJobIds.empty() ||
            day - pulse.jobsPostedDay >= townBalance.pulseJobBoardDays) {
            auto rng = rngFor(day, town.id, 1);
            pulse.postedJobIds = shuffledSample(
                rng, town.jobBoardActivityIds,
                static_cast<std::size_t>(std::max(0, townBalance.pulseJobBoardSize)));
            pulse.jobPayMultipliers.clear();
            std::uniform_real_distribution<double> pay(
                townBalance.pulseJobPayMultiplierMinimum,
                townBalance.pulseJobPayMultiplierMaximum);
            for (const auto& jobId : pulse.postedJobIds)
                pulse.jobPayMultipliers[jobId] = pay(rng);
            pulse.jobsPostedDay = day;
            if (!pulse.activeEventKind.empty())
                boostEventJobs(pulse, pulse.activeEventKind, pulse.eventSeverity,
                    townBalance.pulseEventJobPayMultiplier);
            if (currentTown)
                messages.push_back(town.name + " job board: new civic postings are up.");
        }

        // Roll a new town event when none is active.
        if (pulse.activeEventKind.empty()) {
            auto rng = rngFor(day, town.id, 3);
            if (std::bernoulli_distribution(
                    std::clamp(townBalance.pulseEventChancePerTownPerDay, 0.0, 1.0))(rng)) {
                static const std::vector<std::string> kinds{
                    "shortage", "bandits", "merchant", "beast", "epidemic", "festival"};
                // Causal weights: low shelves invite shortages, guard shifts
                // deter bandits, and worn-down townsfolk invite sickness.
                double stockRatio = 1.0;
                {
                    double total = 0.0;
                    int entries = 0;
                    for (const auto& [key, quantity] : state.townStock[town.id]) {
                        (void)key;
                        total += static_cast<double>(quantity) /
                            std::max(1, townBalance.restockQuantity);
                        ++entries;
                    }
                    if (entries > 0) stockRatio = total / entries;
                }
                double fatigueTotal = 0.0;
                int fatigueCount = 0;
                for (const auto& npc : state.world.npcs) {
                    if (!npc.alive || npc.settlementId != town.id) continue;
                    fatigueTotal += npc.character.needs.limitingFatigue();
                    ++fatigueCount;
                }
                const double fatigueAvg = fatigueCount > 0
                    ? fatigueTotal / fatigueCount : 80.0;
                std::vector<double> weights(kinds.size(), 1.0);
                for (std::size_t i = 0; i < kinds.size(); ++i) {
                    if (kinds[i] == "shortage")
                        weights[i] = stockRatio < 0.5 ? 2.5 : stockRatio < 0.8 ? 1.5 : 0.7;
                    else if (kinds[i] == "bandits")
                        weights[i] = std::clamp(
                            1.0 - 0.15 * pulse.completedGuardShifts, 0.3, 1.5) *
                            (town.securityLevel == "militia" ? 1.3 : 1.0);
                    else if (kinds[i] == "epidemic")
                        weights[i] = fatigueAvg < 40.0 ? 1.8 : fatigueAvg > 80.0 ? 0.5 : 1.0;
                }
                double weightTotal = 0.0;
                for (double weight : weights) weightTotal += weight;
                double rollPick = std::uniform_real_distribution<double>(0.0, weightTotal)(rng);
                std::size_t pickedIndex = kinds.size() - 1;
                for (std::size_t i = 0; i < kinds.size(); ++i) {
                    rollPick -= weights[i];
                    if (rollPick <= 0.0) { pickedIndex = i; break; }
                }
                std::uniform_int_distribution<int> pickSeverity(1, 3);
                pulse.activeEventKind = kinds[pickedIndex];
                pulse.eventSeverity = pickSeverity(rng);
                pulse.eventExpiresDay = day + townBalance.pulseEventDurationDays;
                boostEventJobs(pulse, pulse.activeEventKind, pulse.eventSeverity,
                    townBalance.pulseEventJobPayMultiplier);

                const std::string& kind = pulse.activeEventKind;
                if (kind == "merchant") {
                    auto& stock = state.townStock[town.id];
                    for (const auto& building : town.buildings) {
                        const auto stocked = TownEngine::stockedItemIds(
                            state, town.id, building);
                        for (const auto& itemId : stocked)
                            stock[stockKey(building.id, itemId)] += 1;
                    }
                    pulse.activeEventMessage = town.name +
                        ": a traveling merchant caravan arrived with fresh stock.";
                } else if (kind == "epidemic") {
                    const int affected = drainForEpidemic(state, town, day, pulse.eventSeverity);
                    pulse.activeEventMessage = town.name +
                        ": a sickness is spreading; " + std::to_string(affected) +
                        " townsfolk are worn down.";
                } else if (kind == "shortage") {
                    pulse.activeEventMessage = town.name +
                        ": supply carts are overdue and shelves are thinning.";
                } else if (kind == "bandits") {
                    pulse.activeEventMessage = town.name +
                        ": bandits were seen on the roads. Guard work pays well.";
                } else if (kind == "beast") {
                    pulse.activeEventMessage = town.name +
                        ": a wild beast was sighted outside the walls.";
                } else {
                    pulse.activeEventMessage = town.name +
                        ": market festival crowds fill the streets.";
                }
                if (currentTown) messages.push_back(pulse.activeEventMessage);
            }
        }
        pulse.completedGuardShifts = 0;
    }

    // Organization task boards rotate on the same cadence as job boards.
    if (state.organizationTaskPostings.empty() ||
        day - state.organizationTasksPostedDay >= townBalance.pulseJobBoardDays) {
        state.organizationTaskPostings.clear();
        for (const auto& organization : data_.organizations()) {
            if (organization.tasks.empty()) continue;
            std::vector<std::string> taskIds;
            for (const auto& task : organization.tasks) taskIds.push_back(task.id);
            auto rng = rngFor(day, organization.id, 21);
            state.organizationTaskPostings[organization.id] = shuffledSample(
                rng, taskIds,
                static_cast<std::size_t>(std::max(0, townBalance.pulseOrganizationTaskBoardSize)));
        }
        state.organizationTasksPostedDay = day;
    }

    return messages;
}

void TownPulseEngine::applyEventStockEffects(core::GameState& state) const {
    const long long day = state.world.day;
    for (const auto& town : data_.towns()) {
        const auto found = state.townPulse.find(town.id);
        if (found == state.townPulse.end()) continue;
        const auto& pulse = found->second;
        if (pulse.activeEventKind != "shortage" || day > pulse.eventExpiresDay) continue;
        const int cap = static_cast<int>(std::floor(
            std::max(0, balance_.town.restockQuantity) *
                std::clamp(1.0 - 0.25 * std::max(0, pulse.eventSeverity), 0.0, 1.0)));
        auto& stock = state.townStock[town.id];
        for (auto& [key, quantity] : stock) {
            (void)key;
            quantity = std::min(quantity, cap);
        }
    }
}

} // namespace terra::systems
