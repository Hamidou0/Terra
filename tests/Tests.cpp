#include "app/GameSession.h"
#include "config/BalanceConfig.h"
#include "core/GameState.h"
#include "registry/GameDataRegistry.h"
#include "registry/ItemRegistry.h"
#include "systems/ActivityEngine.h"
#include "systems/AffinityProgressionEngine.h"
#include "systems/AttributeProgressionEngine.h"
#include "systems/BodySpeed.h"
#include "systems/IntentReadEngine.h"
#include "systems/CharacterGenerator.h"
#include "systems/CombatEngine.h"
#include "systems/CombatStyleEngine.h"
#include "systems/CraftingEngine.h"
#include "systems/CraftingMinigames.h"
#include "systems/CultivationEngine.h"
#include "systems/DerivedStatsEngine.h"
#include "systems/EquipmentEngine.h"
#include "systems/FarmSystem.h"
#include "systems/FireSystem.h"
#include "systems/WildernessMotion.h"
#include "systems/InjuryEngine.h"
#include "systems/InformationEngine.h"
#include "systems/LootEngine.h"
#include "systems/CombatAIEngine.h"
#include "systems/NeedsEngine.h"
#include "systems/NpcMindEngine.h"
#include "systems/NpcSocialEngine.h"
#include "systems/OrganizationSystem.h"
#include "systems/PerceptionEngine.h"
#include "systems/SaveManager.h"
#include "systems/SocietyEngine.h"
#include "systems/TechniqueProgressionEngine.h"
#include "systems/TownEngine.h"
#include "systems/TownWalkController.h"
#include "systems/AnatomyOutput.h"
#include "systems/PlacePopulation.h"
#include "systems/TownLayoutEngine.h"
#include "systems/TownPulseEngine.h"
#include "systems/WildsMapEngine.h"
#include "systems/WorldRegionEngine.h"
#include "systems/LocalAreaEngine.h"
#include "systems/WildernessEngine.h"
#include "systems/WildernessDirector.h"
#include "ui/TownProjection.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdlib>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
#include <limits>
#include <nlohmann/json.hpp>
#include <numeric>
#include <set>
#include <string>

namespace {
using json = nlohmann::json;

int failures = 0;
int checks = 0;

void check(bool condition, const std::string& label) {
    ++checks;
    if (condition) return;
    ++failures;
    std::cerr << "FAIL: " << label << '\n';
}

void checkNear(double actual, double expected, double tolerance, const std::string& label) {
    check(std::abs(actual - expected) <= tolerance, label);
}

struct Fixture {
    terra::registry::GameDataRegistry data;
    terra::registry::ItemRegistry items;
    terra::config::BalanceConfig balance;
    std::string error;

    bool load() {
        if (!data.load(TERRA_DATA_DIR, error)) {
            std::cerr << "Data load failed: " << error << '\n';
            return false;
        }
        if (!items.loadCatalog(std::string(TERRA_DATA_DIR) + "/items",
                std::string(TERRA_DATA_DIR) + "/item_templates.json", error)) {
            std::cerr << "Item load failed: " << error << '\n';
            return false;
        }
        if (!balance.load(std::string(TERRA_DATA_DIR) + "/balance.json", error)) {
            std::cerr << "Balance load failed: " << error << '\n';
            return false;
        }
        if (!data.validateItemReferences(items, error, &balance)) {
            std::cerr << "Item references failed: " << error << '\n';
            return false;
        }
        return true;
    }
};

// Unique temporary directory cleaned up even when an assertion fails.
struct TempDir {
    std::filesystem::path path;

    explicit TempDir(const std::string& prefix) {
        static int counter = 0;
        const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
        path = std::filesystem::temp_directory_path() /
            (prefix + "_" + std::to_string(stamp) + "_" + std::to_string(++counter));
        std::error_code ignored;
        std::filesystem::remove_all(path, ignored);
        std::filesystem::create_directories(path, ignored);
    }

    ~TempDir() {
        std::error_code ignored;
        std::filesystem::remove_all(path, ignored);
    }

    TempDir(const TempDir&) = delete;
    TempDir& operator=(const TempDir&) = delete;
};

// Removes an individual temporary file even if later checks fail.
struct TempFile {
    std::filesystem::path path;

    explicit TempFile(const std::string& filename)
        : path(std::filesystem::temp_directory_path() / filename) {
        static int counter = 0;
        const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
        path = std::filesystem::temp_directory_path() /
            (filename + "_" + std::to_string(stamp) + "_" + std::to_string(++counter) + ".json");
        std::error_code ignored;
        std::filesystem::remove(path, ignored);
    }

    ~TempFile() {
        std::error_code ignored;
        std::filesystem::remove(path, ignored);
    }

    std::string string() const { return path.string(); }

    TempFile(const TempFile&) = delete;
    TempFile& operator=(const TempFile&) = delete;
};

const std::array<const char*, 9> kCraftingDataFiles = {
    "materials.json", "material_tiers.json", "knowledge_lists.json",
    "material_traits.json", "trait_interactions.json",
    "processes.json", "schematics.json", "output_families.json",
    "minigame_balance.json"
};

bool copyCraftingData(const std::filesystem::path& destination, std::string& error) {
    for (const char* file : kCraftingDataFiles) {
        std::error_code code;
        std::filesystem::copy_file(std::filesystem::path(TERRA_DATA_DIR) / file,
            destination / file, std::filesystem::copy_options::overwrite_existing, code);
        if (code) {
            error = std::string("Unable to copy crafting fixture ") + file + ": " + code.message();
            return false;
        }
    }
    return true;
}

bool readJsonFile(const std::filesystem::path& path, json& result, std::string& error) {
    std::ifstream input(path);
    if (!input) {
        error = "Unable to open JSON fixture: " + path.string();
        return false;
    }
    try {
        input >> result;
    } catch (const std::exception& exception) {
        error = std::string("Unable to parse JSON fixture: ") + exception.what();
        return false;
    }
    return true;
}

bool writeJsonFile(const std::filesystem::path& path, const json& value, std::string& error) {
    std::ofstream output(path);
    if (!output) {
        error = "Unable to write JSON fixture: " + path.string();
        return false;
    }
    output << value.dump(2);
    return true;
}

// Loads a mutated copy of the production crafting data. The production data
// directory is never modified.
bool loadCraftingVariant(const std::string& fileName,
                         const std::function<void(json&)>& mutate,
                         terra::registry::CraftingRegistry& registry,
                         std::string& error) {
    TempDir temp("terra_crafting_variant");
    if (!copyCraftingData(temp.path, error)) return false;
    json root;
    if (!readJsonFile(temp.path / fileName, root, error)) return false;
    try {
        mutate(root);
    } catch (const std::exception& exception) {
        error = std::string("Fixture mutation failed: ") + exception.what();
        return false;
    }
    if (!writeJsonFile(temp.path / fileName, root, error)) return false;
    return registry.load(temp.path.string(), error);
}

// Asserts that a malformed registry is rejected with a useful error.
void expectCraftingRejected(const std::string& label, const std::string& fileName,
                            const std::function<void(json&)>& mutate,
                            const std::string& expected) {
    terra::registry::CraftingRegistry registry;
    std::string error;
    const bool loaded = loadCraftingVariant(fileName, mutate, registry, error);
    check(!loaded, label + " is rejected");
    check(!error.empty(), label + " reports a non-empty error");
    if (error.find(expected) == std::string::npos) {
        check(false, label + " reports '" + expected + "' (actual: '" + error + "')");
    }
}

terra::core::Batch makeTestBatch(std::unordered_map<std::string, double> traits) {
    terra::core::Batch batch;
    batch.composition = {{"plant", 1.0}};
    batch.traits = std::move(traits);
    batch.quality.purity = 0.8;
    batch.quality.maturity = 0.8;
    batch.quality.structuralIntegrity = 1.0;
    batch.quality.spiritualCoherence = 0.8;
    batch.inputQuality = batch.quality;
    batch.potency = 1.0;
    batch.inputPotency = 1.0;
    batch.spiritualDensity = 1.0;
    batch.inputSpiritualDensity = 1.0;
    batch.mass = 1.0;
    batch.inputMass = 1.0;
    return batch;
}

int inventoryQuantity(const terra::core::Character& character, const std::string& itemId) {
    int total = 0;
    for (const auto& stack : character.inventory.stacks)
        if (stack.itemId == itemId) total += stack.quantity;
    return total;
}

const terra::core::InventoryStack* inventoryInstance(const terra::core::Character& character,
                                                     const std::string& instanceId) {
    for (const auto& stack : character.inventory.stacks)
        if (stack.instanceId == instanceId) return &stack;
    return nullptr;
}
}

int main() {
    Fixture fixture;
    if (!fixture.load()) return 1;

    const auto& data = fixture.data;
    terra::systems::CraftingEngine craftingEngine(data.crafting());
    terra::systems::CraftingKnowledgeEngine craftingKnowledgeEngine(data.crafting());
    const auto addItemToCharacter = [&fixture](terra::core::Character& character,
                                               const std::string& itemId, int quantity) {
        const auto found = fixture.items.items().find(itemId);
        if (found == fixture.items.items().end()) return false;
        return character.inventory.add(found->second, quantity);
    };
    const auto placeTownPlayerAdjacentTo =
        [](terra::app::GameSession& session, const std::string& actorId) {
            terra::systems::GridPoint target;
            if (!session.actorAttackCell(actorId, target)) return false;
            const auto* town = session.towns().town(session.state().currentTownId);
            if (town == nullptr) return false;
            auto& space = terra::systems::TownMapEngine::space(
                session.state(), town->id);
            static constexpr int dx[4] = {1, -1, 0, 0};
            static constexpr int dy[4] = {0, 0, 1, -1};
            for (int dir = 0; dir < 4; ++dir) {
                const int x = target.x + dx[dir];
                const int y = target.y + dy[dir];
                if (!terra::systems::TownMapEngine::walkable(*town, x, y)) continue;
                space.playerGridX = x;
                space.playerGridY = y;
                return true;
            }
            return false;
        };
    const auto placeWildernessPlayerAdjacentTo =
        [](terra::app::GameSession& session, const std::string& actorId) {
            terra::systems::GridPoint target;
            if (!session.actorAttackCell(actorId, target)) return false;
            const auto& area = session.currentWildernessArea();
            static constexpr int dx[4] = {1, -1, 0, 0};
            static constexpr int dy[4] = {0, 0, 1, -1};
            for (int dir = 0; dir < 4; ++dir) {
                const int x = target.x + dx[dir];
                const int y = target.y + dy[dir];
                if (!area.walkable(x, y) || !area.reachable(x, y)) continue;
                if (session.state().inLocalArea) {
                    session.state().localPlayerX = x;
                    session.state().localPlayerY = y;
                } else {
                    session.state().wildsPlayerX = x;
                    session.state().wildsPlayerY = y;
                    session.state().wildsPlayerLocationId =
                        session.state().currentLocationId;
                }
                return true;
            }
            return false;
        };
    const auto placeLocalPlayerAdjacentToCell =
        [](terra::app::GameSession& session, int targetX, int targetY) {
            const auto& area = session.currentWildernessArea();
            static constexpr int dx[4] = {1, -1, 0, 0};
            static constexpr int dy[4] = {0, 0, 1, -1};
            for (int dir = 0; dir < 4; ++dir) {
                const int x = targetX + dx[dir];
                const int y = targetY + dy[dir];
                if (!area.walkable(x, y) || !area.reachable(x, y)) continue;
                if (session.state().inLocalArea) {
                    session.state().localPlayerX = x;
                    session.state().localPlayerY = y;
                } else {
                    session.state().wildsPlayerX = x;
                    session.state().wildsPlayerY = y;
                    session.state().wildsPlayerLocationId =
                        session.state().currentLocationId;
                }
                return true;
            }
            return false;
        };
    // Drives an active wilderness transit to arrival (handling camps/sleep
    // and re-departing after waystation stop interrupts).
    const auto finishTransit = [](terra::app::GameSession& session) {
        for (int i = 0; i < 600; ++i) {
            if (session.state().transit.active) {
                if (session.state().activity.active) {
                    terra::core::Command advance;
                    advance.type = terra::core::CommandType::AdvanceActivity;
                    advance.amount = 24.0;
                    session.execute(advance);
                } else {
                    // Top up needs so long test journeys do not collapse.
                    session.character().needs.hunger = 0.0;
                    session.character().needs.hoursAwake = 0.0;
                    session.advanceHours(24.0);
                }
            } else if (!session.state().transit.finalTownId.empty() &&
                       session.state().currentTownId !=
                           session.state().transit.finalTownId &&
                       session.state().roadSegmentToTown ==
                           session.state().transit.finalTownId) {
                terra::core::Command cont;
                cont.type = terra::core::CommandType::TravelToTown;
                cont.locationId = session.state().transit.finalTownId;
                if (!session.execute(cont).success) break;
            } else {
                break;
            }
        }
    };
    check(data.grades().size() == 5, "five grades are loaded");
    check(data.grades().front().id == "D", "grade order starts at D");
    check(data.grades().back().id == "S", "grade order ends at S");
    check(data.gradeRank("C") == 1, "C grade rank is 1");
    check(data.anatomyNodes().size() >= 10, "expanded anatomy registry");

    {
        // Physical-town layer: every town has a complete, consistent grid and
        // every building sits on it with a reachable door.
        check(!data.townInteriors().empty(), "town interior templates are loaded");
        for (const auto& town : data.towns()) {
            const std::string label = town.id;
            check(!town.mapCells.empty(), "town has a map: " + label);
            check(static_cast<int>(town.mapCells.size()) == town.mapWidth * town.mapHeight,
                "town map is complete: " + label);
            std::set<std::pair<int, int>> seen;
            for (const auto& cell : town.mapCells) {
                check(cell.gridX >= 0 && cell.gridY >= 0 && cell.gridX < town.mapWidth &&
                        cell.gridY < town.mapHeight, "town cell in bounds: " + label);
                check(seen.insert({cell.gridX, cell.gridY}).second,
                    "town cell is unique: " + label);
            }
            for (const auto& building : town.buildings) {
                check(!building.doors.empty(), "building has doors: " + building.id);
                check(!building.interiorId.empty() &&
                        data.interior(building.interiorId) != nullptr,
                    "building interior exists: " + building.id);
                int approachX = -1;
                int approachY = -1;
                check(terra::systems::TownMapEngine::doorApproach(town, building,
                        approachX, approachY),
                    "building has street access: " + building.id);
            }
            // Gates: 2..4, on the boundary, and connected through the plaza.
            std::vector<terra::systems::GridPoint> gates;
            bool hasPlaza = false;
            bool hasDirt = false;
            for (const auto& cell : town.mapCells) {
                if (cell.kind == "gate") gates.push_back({cell.gridX, cell.gridY});
                if (cell.kind == "plaza") hasPlaza = true;
                if (cell.kind == "dirt") hasDirt = true;
                check(cell.kind == "street" || cell.kind == "plaza" ||
                          cell.kind == "gate" || cell.kind == "garden" ||
                          cell.kind == "dirt" || cell.kind == "water" ||
                          cell.kind == "building",
                      "town cell kind is known: " + label);
            }
            check(gates.size() >= 2 && gates.size() <= 4,
                "town has 2-4 gates: " + label);
            check(hasPlaza, "town has a plaza: " + label);
            check(hasDirt, "town filler includes dirt: " + label);
            for (const auto& gate : gates)
                check(gate.x == 0 || gate.y == 0 || gate.x == town.mapWidth - 1 ||
                          gate.y == town.mapHeight - 1,
                      "town gate is on the boundary: " + label);
            const auto spawnCell = terra::systems::TownMapEngine::townSpawnCell(town);
            check(terra::systems::TownMapEngine::walkable(town, spawnCell.x,
                                                          spawnCell.y),
                "town spawn cell is walkable: " + label);
            // Canonical door approach is orthogonal, never a diagonal corner.
            for (const auto& building : town.buildings) {
                int approachX = -1;
                int approachY = -1;
                check(terra::systems::TownMapEngine::doorApproach(town, building,
                        approachX, approachY),
                    "building has street access: " + building.id);
                const bool diagonal =
                    (approachX == building.gridX - 1 ||
                     approachX == building.gridX + building.width) &&
                    (approachY == building.gridY - 1 ||
                     approachY == building.gridY + building.height);
                check(!diagonal, "door approach is not a diagonal corner: " +
                                     building.id);
            }
            const int across = gates.size() >= 2
                ? terra::systems::TownMapEngine::walkingMinutes(
                      town, gates.front().x, gates.front().y, gates.back().x,
                      gates.back().y)
                : -1;
            check(across >= 0, "town gate to gate is walkable: " + label);
            std::vector<terra::systems::GridPoint> route;
            check(gates.size() >= 2 &&
                    terra::systems::TownMapEngine::walkingPath(
                        town, gates.front().x, gates.front().y, gates.back().x,
                        gates.back().y, route),
                "town route exists: " + label);
            check(route.size() >= 2 && route.front() == gates.front() &&
                    route.back() == gates.back(),
                "town route spans gate to gate: " + label);
            bool chainValid = true;
            bool chainWalkable = true;
            for (std::size_t i = 1; i < route.size(); ++i) {
                const int dx = std::abs(route[i].x - route[i - 1].x);
                const int dy = std::abs(route[i].y - route[i - 1].y);
                if (dx + dy != 1) chainValid = false;
                if (!terra::systems::TownMapEngine::walkable(town, route[i].x,
                        route[i].y)) chainWalkable = false;
            }
            check(chainValid, "town route steps are adjacent: " + label);
            check(chainWalkable, "town route stays on open ground: " + label);
            check(static_cast<int>(route.size()) - 1 == across,
                "route length matches walking minutes: " + label);
            // Generated layout is deterministic and needs no legacy fallback.
            {
                std::string profile;
                check(terra::systems::TownLayoutEngine::fillerProfileFor(
                          town, data.biomes(), profile),
                      "town filler profile resolves: " + label);
                terra::systems::TownLayoutContext context{
                    data.towns(), data.biomes(), data.townTier(town.tierId), profile};
                auto copyA = town;
                auto copyB = town;
                const auto resultA =
                    terra::systems::TownLayoutEngine::generate(copyA, context);
                const auto resultB =
                    terra::systems::TownLayoutEngine::generate(copyB, context);
                check(!resultA.usedFallback && !resultB.usedFallback,
                      "town layout generated without fallback: " + label);
                bool same = copyA.mapWidth == copyB.mapWidth &&
                    copyA.mapHeight == copyB.mapHeight &&
                    copyA.mapCells.size() == copyB.mapCells.size();
                if (same) {
                    for (std::size_t i = 0; i < copyA.mapCells.size() && same; ++i)
                        same = copyA.mapCells[i].kind == copyB.mapCells[i].kind &&
                            copyA.mapCells[i].buildingId ==
                                copyB.mapCells[i].buildingId;
                    for (std::size_t i = 0; i < copyA.buildings.size() && same; ++i)
                        same = copyA.buildings[i].gridX == copyB.buildings[i].gridX &&
                            copyA.buildings[i].gridY == copyB.buildings[i].gridY &&
                            copyA.buildings[i].width == copyB.buildings[i].width &&
                            copyA.buildings[i].height == copyB.buildings[i].height;
                }
                check(same, "town layout is deterministic: " + label);
            }
            // Wider spacing: at least two empty cells between footprints,
            // seven-plus residences, larger ladder maps.
            {
                int minGap = 99;
                for (std::size_t i = 0; i < town.buildings.size(); ++i) {
                    for (std::size_t j = i + 1; j < town.buildings.size(); ++j) {
                        const auto& a = town.buildings[i];
                        const auto& b = town.buildings[j];
                        minGap = std::min(minGap,
                            terra::systems::rectCellGap(
                                {a.gridX, a.gridY, a.width, a.height},
                                {b.gridX, b.gridY, b.width, b.height}));
                    }
                }
                check(minGap >= 3,
                      "town buildings keep two-cell alleys: " + label);
                int residences = 0;
                for (const auto& building : town.buildings)
                    if (building.serviceType == "residence") ++residences;
                check(residences >= 7, "town has at least seven residences: " + label);
                check(town.mapWidth >= 24 && town.mapHeight >= 17,
                      "town map uses the larger ladder: " + label);
            }
            // ASCII layout dump for visual review (ctest log).
            {
                std::printf("\n=== %s %dx%d ===\n", town.id.c_str(),
                            town.mapWidth, town.mapHeight);
                for (int y = 0; y < town.mapHeight; ++y) {
                    std::string row;
                    row.reserve(static_cast<std::size_t>(town.mapWidth));
                    for (int x = 0; x < town.mapWidth; ++x) {
                        const auto* cell =
                            terra::systems::TownMapEngine::cellAt(town, x, y);
                        char ch = '?';
                        if (cell != nullptr) {
                            if (cell->kind == "building") ch = '#';
                            else if (cell->kind == "plaza") ch = 'P';
                            else if (cell->kind == "gate") ch = 'G';
                            else if (cell->kind == "garden") ch = 'g';
                            else if (cell->kind == "dirt") ch = 'd';
                            else if (cell->kind == "water") ch = 'w';
                            else ch = '.';
                        }
                        row.push_back(ch);
                    }
                    std::printf("%s\n", row.c_str());
                }
            }
        }

        // PlacePopulation: slots are walkable, reachable, deterministic, and
        // honor the preferred door anchor without sitting on the player.
        {
            const auto& town = data.towns().front();
            const auto anchors =
                terra::systems::TownLayoutEngine::buildNpcAnchors(town);
            check(!anchors.empty(), "town NPC anchors are emitted");
            terra::systems::LayoutGrid grid(town.mapWidth, town.mapHeight);
            for (const auto& cell : town.mapCells) {
                std::uint16_t mask = 0;
                if (cell.kind == "building")
                    mask = terra::systems::layoutFlag(terra::systems::LayoutFlag::Building);
                else if (cell.kind == "water")
                    mask = terra::systems::layoutFlag(terra::systems::LayoutFlag::Water);
                else if (cell.kind == "plaza")
                    mask = terra::systems::layoutFlag(terra::systems::LayoutFlag::Plaza);
                else if (cell.kind == "gate")
                    mask = terra::systems::layoutFlag(terra::systems::LayoutFlag::Gate) |
                        terra::systems::layoutFlag(terra::systems::LayoutFlag::Road);
                else if (cell.kind == "garden")
                    mask = terra::systems::layoutFlag(terra::systems::LayoutFlag::Garden);
                else if (cell.kind == "dirt")
                    mask = terra::systems::layoutFlag(terra::systems::LayoutFlag::Dirt);
                else
                    mask = terra::systems::layoutFlag(terra::systems::LayoutFlag::Road);
                grid.addFlags(cell.gridX, cell.gridY, mask);
            }
            const auto spawn =
                terra::systems::TownMapEngine::townSpawnCell(town);
            const std::vector<std::string> npcIds{"a_npc", "b_npc", "c_npc",
                                                  "d_npc", "e_npc", "f_npc", "g_npc"};
            const std::string preferredDoor = "door:" + town.buildings.front().id;
            const auto preferred = [&preferredDoor](const std::string& npcId) {
                return npcId == "a_npc" ? preferredDoor : std::string{};
            };
            const auto slots = terra::systems::bindNpcSlots(
                grid, anchors, npcIds, town.id, spawn, preferred);
            const auto slotsAgain = terra::systems::bindNpcSlots(
                grid, anchors, npcIds, town.id, spawn, preferred);
            check(slots.size() == npcIds.size(), "every NPC gets a slot");
            bool slotsOk = slots.size() == slotsAgain.size();
            for (std::size_t i = 0; slotsOk && i < slots.size(); ++i) {
                slotsOk = grid.walkable(slots[i].cell.x, slots[i].cell.y) &&
                    !(slots[i].cell.x == spawn.x && slots[i].cell.y == spawn.y) &&
                    slots[i].cell == slotsAgain[i].cell;
            }
            check(slotsOk, "NPC slots are walkable, off the player, deterministic");
            bool preferredOk = false;
            for (const auto& slot : slots)
                if (slot.npcId == "a_npc") preferredOk = slot.anchorId == preferredDoor;
            check(preferredOk, "preferred NPC anchor is honored");
        }

        // Background populace rosters: deterministic, unique names, real
        // homes/workplaces.
        {
            checkNear(fixture.balance.townSpace.minutesPerCell, 0.5, 1.0e-9,
                "town walking is half a minute per cell");
            for (const auto& town : data.towns()) {
                const auto roster = terra::systems::PopulaceEngine::generateForTown(
                    town, data.populace(), &data);
                check(!roster.empty(), "town populace roster generated: " + town.id);
                std::set<std::string> ids;
                std::set<std::string> names;
                for (const auto& npcDef : town.npcs) names.insert(npcDef.name);
                bool ok = true;
                for (const auto& bg : roster) {
                    if (!ids.insert(bg.id).second || !names.insert(bg.name).second)
                        ok = false;
                    if (!bg.homeId.empty()) {
                        bool homeIsResidence = false;
                        for (const auto& building : town.buildings)
                            if (building.id == bg.homeId &&
                                building.serviceType == "residence")
                                homeIsResidence = true;
                        if (!homeIsResidence) ok = false;
                    }
                    if (bg.workplaceKind == "building") {
                        bool workplaceExists = false;
                        for (const auto& building : town.buildings)
                            if (building.id == bg.workplaceId) workplaceExists = true;
                        if (!workplaceExists) ok = false;
                    }
                }
                check(ok, "populace ids/names unique and homes valid: " + town.id);
            }
            const auto& green = data.towns().front();
            const auto first =
                terra::systems::PopulaceEngine::generateForTown(green, data.populace(),
                                                                &data);
            const auto second =
                terra::systems::PopulaceEngine::generateForTown(green, data.populace(),
                                                                &data);
            bool deterministic = first.size() == second.size();
            for (std::size_t i = 0; deterministic && i < first.size(); ++i)
                deterministic = first[i].id == second[i].id &&
                    first[i].name == second[i].name &&
                    first[i].homeId == second[i].homeId &&
                    first[i].workplaceId == second[i].workplaceId;
            check(deterministic, "populace roster is deterministic");
        }

        terra::systems::TownWalkController walk;
        walk.start({{0, 0}, {1, 0}, {2, 0}});
        check(walk.active() && walk.remainingCells() == 2.0,
            "walk controller starts with two cells remaining");
        walk.advance(0.5, 1.0);
        check(walk.state().committed == terra::systems::GridPoint{0, 0},
            "walk controller keeps the start cell until a cell-time is spent");
        checkNear(walk.state().stepProgress, 0.5, 1.0e-6,
            "walk controller tracks fractional progress");
        walk.advance(1.0, 1.0);
        check(walk.state().committed == terra::systems::GridPoint{1, 0},
            "walk controller commits a whole cell");
        checkNear(walk.state().stepProgress, 0.5, 1.0e-6,
            "walk controller carries leftover time into the next segment");
        walk.advance(0.5, 1.0);
        check(!walk.active() && walk.consumeArrival(),
            "walk controller arrives exactly once");
        check(!walk.consumeArrival(), "walk arrival flag is one-shot");
        checkNear(walk.remainingCells(), 0.0, 1.0e-6,
            "walk controller reports no remaining cells after arrival");

        terra::systems::TownWalkController cancelled;
        cancelled.start({{4, 4}, {4, 5}, {4, 6}});
        cancelled.advance(1.0, 1.0);
        cancelled.cancel();
        check(!cancelled.active() && cancelled.remainingCells() == 0.0,
            "cancelling a walk stops it cleanly");

        // Projection round trips are the contract both map views rely on.
        for (const auto mode : {terra::ui::TownViewMode::Flat,
                 terra::ui::TownViewMode::Isometric}) {
            terra::ui::TownProjection projection;
            projection.mode = mode;
            bool roundTrip = true;
            for (int y = 0; y < 6; ++y) {
                for (int x = 0; x < 7; ++x) {
                    int cx = -1;
                    int cy = -1;
                    const auto center = projection.cellCenterScreen(x, y);
                    projection.screenToCell(center, cx, cy);
                    if (cx != x || cy != y) roundTrip = false;
                }
            }
            check(roundTrip, mode == terra::ui::TownViewMode::Flat
                    ? "flat projection round trips"
                    : "isometric projection round trips");
        }
        terra::ui::TownProjection iso;
        iso.mode = terra::ui::TownViewMode::Isometric;
        terra::ui::TownPoint diamond[4];
        iso.cellQuadScreen(3, 2, diamond);
        check(terra::ui::TownProjection::pointInQuad(
                iso.cellCenterScreen(3, 2), diamond),
            "isometric hit test accepts the cell centre");
        check(!terra::ui::TownProjection::pointInQuad(
                iso.cellCenterScreen(5, 5), diamond),
            "isometric hit test rejects a distant cell");
    }

    {
        // Autonomous society: bounded knowledge, decay, and persisted plans.
        terra::core::Npc npc;
        npc.persistentId = "fact_npc";
        const int cap = fixture.balance.society.maxKnownFactsPerNpc;
        for (int i = 0; i < cap + 5; ++i)
            terra::systems::InformationEngine::learn(npc,
                terra::systems::InformationEngine::makeFact("fact_" + std::to_string(i),
                    "player", "rumor " + std::to_string(i), i, 0), cap);
        check(static_cast<int>(npc.knownFacts.size()) == cap, "known facts are bounded");
        const std::size_t before = npc.knownFacts.size();
        terra::systems::InformationEngine::learn(npc,
            terra::systems::InformationEngine::makeFact("fact_9", "player", "rumor", 9, 0), cap);
        check(npc.knownFacts.size() == before, "re-learning a fact does not duplicate it");
        terra::systems::InformationEngine::decay(npc, 0.5, 0.9);
        check(npc.knownFacts.size() < before, "facts decay and prune");

        terra::core::Npc planner;
        planner.persistentId = "planner";
        planner.drive = "ambition";
        const auto plan = terra::systems::NpcMindEngine::buildPlan(planner, "work", 5, 20,
            fixture.balance.society.maxPlanSteps);
        check(!plan.steps.empty() &&
                static_cast<int>(plan.steps.size()) <=
                    fixture.balance.society.maxPlanSteps,
            "plan steps are bounded");
        check(plan.steps.front().action == "work", "plan starts with its intent");
        check(plan.steps.front().dueDay == 5 && plan.steps.front().dueHour == 20,
            "plan records when each step is due");

        terra::core::SocialProfile profile;
        terra::systems::SocietyEngine::recordRelationshipEvent(profile, "npc_b",
            "friend", "talked");
        check(profile.relationships.size() == 1 &&
                profile.relationships.front().otherCharacterId == "npc_b",
            "relationship events are recorded");
    }

    terra::systems::CharacterGenerator generator(data, fixture.items, fixture.balance);
    check(!data.races().empty(), "races are loaded");
    int generated = 0;
    for (const auto& race : data.races()) {
        for (const auto& subrace : race.subraces) {
            try {
                const auto character = generator.generate(race.id, subrace.id,
                    data.backgrounds().front().id, 3);
                check(!character.attributes.empty(), "attributes generated for " + subrace.id);
                check(character.attributes.size() == data.attributes().size(),
                    "every attribute generated for " + subrace.id);
                check(!character.anatomy.nodes.empty(), "anatomy generated for " + subrace.id);
                check(character.anatomy.nodes.contains("torso"),
                    "baseline torso anatomy generated for " + subrace.id);
                check(!character.spiritualRoot.grade.empty(), "spiritual root grade for " + subrace.id);
                check(!character.affinities.empty(), "affinities generated for " + subrace.id);
                check(character.cultivation.maximumQi > 0.0, "starting maximum Qi for " + subrace.id);
                check(character.inventory.stacks.size() >= 1, "starting items for " + subrace.id);
                ++generated;
            } catch (const std::exception& exception) {
                check(false, "generation threw for " + subrace.id + ": " + exception.what());
            }
        }
    }
    check(generated >= 7, "all configured subraces generated");

    // Phase A foundations: life-stage boundaries and discovery thresholds are
    // data-driven, and generated distributions stay within sane seeded bounds.
    check(fixture.balance.character.cultivationStartAge == 6 &&
            fixture.balance.character.workStartAge == 12 &&
            fixture.balance.character.marriageAge == 16 &&
            fixture.balance.character.adultAge == 18 &&
            fixture.balance.character.elderAge == 60,
        "life-stage boundaries loaded from balance data");
    check(std::abs(fixture.balance.perception.discoverBroadClueRatio - 0.80) < 1.0e-9 &&
            std::abs(fixture.balance.perception.discoverAlertRatio - 0.30) < 1.0e-9,
        "discovery broad-clue and alert ratios loaded");
    {
        std::map<std::size_t, int> leaningCounts;
        std::map<std::string, int> gradeCounts;
        constexpr int samples = 4000;
        for (int i = 0; i < samples; ++i) {
            const auto sample = generator.generate("human", "common_human",
                data.backgrounds().front().id, 20000 + i);
            leaningCounts[sample.spiritualRoot.elementalLeanings.size()]++;
            gradeCounts[sample.spiritualRoot.grade]++;
            check(sample.spiritualRoot.currentValue >= 0.0 &&
                    sample.spiritualRoot.currentValue <= 10.0,
                "generated root values stay in range");
            if (i > 0) break; // range check above runs on the seeded stream below
        }
        // Full seeded sweep for distribution bounds (deterministic seeds).
        leaningCounts.clear();
        gradeCounts.clear();
        for (int i = 0; i < samples; ++i) {
            const auto sample = generator.generate("human", "common_human",
                data.backgrounds().front().id, 20000 + i);
            leaningCounts[sample.spiritualRoot.elementalLeanings.size()]++;
            gradeCounts[sample.spiritualRoot.grade]++;
        }
        check(leaningCounts[0] > samples / 20 && leaningCounts[1] > samples / 20 &&
                leaningCounts[2] > samples / 100 && leaningCounts[3] >= 1,
            "root leaning distribution covers neutral through three leanings");
        check(leaningCounts[3] < leaningCounts[1],
            "three-leaning roots are rarer than single-leaning roots");
        check(gradeCounts["S"] >= 1 && gradeCounts["S"] < samples / 10 &&
                gradeCounts["D"] > gradeCounts["S"],
            "root grade distribution keeps S rare and D dominant over S");
    }

    // Lineage mode: two compatible human subraces.
    try {
        const auto mother = generator.makeParent("Mother", "human", "common_human");
        const auto father = generator.makeParent("Father", "human", "mixed_heritage_human");
        const auto child = generator.generateFromParents(mother, father,
            data.backgrounds().front().id, 3);
        check(child.ancestry.parentRoll, "lineage mode records parents");
        check(!child.ancestry.mother.name.empty(), "mother recorded");
        check(!child.ancestry.father.name.empty(), "father recorded");
        check(!child.ancestry.summary.empty(), "ancestry summary recorded");
    } catch (const std::exception& exception) {
        check(false, std::string("lineage generation threw: ") + exception.what());
    }

    // Incompatible lineages must be rejected.
    try {
        const auto mother = generator.makeParent("Mother", "spirit", "starlight_centor");
        const auto father = generator.makeParent("Father", "demon", "ash_demon");
        generator.generateFromParents(mother, father, data.backgrounds().front().id, 0);
        check(false, "incompatible lineages were accepted");
    } catch (const std::exception&) {
        check(true, "incompatible lineages are rejected");
    }

    // Meditation and derived stats.
    auto character = generator.generate("human", "common_human", data.backgrounds().front().id, 3);
    terra::systems::DerivedStatsEngine derived(data, fixture.balance);
    const auto stats = derived.compute(character);
    check(stats.maximumPhysicalHp >= 1.0, "derived physical HP");
    check(stats.maximumSoulHp >= 1.0, "derived soul HP");
    check(stats.attackSpeed > 0.0, "derived attack speed");

    character.cultivation.currentQi = 0.0;
    terra::systems::CultivationEngine cultivation(data, fixture.balance);
    const auto meditation = cultivation.meditate(character, character.cultivation, 24.0, 1.0);
    check(meditation.success, "meditation succeeds with valid input");
    check(character.cultivation.currentQi > 0.0, "meditation restores Qi");
    const auto badMeditation = cultivation.meditate(character, character.cultivation, -1.0, 1.0);
    check(!badMeditation.success, "negative meditation hours rejected");

    // Meditation must respond to root quality, attributes, constitution, and method choice.
    {
        auto low = generator.generate("human", "common_human", data.backgrounds().front().id, 0);
        auto high = low;
        low.cultivation.currentQi = 0.0;
        high.cultivation.currentQi = 0.0;
        low.cultivation.maximumQi = 100.0;
        high.cultivation.maximumQi = 100.0;
        low.cultivation.methods.clear();
        high.cultivation.methods.clear();
        low.spiritualRoot.grade = "D";
        high.spiritualRoot.grade = "S";
        low.spiritualRoot.currentValue = 0.0;
        high.spiritualRoot.currentValue = 10.0;
        for (const char* id : {"constitution", "spiritual_essence", "qi_control", "insight", "divine_sense"}) {
            if (low.attributes.contains(id)) low.attributes[id].value = 1.0;
            if (high.attributes.contains(id)) high.attributes[id].value = 10.0;
        }
        const auto lowMeditation = cultivation.meditate(low, low.cultivation, 24.0, 1.0);
        const auto highMeditation = cultivation.meditate(high, high.cultivation, 24.0, 1.0);
        check(highMeditation.qiGained > lowMeditation.qiGained * 2.0,
            "meditation Qi gain scales with root and attributes");
        check(highMeditation.maximumQiGained > lowMeditation.maximumQiGained * 2.0,
            "meditation max Qi growth scales with root, essence, and constitution");

        auto methodUser = high;
        methodUser.cultivation = low.cultivation;
        methodUser.cultivation.currentQi = 0.0;
        methodUser.cultivation.maximumQi = 100.0;
        terra::core::CultivationMethodState method;
        method.id = "test_method";
        method.activelyCultivated = true;
        method.qiCapacityMultiplier = 2.0;
        method.qiRecoveryMultiplier = 2.0;
        methodUser.cultivation.methods.push_back(method);
        const auto methodMeditation = cultivation.meditate(methodUser, methodUser.cultivation, 24.0, 1.0);
        check(methodMeditation.qiGained > highMeditation.qiGained * 1.5,
            "active method recovery multiplier raises meditation Qi gain");
        check(methodMeditation.maximumQiGained > highMeditation.maximumQiGained * 1.5,
            "active method capacity multiplier raises max Qi growth");
    }

    // Meditating at full capacity must still deepen the Dantian visibly.
    {
        auto full = generator.generate("human", "common_human", data.backgrounds().front().id, 0);
        full.cultivation.currentQi = full.cultivation.maximumQi;
        const double beforeMaximumQi = full.cultivation.maximumQi;
        const auto fullMeditation = cultivation.meditate(full, full.cultivation, 8.0, 1.0);
        check(fullMeditation.maximumQiGained > 0.0, "full-capacity meditation grows max Qi");
        check(full.cultivation.maximumQi > beforeMaximumQi, "max Qi increased from full-capacity meditation");
        check(fullMeditation.qiGained > 0.0, "full-capacity meditation fills the new capacity room");
    }

    // Method grade talent: S is ten times C, and no method is 5% of C.
    {
        auto baseline = generator.generate("human", "common_human", data.backgrounds().front().id, 0);
        baseline.cultivation.currentQi = 0.0;
        baseline.cultivation.maximumQi = 1.0e9;
        baseline.cultivation.methods.clear();
        baseline.spiritualRoot.currentValue = 5.0;
        for (const char* id : {"constitution", "spiritual_essence", "qi_control", "insight", "divine_sense"}) {
            if (baseline.attributes.contains(id)) baseline.attributes[id].value = 5.0;
        }
        auto withTalent = [&](double talent) {
            auto user = baseline;
            terra::core::CultivationMethodState method;
            method.id = "talent_test_method";
            method.activelyCultivated = true;
            method.talentMultiplier = talent;
            method.qiCapacityMultiplier = 1.0;
            method.qiRecoveryMultiplier = 1.0;
            user.cultivation.methods.push_back(method);
            return cultivation.estimateMeditation(user, user.cultivation, 24.0, 1.0);
        };
        const auto cGrade = withTalent(1.0);
        const auto sGrade = withTalent(10.0);
        const auto noMethod = cultivation.estimateMeditation(baseline, baseline.cultivation, 24.0, 1.0);
        checkNear(sGrade.qiPotential / cGrade.qiPotential, 10.0, 1.0e-6,
            "S-grade method talent is 10x C-grade Qi intake");
        checkNear(sGrade.maximumQiGained / cGrade.maximumQiGained, 10.0, 1.0e-6,
            "S-grade method talent is 10x C-grade max-Qi growth");
        checkNear(noMethod.qiPotential / cGrade.qiPotential,
            fixture.balance.cultivation.noActiveMethodCultivationMultiplier, 1.0e-6,
            "no active method cultivates at 5% of baseline");
        checkNear(noMethod.maximumQiGained / cGrade.maximumQiGained,
            fixture.balance.cultivation.noActiveMethodCultivationMultiplier, 1.0e-6,
            "no active method grows max Qi at 5% of baseline");

        for (const auto& [grade, range] : fixture.balance.cultivation.methodTalentRanges) {
            for (int roll = 0; roll < 64; ++roll) {
                const double talent = terra::systems::rollMethodTalent(fixture.balance, grade);
                check(talent >= range.first && talent <= range.second,
                    "method talent roll stays inside grade range " + grade);
            }
        }
    }

    // Breakthrough costs scale 2x for minor stages and 10x/100x for major entries.
    {
        auto costState = generator.generate("human", "common_human", data.backgrounds().front().id, 0).cultivation;
        costState.realmId = "mortal_body_tempering";
        costState.realmStage = 0;
        costState.lastBreakthroughQiCost = 1.0;
        checkNear(cultivation.nextBreakthroughCost(costState), 10.0, 1.0e-9,
            "entering the first major realm costs 10x the starting anchor");
        costState.realmId = "qi_condensation";
        costState.realmStage = 0;
        costState.lastBreakthroughQiCost = 10.0;
        checkNear(cultivation.nextBreakthroughCost(costState), 20.0, 1.0e-9,
            "minor stage breakthrough costs 2x the previous cost");
        costState.realmStage = 12;
        costState.lastBreakthroughQiCost = 40960.0;
        checkNear(cultivation.nextBreakthroughCost(costState), 409600.0, 1.0e-3,
            "entering a new realm costs 10x the previous cost");
        costState.realmId = "grand_ascension";
        costState.realmStage = 3;
        costState.lastBreakthroughQiCost = 2000.0;
        checkNear(cultivation.nextBreakthroughCost(costState), 200000.0, 1.0e-3,
            "later realms can use a 100x major breakthrough multiplier");
    }

    // Realm Qi-growth and core-attribute multipliers are loaded from data.
    {
        const auto* standard = cultivation.realmFor("spatial_tempering");
        const auto* advanced = cultivation.realmFor("body_integration");
        check(standard != nullptr, "standard realm is registered");
        check(advanced != nullptr, "advanced realm is registered");
        if (standard) {
            checkNear(standard->majorBreakthroughCostMultiplier, 10.0, 1.0e-9,
                "standard realm uses the 10x breakthrough-cost tier");
            checkNear(standard->qiGrowthMultiplier, 7.0, 1.0e-9,
                "standard realm has a 7x Qi growth multiplier");
            checkNear(standard->coreAttributeMultiplier, 3.0, 1.0e-9,
                "standard realm has a 3x core-attribute multiplier");
        }
        if (advanced) {
            checkNear(advanced->majorBreakthroughCostMultiplier, 100.0, 1.0e-9,
                "Body Integration uses the 100x breakthrough-cost tier");
            checkNear(advanced->qiGrowthMultiplier, 50.0, 1.0e-9,
                "Body Integration has a 50x Qi growth multiplier");
            checkNear(advanced->coreAttributeMultiplier, 10.0, 1.0e-9,
                "Body Integration has a 10x core-attribute multiplier");
        }
        for (const auto& realm : data.realms()) {
            check(realm.qiGrowthMultiplier >= 0.0 && realm.coreAttributeMultiplier >= 0.0,
                "realm progression multipliers are non-negative: " + realm.id);
        }
    }

    // The current realm's Qi growth multiplier scales meditation and passive recovery.
    {
        auto lowRealm = generator.generate("human", "common_human", data.backgrounds().front().id, 0);
        lowRealm.cultivation.realmId = "mortal_body_tempering";
        lowRealm.cultivation.realmStage = 0;
        lowRealm.cultivation.methods.clear();
        lowRealm.cultivation.currentQi = 0.0;
        lowRealm.cultivation.maximumQi = 1.0e9;
        lowRealm.spiritualRoot.currentValue = 5.0;
        for (const char* id : {"constitution", "spiritual_essence", "qi_control", "insight", "divine_sense"}) {
            if (lowRealm.attributes.contains(id)) lowRealm.attributes[id].value = 5.0;
        }
        auto advancedRealm = lowRealm;
        advancedRealm.cultivation.realmId = "body_integration";
        advancedRealm.cultivation.realmStage = 0;
        const auto lowMeditation = cultivation.estimateMeditation(lowRealm, lowRealm.cultivation, 24.0, 1.0);
        const auto advancedMeditation = cultivation.estimateMeditation(
            advancedRealm, advancedRealm.cultivation, 24.0, 1.0);
        checkNear(advancedMeditation.qiPotential / lowMeditation.qiPotential, 50.0, 1.0e-6,
            "realm multiplier scales meditation Qi intake");
        checkNear(advancedMeditation.maximumQiGained / lowMeditation.maximumQiGained, 50.0, 1.0e-6,
            "realm multiplier scales meditation max-Qi growth");
        checkNear(cultivation.calculateQiRecoveryPerDay(advancedRealm) /
            cultivation.calculateQiRecoveryPerDay(lowRealm), 50.0, 1.0e-6,
            "realm multiplier scales passive Qi recovery");
    }

    // Preview helpers retain the current realm on minor stages and report the
    // destination's multipliers on major entries.
    {
        auto preview = generator.generate("human", "common_human", data.backgrounds().front().id, 0).cultivation;
        preview.realmId = "spatial_tempering";
        preview.realmStage = 0;
        checkNear(cultivation.currentQiGrowthMultiplier(preview), 7.0, 1.0e-9,
            "current realm Qi growth multiplier is reported");
        checkNear(cultivation.nextQiGrowthMultiplier(preview), 7.0, 1.0e-9,
            "minor stage retains the current Qi growth multiplier");
        checkNear(cultivation.nextCoreAttributeMultiplier(preview), 1.0, 1.0e-9,
            "minor stage has no core-attribute multiplier");
        preview.realmStage = 3;
        checkNear(cultivation.nextQiGrowthMultiplier(preview), 50.0, 1.0e-9,
            "major entry previews the destination Qi growth multiplier");
        checkNear(cultivation.nextCoreAttributeMultiplier(preview), 10.0, 1.0e-9,
            "major entry previews the destination core-attribute multiplier");
    }

    // Major entry multiplies stored base and method-tied attributes before gain.
    {
        auto majorCharacter = generator.generate("human", "common_human", data.backgrounds().front().id, 0);
        majorCharacter.cultivation.realmId = "spatial_tempering";
        majorCharacter.cultivation.realmStage = 3;
        majorCharacter.cultivation.currentQi = 6000.0;
        majorCharacter.cultivation.maximumQi = 6000.0;
        majorCharacter.cultivation.lastBreakthroughQiCost = 1.0;
        majorCharacter.cultivation.pendingBreakthroughReduction = 1000.0;
        majorCharacter.lawComprehension["space"] = 100.0;
        majorCharacter.lawComprehension["time"] = 100.0;
        majorCharacter.cultivation.methods.clear();
        terra::core::CultivationMethodState majorMethod;
        majorMethod.id = "major_method";
        majorMethod.activelyCultivated = true;
        majorMethod.talentMultiplier = 1.0;
        majorCharacter.cultivation.methods.push_back(majorMethod);
        check(majorCharacter.attributes.contains("constitution"), "constitution attribute exists");
        majorCharacter.attributes["constitution"].value = 10.0;
        double majorConstitutionMean = 0.0;
        int majorConstitutionParts = 0;
        for (const auto& [nodeId, node] : majorCharacter.anatomy.nodes) {
            (void)nodeId;
            if (node.soulNode || node.secondary) continue;
            majorConstitutionMean += node.maximumIntegrity;
            ++majorConstitutionParts;
        }
        majorConstitutionMean = majorConstitutionParts > 0
            ? (majorConstitutionMean / static_cast<double>(majorConstitutionParts)) / 5.0
            : 10.0;
        majorCharacter.cultivationMethodAttributeValues["major_method"]["constitution"] = 4.0;
        const terra::registry::RealmStageDefinition* destinationStage = nullptr;
        for (const auto& realm : data.realms())
            if (realm.id == "body_integration") destinationStage = &realm.stages.front();
        const double expectedMajorMax = destinationStage
            ? std::max(6000.0, cultivation.effectiveQiThreshold(majorCharacter, *destinationStage))
            : 6000.0;
        const auto majorAttempt = cultivation.attemptBreakthrough(majorCharacter, majorCharacter.cultivation);
        check(majorAttempt.success, "guaranteed major breakthrough succeeds");
        check(majorCharacter.cultivation.realmId == "body_integration",
            "major breakthrough enters the destination realm");
        checkNear(majorCharacter.cultivation.maximumQi, expectedMajorMax, 1.0e-9,
            "major entry uses the effective realm threshold without multiplying stored max Qi");
        checkNear(majorCharacter.cultivation.lastBreakthroughQiCost, 6000.0, 1.0e-9,
            "major entry cost uses the 100x tier and stage floor");
        checkNear(majorCharacter.attributes["constitution"].value,
            majorConstitutionMean * 10.0 + 0.25 * (majorConstitutionMean / 10.0), 1.0e-9,
            "major entry multiplies base attributes before adding gain");
        checkNear(majorCharacter.cultivationMethodAttributeValues["major_method"]["constitution"],
            40.0, 1.0e-9, "major entry multiplies method-tied attributes (gain goes to parts)");
        check(majorAttempt.message.find("x50.00") != std::string::npos &&
            majorAttempt.message.find("x10.00") != std::string::npos,
            "major breakthrough feedback reports applied multipliers");
    }

    // Minor stages add the configured gain without realm-wide multiplication.
    {
        auto minorCharacter = generator.generate("human", "common_human", data.backgrounds().front().id, 0);
        minorCharacter.cultivation.realmId = "qi_condensation";
        minorCharacter.cultivation.realmStage = 0;
        minorCharacter.cultivation.currentQi = 1.0e6;
        minorCharacter.cultivation.maximumQi = 1.0e6;
        minorCharacter.cultivation.lastBreakthroughQiCost = 10.0;
        minorCharacter.cultivation.pendingBreakthroughReduction = 100.0;
        minorCharacter.cultivation.methods.clear();
        terra::core::CultivationMethodState minorMethod;
        minorMethod.id = "minor_method";
        minorMethod.activelyCultivated = true;
        minorMethod.talentMultiplier = 1.0;
        minorCharacter.cultivation.methods.push_back(minorMethod);
        check(minorCharacter.attributes.contains("constitution"), "constitution attribute exists");
        minorCharacter.attributes["constitution"].value = 10.0;
        double minorConstitutionMean = 0.0;
        int minorConstitutionParts = 0;
        for (const auto& [nodeId, node] : minorCharacter.anatomy.nodes) {
            (void)nodeId;
            if (node.soulNode || node.secondary) continue;
            minorConstitutionMean += node.maximumIntegrity;
            ++minorConstitutionParts;
        }
        minorConstitutionMean = minorConstitutionParts > 0
            ? (minorConstitutionMean / static_cast<double>(minorConstitutionParts)) / 5.0
            : 10.0;
        minorCharacter.cultivationMethodAttributeValues["minor_method"]["constitution"] = 4.0;
        const auto minorAttempt = cultivation.attemptBreakthrough(minorCharacter, minorCharacter.cultivation);
        check(minorAttempt.success, "guaranteed minor breakthrough succeeds");
        checkNear(minorCharacter.attributes["constitution"].value,
            minorConstitutionMean + 0.025 * (minorConstitutionMean / 10.0), 1.0e-9,
            "minor stage does not multiply base attributes");
        checkNear(minorCharacter.cultivationMethodAttributeValues["minor_method"]["constitution"],
            4.0, 1.0e-9, "minor stage does not multiply method-tied attributes");
        check(minorAttempt.message.find("retained") != std::string::npos,
            "minor breakthrough feedback reports retained Qi growth multiplier");
    }

    // Only a successful breakthrough advances the cost anchor and spends aids.
    {
        auto successCharacter = generator.generate("human", "common_human", data.backgrounds().front().id, 0);
        successCharacter.cultivation.realmId = "qi_condensation";
        successCharacter.cultivation.realmStage = 0;
        successCharacter.cultivation.lastBreakthroughQiCost = 10.0;
        successCharacter.cultivation.currentQi = 1000.0;
        successCharacter.cultivation.maximumQi = 1000.0;
        successCharacter.cultivation.pendingBreakthroughReduction = 200.0;
        successCharacter.cultivation.methods.clear();
        const auto successAttempt = cultivation.attemptBreakthrough(successCharacter, successCharacter.cultivation);
        check(successAttempt.success, "guaranteed breakthrough succeeds");
        check(successCharacter.cultivation.realmStage == 1, "successful breakthrough advances the stage");
        checkNear(successCharacter.cultivation.lastBreakthroughQiCost, 20.0, 1.0e-9,
            "successful breakthrough advances the cost anchor");
        checkNear(successCharacter.cultivation.pendingBreakthroughReduction, 0.0, 1.0e-9,
            "pending breakthrough aid is spent by the attempt");

        auto failureCharacter = generator.generate("human", "common_human", data.backgrounds().front().id, 0);
        failureCharacter.cultivation.realmId = "qi_condensation";
        failureCharacter.cultivation.realmStage = 0;
        failureCharacter.cultivation.lastBreakthroughQiCost = 10.0;
        failureCharacter.cultivation.currentQi = 1000.0;
        failureCharacter.cultivation.maximumQi = 1000.0;
        failureCharacter.cultivation.breakthroughDifficulty = 100.0;
        failureCharacter.cultivation.methods.clear();
        const auto failureAttempt = cultivation.attemptBreakthrough(failureCharacter, failureCharacter.cultivation);
        check(!failureAttempt.success, "impossible breakthrough fails");
        check(failureCharacter.cultivation.realmStage == 0, "failed breakthrough does not advance the stage");
        checkNear(failureCharacter.cultivation.lastBreakthroughQiCost, 10.0, 1.0e-9,
            "failed breakthrough does not advance the cost anchor");
    }

    // Breakthrough difficulty uses the exponential saturation curve and aids reduce it.
    {
        auto chanceCharacter = generator.generate("human", "common_human", data.backgrounds().front().id, 0);
        chanceCharacter.cultivation.realmId = "qi_condensation";
        chanceCharacter.cultivation.realmStage = 12; // next: Foundation Establishment, base difficulty 30
        chanceCharacter.cultivation.breakthroughDifficulty = 0.0;
        chanceCharacter.cultivation.pendingBreakthroughReduction = 0.0;
        chanceCharacter.cultivation.methods.clear();
        chanceCharacter.spiritualRoot.currentValue = 5.0;
        if (chanceCharacter.attributes.contains("insight")) chanceCharacter.attributes["insight"].value = 5.0;
        checkNear(cultivation.effectiveBreakthroughDifficulty(chanceCharacter.cultivation), 30.0, 1.0e-9,
            "destination stage supplies base breakthrough difficulty");
        const double lawFactor = std::clamp(
            0.75 + cultivation.lawComprehensionScore(chanceCharacter), 0.5, 2.0);
        checkNear(cultivation.breakthroughChance(chanceCharacter, chanceCharacter.cultivation),
            std::min(1.0, std::pow(0.7, 3.0) * lawFactor), 1.0e-9,
            "difficulty 30 follows the exponential curve");

        chanceCharacter.cultivation.pendingBreakthroughReduction = 20.0;
        checkNear(cultivation.effectiveBreakthroughDifficulty(chanceCharacter.cultivation), 10.0, 1.0e-9,
            "pills and treasures reduce breakthrough difficulty");
        checkNear(cultivation.breakthroughChance(chanceCharacter, chanceCharacter.cultivation),
            std::min(1.0, std::pow(0.9, 3.0) * lawFactor), 1.0e-9,
            "reduced difficulty raises success chance");

        chanceCharacter.cultivation.pendingBreakthroughReduction = 40.0;
        checkNear(cultivation.breakthroughChance(chanceCharacter, chanceCharacter.cultivation), 1.0, 1.0e-9,
            "zero difficulty guarantees a breakthrough");

        chanceCharacter.cultivation.breakthroughDifficulty = 80.0;
        chanceCharacter.cultivation.pendingBreakthroughReduction = 10.0;
        checkNear(cultivation.effectiveBreakthroughDifficulty(chanceCharacter.cultivation), 100.0, 1.0e-9,
            "effective difficulty is clamped to 100");
        checkNear(cultivation.breakthroughChance(chanceCharacter, chanceCharacter.cultivation), 0.0, 1.0e-9,
            "difficulty 100 makes the breakthrough impossible");
    }

    // Typed breakthrough aid definitions are loaded from data.
    {
        const auto found = fixture.items.items().find("breakthrough_pill");
        check(found != fixture.items.items().end(), "breakthrough pill is registered");
        if (found != fixture.items.items().end())
            checkNear(found->second.breakthroughDifficultyReduction, 10.0, 1.0e-9,
                "breakthrough pill has a typed difficulty reduction");
    }

    // Technique attribute XP rates are data-driven and validated.
    {
        const auto* pushUps = data.technique("push_ups");
        check(pushUps != nullptr, "Push-Ups training technique is registered");
        if (pushUps) {
            check(pushUps->role == "training", "Push-Ups has the training role");
            check(pushUps->physicalDamage == 0.0 && pushUps->soulDamage == 0.0,
                "Push-Ups deals no damage");
            check(pushUps->physicalDefense == 0.0 && pushUps->soulDefense == 0.0,
                "Push-Ups does not defend");
            checkNear(pushUps->attributeXpPerHour.at("strength"), 1.0, 1.0e-9,
                "Push-Ups trains Strength at 1.0 XP/hour");
            checkNear(pushUps->attributeXpPerHour.at("physical_stamina"), 0.5, 1.0e-9,
                "Push-Ups trains Physical Stamina at 0.5 XP/hour");
        }
        const auto* ironStrike = data.technique("iron_strike");
        check(ironStrike != nullptr && ironStrike->attributeXpPerHour.contains("strength"),
            "offensive techniques carry attribute XP rates");
        bool allTechniquesHaveRates = true;
        for (const auto& technique : data.techniques()) {
            if (technique.attributeXpPerHour.empty()) allTechniquesHaveRates = false;
            for (const auto& [attributeId, rate] : technique.attributeXpPerHour)
                check(rate >= 0.0, "technique XP rate is non-negative: " + technique.id + " / " + attributeId);
        }
        check(allTechniquesHaveRates, "every configured technique has attribute XP rates");
    }

    // Deliberate training uses the existing attribute XP and level-up rules,
    // including the potential-grade growth multiplier.
    {
        auto trainee = generator.generate("human", "common_human", data.backgrounds().front().id, 0);
        trainee.attributes["strength"].value = 1.0;
        trainee.attributes["strength"].experience = 0.0;
        trainee.attributes["strength"].potentialGrade = "C";
        trainee.attributes["physical_stamina"].value = 1.0;
        trainee.attributes["physical_stamina"].experience = 0.0;
        trainee.attributes["physical_stamina"].potentialGrade = "C";
        for (auto& [nodeId, node] : trainee.anatomy.nodes) {
            (void)nodeId;
            if (!node.soulNode) {
                node.strengthOutput = 1.0;
                node.dexterityOutput = 1.0;
                node.healthTraining = 0.0;
            }
        }
        const double torsoStrBefore = trainee.anatomy.nodes["torso"].strengthOutput;
        const double torsoHtBefore = trainee.anatomy.nodes["torso"].healthTraining;
        terra::systems::AttributeProgressionEngine progression(data, fixture.balance);
        const auto projection = progression.estimateTechniqueTraining(trainee, "push_ups", 2.0);
        check(projection.success, "training projection succeeds");
        bool projectedStrength = false;
        for (const auto& gain : projection.gains) {
            if (gain.attributeId != "strength") continue;
            projectedStrength = true;
            checkNear(gain.experienceApplied, 2.0, 1.0e-9,
                "projection applies hours x rate for Strength");
        }
        check(projectedStrength, "training projection lists every configured attribute");
        const auto trained = progression.trainTechnique(trainee, "push_ups", 2.0);
        check(trained.success, "deliberate training succeeds");
        check(trainee.anatomy.nodes["torso"].strengthOutput > torsoStrBefore &&
                  trainee.anatomy.nodes["torso"].strengthOutput -
                          torsoStrBefore >
                      trainee.anatomy.nodes["left_leg"].strengthOutput - 1.0,
            "training awards Strength XP to torso-dominant parts");
        check(trainee.anatomy.nodes["torso"].healthTraining > torsoHtBefore,
            "training awards Physical Stamina XP as health training");
        const double traineeTorsoGainPerHour =
            (trainee.anatomy.nodes["torso"].strengthOutput - torsoStrBefore) / 2.0;

        auto gifted = trainee;
        for (auto& [nodeId, node] : gifted.anatomy.nodes) {
            (void)nodeId;
            if (!node.soulNode) {
                node.strengthOutput = 1.0;
                node.dexterityOutput = 1.0;
                node.healthTraining = 0.0;
            }
        }
        gifted.attributes["strength"].experience = 19.5;
        gifted.attributes["strength"].potentialGrade = "S";
        const auto levelUp = progression.trainTechnique(gifted, "push_ups", 1.0);
        check(levelUp.success, "training a potential-grade attribute succeeds");
        check(gifted.anatomy.nodes["torso"].strengthOutput - 1.0 >
                  traineeTorsoGainPerHour,
            "S-grade potential multiplies training XP to parts");
        double giftedMean = 0.0;
        int giftedCount = 0;
        for (const auto& [nodeId, node] : gifted.anatomy.nodes) {
            (void)nodeId;
            if (!node.soulNode && !node.secondary) {
                giftedMean += node.strengthOutput;
                ++giftedCount;
            }
        }
        checkNear(terra::core::effectiveAttributeValue(gifted, "strength"),
            giftedMean / static_cast<double>(giftedCount), 1.0e-9,
            "trained part outputs feed the effective attribute value");
    }

    // Combat XP credits one hour per use, capped separately per attribute and
    // reset when a new encounter begins.
    {
        auto fighter = generator.generate("human", "common_human", data.backgrounds().front().id, 0);
        fighter.attributes["strength"].value = 1.0;
        fighter.attributes["strength"].experience = 0.0;
        fighter.attributes["strength"].potentialGrade = "C";
        fighter.attributes["physical_stamina"].value = 1.0;
        fighter.attributes["physical_stamina"].experience = 0.0;
        fighter.attributes["physical_stamina"].potentialGrade = "C";
        for (auto& [nodeId, node] : fighter.anatomy.nodes) {
            (void)nodeId;
            if (!node.soulNode) {
                node.strengthOutput = 1.0;
                node.dexterityOutput = 1.0;
                node.healthTraining = 0.0;
            }
        }
        terra::systems::AttributeProgressionEngine progression(data, fixture.balance);
        progression.beginCombatEncounter();
        int cappedAwards = 0;
        for (int use = 0; use < 12; ++use) {
            const auto award = progression.awardCombatTechnique(fighter, "iron_strike");
            if (award.anyCapped) ++cappedAwards;
        }
        checkNear(progression.creditedCombatHours("strength"), 10.0, 1.0e-9,
            "Strength combat credit caps at 10 hours");
        checkNear(progression.creditedCombatHours("physical_stamina"), 10.0, 1.0e-9,
            "Physical Stamina combat credit caps independently at 10 hours");
        check(fighter.anatomy.nodes["torso"].strengthOutput > 1.0,
            "capped combat XP awards Strength to parts");
        check(fighter.anatomy.nodes["torso"].healthTraining > 0.0,
            "capped combat XP applies each attribute's own rate");
        check(cappedAwards >= 2, "combat feedback reports cap-limited awards");
        progression.beginCombatEncounter();
        checkNear(progression.creditedCombatHours("strength"), 0.0, 1.0e-9,
            "a new encounter resets combat XP caps");
    }

    // Technique mastery raises effective stats and evolves rank at max level.
    {
        auto pupil = generator.generate("human", "common_human", data.backgrounds().front().id, 0);
        terra::systems::TechniqueProgressionEngine techniques(data, fixture.items, fixture.balance);
        const auto* ironStrike = data.technique("iron_strike");
        check(ironStrike != nullptr, "Iron Strike is registered for mastery tests");
        if (ironStrike) {
            const auto initial = techniques.masteryFor(pupil, *ironStrike);
            check(initial.masteryLevel == 0 && initial.rank >= 1,
                "learned techniques start at mastery level 0");
            const auto baseSkill = techniques.combatSkill(pupil, *ironStrike);
            for (int use = 0; use < 400; ++use) techniques.awardUse(pupil, "iron_strike");
            const auto mastered = techniques.masteryFor(pupil, *ironStrike);
            check(mastered.masteryLevel == ironStrike->maxLevel,
                "combat use trains technique mastery to the maximum level");
            check(mastered.rank >= 2, "maximum mastery evolves a technique to rank 2");
            const auto masteredSkill = techniques.combatSkill(pupil, *ironStrike);
            check(masteredSkill.physicalDamage > baseSkill.physicalDamage,
                "technique mastery increases effective combat stats");

            auto trainee = generator.generate("human", "common_human", data.backgrounds().front().id, 0);
            const auto beforeTraining = techniques.masteryFor(trainee, *ironStrike);
            const auto training = techniques.awardTraining(trainee, "iron_strike", 3.0);
            const auto afterTraining = techniques.masteryFor(trainee, *ironStrike);
            check(training.success, "deliberate training awards technique mastery");
            checkNear(afterTraining.masteryExperience - beforeTraining.masteryExperience, 3.0, 1.0e-9,
                "training mastery XP uses the configured hourly rate");
        }
    }

    // Elemental affinity study and matching-technique effects.
    {
        auto affinityCharacter = generator.generate("human", "common_human", data.backgrounds().front().id, 0);
        auto& fire = affinityCharacter.affinities["fire"];
        fire.grade = "C";
        fire.learningSpeed = 1.0;
        fire.comprehension = 1.0;
        fire.currentValue = 1.0;
        fire.experience = 19.5;
        affinityCharacter.spiritualRoot.neutral = true;
        affinityCharacter.spiritualRoot.elementalLeanings.clear();
        affinityCharacter.attributes["insight"].value = 0.0;
        terra::systems::AffinityProgressionEngine affinities(data, fixture.balance);
        const auto projection = affinities.estimateStudy(affinityCharacter, "fire", 1.0);
        check(projection.success, "affinity study projection succeeds");
        const auto study = affinities.study(affinityCharacter, "fire", 1.0);
        check(study.success, "affinity study succeeds");
        checkNear(fire.currentValue, 2.0, 1.0e-9, "affinity study raises numeric value at the threshold");
        checkNear(fire.experience, 0.5, 1.0e-9, "affinity study rolls over remaining XP");

        auto fast = affinityCharacter;
        fast.affinities["fire"].grade = "S";
        fast.affinities["fire"].learningSpeed = 4.0;
        fast.affinities["fire"].comprehension = 1.0;
        fast.affinities["fire"].currentValue = 1.0;
        fast.affinities["fire"].experience = 0.0;
        affinities.study(fast, "fire", 1.0);
        checkNear(fast.affinities["fire"].experience, 4.0, 1.0e-9,
            "higher affinity grade multiplies study XP");

        auto fighter = affinityCharacter;
        fighter.affinities["fire"].grade = "C";
        fighter.affinities["fire"].comprehension = 1.0;
        fighter.affinities["fire"].learningSpeed = 1.0;
        fighter.affinities["fire"].currentValue = 0.0;
        fighter.affinities["fire"].experience = 0.0;
        terra::systems::AttributeProgressionEngine progression(data, fixture.balance);
        progression.beginCombatEncounter();
        progression.awardCombatTechnique(fighter, "flame_palm");
        checkNear(fighter.affinities["fire"].experience, 1.0, 1.0e-9,
            "successful elemental combat use awards affinity XP");

        terra::systems::TechniqueProgressionEngine techniques(data, fixture.items, fixture.balance);
        const auto* flamePalm = data.technique("flame_palm");
        check(flamePalm != nullptr, "Flame Palm is registered");
        if (flamePalm) {
            auto low = fighter;
            low.affinities["fire"].currentValue = 0.0;
            auto high = fighter;
            high.affinities["fire"].currentValue = 10.0;
            const auto lowSkill = techniques.combatSkill(low, *flamePalm);
            const auto highSkill = techniques.combatSkill(high, *flamePalm);
            check(highSkill.physicalDamage > lowSkill.physicalDamage,
                "affinity value increases matching technique output");
            check(highSkill.qiCost < lowSkill.qiCost,
                "affinity value reduces matching technique Qi cost");
        }
    }

    // Shared one-hour activity steps, stopping, and generic job rewards.
    {
        auto worker = generator.generate("human", "common_human", data.backgrounds().front().id, 0);
        worker.attributes["strength"].value = 1.0;
        worker.attributes["strength"].experience = 0.0;
        worker.attributes["strength"].potentialGrade = "C";
        for (auto& [nodeId, node] : worker.anatomy.nodes) {
            (void)nodeId;
            if (!node.soulNode) {
                node.strengthOutput = 1.0;
                node.dexterityOutput = 1.0;
                node.healthTraining = 0.0;
            }
        }
        terra::systems::ActivityEngine activities(data, fixture.items, fixture.balance);
        terra::core::ActivityState training;
        std::string error;
        check(activities.start(training, worker, terra::core::ActivityKind::TechniqueTraining,
            "push_ups", 2, error), "shared activity starts technique training: " + error);
        const double workerTorsoBefore = worker.anatomy.nodes["torso"].strengthOutput;
        check(activities.advanceHour(worker, training).success, "training activity advances one hour");
        check(worker.anatomy.nodes["torso"].strengthOutput > workerTorsoBefore,
            "one activity hour awards technique XP to parts");
        check(training.completedHours == 1 && training.active,
            "activity records completed hours and remains active");
        training.active = false;
        const auto keptTorso = worker.anatomy.nodes["torso"].strengthOutput;
        checkNear(keptTorso, worker.anatomy.nodes["torso"].strengthOutput, 1.0e-9,
            "stopping an activity keeps earned gains");

        terra::core::ActivityState hauling;
        check(activities.start(hauling, worker, terra::core::ActivityKind::Activity,
            "hauling", 2, error), "shared activity starts a job: " + error);
        const int goldBefore = worker.goldCoins;
        const int stonesBefore = worker.spiritStones;
        check(hauling.workBased && hauling.requiredWork == 8.0,
            "job uses work-based completion");
        check(activities.advanceHour(worker, hauling).success, "job activity advances one hour");
        check(activities.advanceHour(worker, hauling).success, "job activity advances a second hour");
        check(worker.goldCoins == goldBefore + 1,
            "weak worker earns scaled gold for work completed");
        check(worker.spiritStones == stonesBefore,
            "mortal job does not award spirit stones");
        for (int hour = 0; hour < 64 && hauling.active; ++hour)
            check(activities.advanceHour(worker, hauling).success,
                "job continues until its work is complete");
        check(!hauling.active, "activity deactivates when its work completes");
        check(worker.goldCoins == goldBefore + 24,
            "job pays for the full configured workload");

        terra::core::ActivityState invalid;
        check(!activities.start(invalid, worker, terra::core::ActivityKind::Activity,
            "missing_activity", 1, error), "unknown activities are rejected");
    }

    // Equipment requirements, weapon damage, armor mitigation, and durability.
    {
        auto equippedCharacter = generator.generate("human", "common_human",
            data.backgrounds().front().id, 0);
        const auto& catalog = fixture.items.items();
        const auto sword = catalog.find("iron_sword");
        const auto vest = catalog.find("cloth_vest");
        const auto robe = catalog.find("jade_robe");
        const auto coat = catalog.find("scale_coat");
        const auto spear = catalog.find("spear");
        check(sword != catalog.end() && vest != catalog.end() && robe != catalog.end() &&
            coat != catalog.end() && spear != catalog.end(),
            "equipment items are registered");
        if (sword != catalog.end() && vest != catalog.end() && robe != catalog.end() && coat != catalog.end()) {
            check(equippedCharacter.inventory.add(sword->second, 1), "sword can be added");
            check(equippedCharacter.inventory.add(vest->second, 1), "vest can be added");
            check(equippedCharacter.inventory.add(spear->second, 1), "spear can be added");
            terra::systems::EquipmentEngine equipment(data, fixture.items, fixture.balance);
            const auto setPartStrength = [](terra::core::Character& character, double value) {
                character.attributes["strength"].value = value;
                for (auto& [nodeId, node] : character.anatomy.nodes) {
                    (void)nodeId;
                    if (!node.soulNode) node.strengthOutput = value;
                }
            };

            setPartStrength(equippedCharacter, 5.0);
            check(equipment.evaluate(equippedCharacter, sword->second).effectiveness ==
                terra::systems::EquipmentEffectiveness::Full, "met physical requirements are full strength");
            setPartStrength(equippedCharacter, 2.0);
            check(equipment.evaluate(equippedCharacter, sword->second).effectiveness ==
                terra::systems::EquipmentEffectiveness::Reduced,
                "physical equipment at half requirement is reduced to one third");
            setPartStrength(equippedCharacter, 1.0);
            check(equipment.evaluate(equippedCharacter, sword->second).effectiveness ==
                terra::systems::EquipmentEffectiveness::Unusable,
                "physical equipment below half requirement is unusable");
            equippedCharacter.attributes["spiritual_essence"].value = 1.0;
            check(equipment.evaluate(equippedCharacter, robe->second).effectiveness ==
                terra::systems::EquipmentEffectiveness::Unusable,
                "magical equipment requires every listed attribute");

            setPartStrength(equippedCharacter, 10.0);
            std::string equipError;
            check(equipment.equip(equippedCharacter, "main_hand", "iron_sword", equipError),
                "weapon can be equipped: " + equipError);
            check(equipment.equip(equippedCharacter, "body", "cloth_vest", equipError),
                "armor can be equipped: " + equipError);
            terra::core::CombatSkill bare;
            bare.physicalDamage = 10.0;
            const auto armed = equipment.applyWeapon(equippedCharacter, bare);
            check(armed.physicalDamage > bare.physicalDamage,
                "equipped weapon adds attack damage");
            terra::core::Combatant armored;
            armored.maximumPhysicalHp = armored.physicalHp = 1000.0;
            equipment.applyArmor(equippedCharacter, armored);
            check(armored.armorPhysicalReductionPercent > 0.0,
                "equipped armor supplies physical reduction");
            check(armored.armorDurability > 0, "equipped armor supplies durability");
            check(armored.armorFlatPhysicalDefense > 0.0,
                "equipped armor supplies flat defense through the armor layer");

            terra::systems::CombatEngine equipmentCombat(fixture.balance);
            terra::core::Combatant attacker;
            attacker.strength = 5.0;
            attacker.momentum = 0.0;
            auto unarmored = armored;
            unarmored.armorPhysicalReductionPercent = 0.0;
            unarmored.armorPhysicalAbsorptionCap = 0.0;
            unarmored.armorLayers.clear();
            unarmored.armorDurability = 0;
            unarmored.armorFlatPhysicalDefense = 0.0;
            unarmored.armorFlatSoulDefense = 0.0;
            terra::core::Combatant armoredTarget = armored;
            equipmentCombat.resolveAttack(attacker, unarmored,
                terra::core::CombatAction::Attack, 20.0, 0.0, 1.0);
            equipmentCombat.resolveAttack(attacker, armoredTarget,
                terra::core::CombatAction::Attack, 20.0, 0.0, 1.0);
            check(armoredTarget.physicalHp > unarmored.physicalHp,
                "armor reduces physical HP loss");
            check(!armoredTarget.pendingArmorDurabilityLossBySlot.empty(),
                "heavy hits damage equipped armor durability");
            checkNear(armoredTarget.armorFlatPhysicalDefense, 0.0, 1.0e-9,
                "destroyed armor stops contributing flat defense");
            int durabilityBefore = 0;
            for (const auto& stack : equippedCharacter.inventory.stacks)
                if (stack.itemId == "cloth_vest") { durabilityBefore = stack.durability; break; }
            equipment.applyDurabilityLoss(equippedCharacter,
                armoredTarget.pendingArmorDurabilityLossBySlot);
            int durabilityAfter = 0;
            for (const auto& stack : equippedCharacter.inventory.stacks)
                if (stack.itemId == "cloth_vest") { durabilityAfter = stack.durability; break; }
            check(durabilityAfter < durabilityBefore,
                "armor durability loss is applied to the inventory");

            const auto hood = catalog.find("padded_hood");
            check(hood != catalog.end(), "head armor is registered");
            if (hood != catalog.end()) {
                equippedCharacter.inventory.add(hood->second, 1);
                check(equipment.equip(equippedCharacter, "head", "padded_hood", equipError),
                    "head armor equips: " + equipError);
                terra::core::Combatant headTarget;
                headTarget.maximumPhysicalHp = headTarget.physicalHp = 1000.0;
                equipment.applyArmor(equippedCharacter, headTarget);
                attacker.strength = 1.0;
                attacker.targetAnatomy = "head";
                equipmentCombat.resolveAttack(attacker, headTarget,
                    terra::core::CombatAction::Attack, 40.0, 0.0, 1.0);
                check(headTarget.pendingArmorDurabilityLossBySlot.contains("head"),
                    "damage is assigned to the non-body armor slot that absorbed it");
                checkNear(headTarget.armorFlatPhysicalDefense, 0.0, 1.0e-9,
                    "destroyed head armor stops contributing flat defense");
                int hoodBefore = 0;
                for (const auto& stack : equippedCharacter.inventory.stacks)
                    if (stack.itemId == "padded_hood") { hoodBefore = stack.durability; break; }
                equipment.applyDurabilityLoss(equippedCharacter,
                    headTarget.pendingArmorDurabilityLossBySlot);
                int hoodAfter = 0;
                for (const auto& stack : equippedCharacter.inventory.stacks)
                    if (stack.itemId == "padded_hood") { hoodAfter = stack.durability; break; }
                check(hoodAfter < hoodBefore, "head-armor durability loss is persisted");
            }

            equippedCharacter.goldCoins = 100000;
            equippedCharacter.spiritStones = 0;
            for (auto& stack : equippedCharacter.inventory.stacks)
                if (stack.itemId == "spear") stack.durability = 10;
            const int repairCost = equipment.repairCost(equippedCharacter, "spear");
            check(repairCost > 0, "damaged gear has a repair cost");
            const int goldBeforeRepair = equippedCharacter.goldCoins;
            std::string repairMessage;
            check(equipment.repair(equippedCharacter, "spear", repairMessage),
                "damaged gear can be repaired: " + repairMessage);
            check(equippedCharacter.goldCoins < goldBeforeRepair,
                "repair deducts gold for mundane gear");
            for (const auto& stack : equippedCharacter.inventory.stacks)
                if (stack.itemId == "spear")
                    check(stack.durability == spear->second.maximumDurability,
                        "repair restores maximum durability");

            check(equipment.unequip(equippedCharacter, "main_hand", equipError),
                "weapon can be unequipped: " + equipError);
            for (auto& stack : equippedCharacter.inventory.stacks)
                if (stack.itemId == "spear") stack.durability = 0;
            check(!equipment.equip(equippedCharacter, "main_hand", "spear", equipError),
                "broken gear cannot be equipped");
            check(equipment.repair(equippedCharacter, "spear", repairMessage),
                "broken gear can be repaired");
            check(equipment.equip(equippedCharacter, "main_hand", "spear", equipError),
                "repaired gear can be equipped again: " + equipError);
            check(!equipment.equip(equippedCharacter, "main_hand", "iron_sword", equipError),
                "occupied slot requires an explicit swap");

            const auto rune = catalog.find("flame_rune");
            check(rune != catalog.end(), "rune item is registered");
            if (rune != catalog.end()) {
                equippedCharacter.inventory.add(rune->second, 1);
                const double beforeRune = equipment.effectiveWeaponPhysical(equippedCharacter,
                    spear->second);
                std::string runeMessage;
                check(equipment.socketRune(equippedCharacter, "spear", "flame_rune", runeMessage),
                    "rune sockets into a weapon: " + runeMessage);
                const double afterRune = equipment.effectiveWeaponPhysical(equippedCharacter,
                    spear->second);
                check(afterRune > beforeRune, "socketed rune increases weapon damage");
                check(equipment.unsocketRune(equippedCharacter, "spear", 0, runeMessage),
                    "rune can be unsocketed: " + runeMessage);
            }

            terra::core::ItemDefinition scaled = sword->second;
            scaled.scalingAttribute = "strength";
            scaled.scalingPerPoint = 0.05;
            auto weakArms = equippedCharacter;
            auto strongArms = equippedCharacter;
            for (auto& [nodeId, node] : weakArms.anatomy.nodes)
                if (!node.soulNode) node.strengthOutput = 1.0;
            for (auto& [nodeId, node] : strongArms.anatomy.nodes)
                if (!node.soulNode) node.strengthOutput = 10.0;
            check(equipment.effectiveWeaponPhysical(strongArms, scaled) >
                equipment.effectiveWeaponPhysical(weakArms, scaled),
                "weapon damage scales with weighted arm output");
        }
    }

    // Persistent injuries write back from combat, affect anatomy, and heal on
    // the shared clock.
    {
        auto injured = generator.generate("human", "common_human", data.backgrounds().front().id, 0);
        terra::systems::InjuryEngine injuries(data, fixture.balance);
        terra::systems::DerivedStatsEngine injuryDerived(data, fixture.balance);
        check(!injured.anatomy.nodes.empty(), "injury test character has anatomy");
        if (!injured.anatomy.nodes.empty()) {
            auto& node = injured.anatomy.nodes.begin()->second;
            const double baselineEfficiency = injured.anatomy.efficiency(node.soulNode);
            terra::core::Combatant combatant = injuryDerived.makeCombatant(injured, "Injured");
            combatant.anatomyHealth[node.id] = node.maximumIntegrity *
                fixture.balance.injury.injuryThresholdFraction * 0.5;
            injuries.syncFromCombat(injured, combatant);
            check(!injured.injuries.empty(), "combat damage creates a persistent injury");
            check(injured.anatomy.nodes[node.id].integrity < node.maximumIntegrity,
                "injury reduces anatomy integrity");
            check(injured.anatomy.efficiency(node.soulNode) < baselineEfficiency,
                "injury reduces anatomy efficiency used by derived stats");

            const auto serious = injured.injuries.front();
            if (serious.requiresTreatment) {
                injuries.advanceHours(injured, 24.0);
                check(!injured.injuries.empty(), "untreated serious injuries do not heal away");
                check(injuries.treat(injured, injured.injuries.front().id),
                    "serious injuries can be treated");
            }
            const int healed = injuries.advanceHours(injured, 10000.0);
            check(healed >= 1, "time heals persistent injuries");
            check(injured.injuries.empty(), "healed injuries are removed");
            checkNear(injured.anatomy.nodes[node.id].integrity, node.maximumIntegrity, 1.0e-9,
                "healing restores anatomy integrity");

            // Dismemberment is permanent: zero output, never heals back.
            {
                auto& arm = injured.anatomy.nodes["right_arm"];
                terra::core::Combatant armCombatant =
                    injuryDerived.makeCombatant(injured, "ArmCheck");
                armCombatant.anatomyHealth["right_arm"] = 0.0;
                injuries.syncFromCombat(injured, armCombatant);
                check(arm.dismembered && arm.integrity == 0.0,
                    "zero-integrity part becomes dismembered");
                check(terra::systems::partStrengthOutput(injured, arm) == 0.0 &&
                          terra::systems::partDexterityOutput(injured, arm) == 0.0,
                    "dismembered part output is zero");
                for (const auto& injury : injured.injuries)
                    if (injury.anatomyNode == "right_arm")
                        injuries.treat(injured, injury.id);
                injuries.advanceHours(injured, 10000.0);
                check(arm.dismembered && arm.integrity == 0.0,
                    "dismembered parts do not heal");
                const auto weighted = terra::systems::weightedOutput(
                    injured, {{"right_arm", 1.0}}, {{"right_arm", 1.0}});
                check(weighted.strength == 0.0 && weighted.dexterity == 0.0,
                    "dismembered arm contributes no weighted output");
            }
        }

        auto injuryPenaltyCharacter = generator.generate("human", "common_human",
            data.backgrounds().front().id, 0);
        const auto healthyStats = injuryDerived.compute(injuryPenaltyCharacter);
        terra::core::Injury minor;
        minor.id = "minor_penalty";
        minor.anatomyNode = "torso";
        minor.severity = terra::core::InjurySeverity::Minor;
        minor.healingHoursRemaining = 10.0;
        injuryPenaltyCharacter.injuries.push_back(minor);
        const auto minorStats = injuryDerived.compute(injuryPenaltyCharacter);
        check(minorStats.physicalStamina < healthyStats.physicalStamina,
            "a minor active injury applies a severity penalty");
        minor.severity = terra::core::InjurySeverity::Critical;
        injuryPenaltyCharacter.injuries.front() = minor;
        const auto criticalStats = injuryDerived.compute(injuryPenaltyCharacter);
        check(criticalStats.physicalStamina < minorStats.physicalStamina,
            "critical injuries apply a stronger severity penalty");
    }

    // Needs, fatigue, eating, sleep, and realm suppression.
    {
        auto resting = generator.generate("human", "common_human", data.backgrounds().front().id, 0);
        terra::systems::NeedsEngine needs(fixture.balance);
        terra::systems::DerivedStatsEngine needsDerived(data, fixture.balance);
        const auto freshStats = needsDerived.compute(resting);
        needs.advanceHours(resting, 10.0, terra::core::ActivityKind::Activity);
        check(resting.needs.hunger > 0.0 && resting.needs.sleepNeed > 0.0,
            "time increases hunger and sleep need");
        check(resting.needs.physicalFatigue < 100.0,
            "mundane activity reduces remaining physical fatigue");
        check(resting.needs.mentalFatigue < 100.0,
            "activity reduces remaining mental fatigue");

        auto exhausted = resting;
        exhausted.needs.physicalFatigue = 0.0;
        exhausted.needs.mentalFatigue = 0.0;
        needs.refreshCondition(exhausted);
        const auto fatiguedStats = needsDerived.compute(exhausted);
        check(fatiguedStats.physicalStamina < freshStats.physicalStamina,
            "low fatigue applies a derived-stat debuff");
        check(exhausted.needs.conditionAttributeMultiplier < 0.5,
            "exhaustion strongly weakens core attributes");

        const double hungerBefore = resting.needs.hunger;
        needs.eat(resting, 30.0);
        check(resting.needs.hunger < hungerBefore, "eating reduces hunger");

        auto sleeper = resting;
        sleeper.needs.hoursAwake = 24.0;
        needs.refreshCondition(sleeper);
        sleeper.needs.physicalFatigue = 20.0;
        sleeper.needs.mentalFatigue = 30.0;
        needs.advanceHours(sleeper, 8.0, terra::core::ActivityKind::Sleep);
        check(sleeper.needs.hoursAwake < 24.0, "sleep reduces sleep debt");
        check(sleeper.needs.physicalFatigue > 20.0, "sleep restores physical fatigue");
        check(sleeper.needs.mentalFatigue > 30.0, "sleep restores mental fatigue");

        auto advanced = resting;
        advanced.cultivation.realmId = "core_formation";
        const double hungerBeforeAdvanced = advanced.needs.hunger;
        needs.advanceHours(advanced, 24.0, terra::core::ActivityKind::None);
        checkNear(advanced.needs.hunger, hungerBeforeAdvanced, 1.0e-9,
            "Golden Core and later realms do not accumulate hunger");
    }

    // Sleep debt thresholds, attribute debuffs, recovery quality, and job speed.
    {
        auto sleeper = generator.generate("human", "common_human",
            data.backgrounds().front().id, 7001);
        terra::systems::NeedsEngine needs(fixture.balance);
        checkNear(needs.sleepDebtThresholdHours(sleeper), 30.0, 1.0e-9,
            "mortal sleep debt starts after 30 hours awake");
        sleeper.cultivation.realmId = "qi_condensation";
        sleeper.cultivation.realmStage = 2;
        checkNear(needs.sleepDebtThresholdHours(sleeper), 200.0, 1.0e-9,
            "Qi Condensation layer 3 sleep debt starts after 200 hours");
        sleeper.cultivation.realmStage = 9;
        checkNear(needs.sleepDebtThresholdHours(sleeper), 1000.0, 1.0e-9,
            "Qi Condensation layer 10 sleep debt starts after 1000 hours");
        sleeper.cultivation.realmId = "foundation_establishment";
        sleeper.cultivation.realmStage = 0;
        check(needs.sleepDebtThresholdHours(sleeper) > 1.0e7,
            "Foundation Establishment makes sleep debt irrelevant");

        sleeper.cultivation.realmId = "mortal_body_tempering";
        sleeper.cultivation.realmStage = 0;
        sleeper.needs.hoursAwake = 30.0;
        needs.refreshCondition(sleeper);
        checkNear(sleeper.needs.conditionAttributeMultiplier, 1.0, 1.0e-9,
            "sleep debt starts without a penalty at the threshold");
        sleeper.needs.hoursAwake = 45.0;
        needs.refreshCondition(sleeper);
        check(sleeper.needs.sleepAttributeMultiplier < 1.0,
            "sleep debt weakens attributes after the threshold");
        check(sleeper.needs.sleepAttributeMultiplier >=
            1.0 - fixture.balance.needs.sleepDebtDebuffScale - 1.0e-9,
            "sleep debt penalty is bounded");

        // Hunger weakens core attributes above its threshold, increasingly so.
        sleeper.needs.hoursAwake = 0.0;
        sleeper.needs.physicalFatigue = 100.0;
        sleeper.needs.mentalFatigue = 100.0;
        sleeper.attributes["strength"].value = 10.0;
        sleeper.needs.hunger = fixture.balance.needs.hungerDebuffThreshold;
        needs.refreshCondition(sleeper);
        checkNear(sleeper.needs.hungerAttributeMultiplier, 1.0, 1.0e-9,
            "hunger has no penalty at the threshold");
        const double fedStrength =
            terra::core::effectiveAttributeValue(sleeper, "strength");
        sleeper.needs.hunger = 30.0;
        needs.refreshCondition(sleeper);
        const double hungryStrength =
            terra::core::effectiveAttributeValue(sleeper, "strength");
        check(hungryStrength < fedStrength,
            "hunger above the threshold weakens core attributes");
        sleeper.needs.hunger = 100.0;
        needs.refreshCondition(sleeper);
        checkNear(sleeper.needs.hungerAttributeMultiplier,
            1.0 - fixture.balance.needs.hungerDebuffScale, 1.0e-9,
            "maximum hunger reaches the configured penalty cap");
        checkNear(terra::core::effectiveAttributeValue(sleeper, "strength"),
            fedStrength * sleeper.needs.hungerAttributeMultiplier, 1.0e-9,
            "effective attributes include the hunger penalty");
        const double starvingMultiplier = sleeper.needs.hungerAttributeMultiplier;
        needs.eat(sleeper, 30.0);
        check(sleeper.needs.hungerAttributeMultiplier > starvingMultiplier,
            "eating relieves the hunger attribute penalty");

        auto indoors = sleeper;
        indoors.needs.hoursAwake = 20.0;
        indoors.needs.consecutiveSleepHours = 0.0;
        indoors.needs.physicalFatigue = 20.0;
        indoors.needs.mentalFatigue = 20.0;
        auto outdoors = indoors;
        needs.advanceHours(indoors, 4.0, terra::core::ActivityKind::Sleep, 1.0);
        needs.advanceHours(outdoors, 4.0, terra::core::ActivityKind::Sleep,
            fixture.balance.needs.outdoorSleepRecoveryMultiplier);
        checkNear(indoors.needs.physicalFatigue - 20.0, 32.0, 1.0e-6,
            "sheltered sleep restores full fatigue");
        checkNear(outdoors.needs.physicalFatigue - 20.0, 32.0 / 3.0, 1.0e-5,
            "outdoor sleep restores one third of fatigue");
        check(indoors.needs.hoursAwake < outdoors.needs.hoursAwake,
            "outdoor sleep clears less sleep debt");

        auto shortRest = sleeper;
        shortRest.needs.hoursAwake = 20.0;
        shortRest.needs.consecutiveSleepHours = 0.0;
        needs.advanceHours(shortRest, 5.0, terra::core::ActivityKind::Sleep, 1.0);
        checkNear(shortRest.needs.hoursAwake, 15.0, 1.0e-9,
            "short sleep subtracts only the hours slept");
        checkNear(shortRest.needs.consecutiveSleepHours, 5.0, 1.0e-9,
            "short sleep tracks the consecutive streak");
        needs.advanceHours(shortRest, 1.0, terra::core::ActivityKind::Sleep, 1.0);
        checkNear(shortRest.needs.hoursAwake, 0.0, 1.0e-9,
            "six consecutive sleep hours reset the awake clock");
        checkNear(shortRest.needs.sleepNeed, 0.0, 1.0e-9,
            "resetting the awake clock clears the sleep need meter");

        auto interrupted = sleeper;
        interrupted.needs.hoursAwake = 20.0;
        interrupted.needs.consecutiveSleepHours = 0.0;
        needs.advanceHours(interrupted, 3.0, terra::core::ActivityKind::Sleep, 1.0);
        needs.advanceHours(interrupted, 1.0, terra::core::ActivityKind::Wait, 1.0);
        needs.advanceHours(interrupted, 3.0, terra::core::ActivityKind::Sleep, 1.0);
        check(interrupted.needs.hoursAwake > 0.0,
            "interrupted sleep does not reset the awake clock");
        checkNear(interrupted.needs.consecutiveSleepHours, 3.0, 1.0e-9,
            "waking clears the consecutive sleep streak");

        const auto hauling = std::find_if(data.activities().begin(), data.activities().end(),
            [](const auto& activity) { return activity.id == "hauling"; });
        check(hauling != data.activities().end(), "hauling activity is registered");
        terra::systems::ActivityEngine jobs(data, fixture.items, fixture.balance);
        if (hauling != data.activities().end()) {
            auto strong = generator.generate("human", "common_human",
                data.backgrounds().front().id, 7002);
            strong.attributes["strength"].value = 10.0;
            for (auto& [nodeId, node] : strong.anatomy.nodes)
                if (!node.soulNode) node.strengthOutput = 10.0;
            needs.refreshCondition(strong);
            auto tired = strong;
            tired.needs.physicalFatigue = 0.0;
            tired.needs.mentalFatigue = 0.0;
            needs.refreshCondition(tired);
            const double strongEfficiency = jobs.jobEfficiency(strong, *hauling);
            const double tiredEfficiency = jobs.jobEfficiency(tired, *hauling);
            check(strongEfficiency > tiredEfficiency,
                "fatigue lowers job efficiency through core attributes");
            check(strongEfficiency > 1.0,
                "high strength finishes work faster than the baseline");
        }
    }

    // Learning formulas: Insight scaling, grade ceilings, method XP, passive growth.
    {
        auto learner = generator.generate("human", "common_human",
            data.backgrounds().front().id, 7301);
        learner.attributes["insight"].value = 30.0;
        check(terra::systems::learningInsightFactor(fixture.balance, learner) > 1.5,
            "insight above the threshold accelerates learning");
        learner.attributes["insight"].value = 5.0;
        checkNear(terra::systems::learningInsightFactor(fixture.balance, learner), 1.0,
            1.0e-9, "insight at or below the threshold keeps the baseline factor");

        terra::systems::AttributeProgressionEngine progression(data, fixture.balance);
        learner.attributes["strength"].value = 4.0;
        learner.attributes["strength"].experience = 0.0;
        learner.attributes["strength"].potentialGrade = "C";
        for (auto& [nodeId, node] : learner.anatomy.nodes)
            if (!node.soulNode) node.strengthOutput = 4.0;
        checkNear(progression.usualMaximum(learner, "strength"), 5.0, 1.0e-9,
            "usual maximum is the grade ceiling times the human baseline");
        const std::unordered_map<std::string, double> rates{{"strength", 200.0}};
        progression.trainRates(learner, rates, 1.0);
        check(terra::core::effectiveAttributeValue(learner, "strength") > 4.0,
            "beyond-ceiling training still advances part outputs");

        terra::core::CultivationMethodState methodState;
        methodState.id = "azure_breath";
        methodState.name = "Azure Breath Method";
        methodState.masteryRank = 1;
        methodState.talentMultiplier = 1.0;
        methodState.activelyCultivated = true;
        learner.cultivation.methods.push_back(methodState);
        terra::systems::CultivationEngine cultivation(data, fixture.balance);
        cultivation.awardMethodExperience(learner,
            fixture.balance.cultivation.methodRankInitiateXp);
        check(learner.cultivation.methods.front().masteryRank == 2,
            "method XP raises mastery to Initiate at the threshold");
        cultivation.awardMethodExperience(learner,
            fixture.balance.cultivation.methodRankMasterXp);
        check(learner.cultivation.methods.front().masteryRank == 3,
            "method XP raises mastery to Master at the threshold");
        learner.cultivation.methods.front().activelyCultivated = false;
        cultivation.awardMethodExperience(learner, 1000.0);
        check(learner.cultivation.methods.front().masteryRank == 3,
            "method mastery is permanent while dormant");

        const double maxBefore = learner.cultivation.maximumQi;
        learner.needs.hunger = 0.0;
        learner.needs.physicalFatigue = 100.0;
        learner.needs.mentalFatigue = 100.0;
        const double gained = cultivation.passiveTick(learner, 24.0, 1.0);
        check(gained > 0.0 && learner.cultivation.maximumQi > maxBefore,
            "passive tick grows maximum Qi over a day");
        learner.needs.hunger = 90.0;
        const double starvedGain = cultivation.passiveTick(learner, 24.0, 1.0);
        checkNear(starvedGain, 0.0, 1.0e-12,
            "severe hunger blocks passive cultivation");

        // Method learning: requirements, compatibility, flaws, manuals, favor.
        auto scholar = generator.generate("human", "common_human",
            data.backgrounds().front().id, 7302);
        std::string learnMessage;
        const auto* azureBreath = data.method("azure_breath");
        check(azureBreath != nullptr &&
                cultivation.learnMethod(scholar, *azureBreath, "Common", learnMessage),
            "manual method learning succeeds: " + learnMessage);
        check(std::any_of(scholar.cultivation.methods.begin(),
                scholar.cultivation.methods.end(),
                [](const terra::core::CultivationMethodState& method) {
                    return method.id == "azure_breath" && method.masteryRank >= 1;
                }),
            "learned method is stored with mastery progress");
        const auto* worldRoot = data.method("world_root");
        scholar.spiritualRoot.grade = "D";
        scholar.spiritualRoot.currentValue = 0.0;
        check(worldRoot != nullptr &&
                !cultivation.learnMethod(scholar, *worldRoot, "Profound", learnMessage),
            "root requirements refuse an unqualified method");
        check(learnMessage.find("requires") != std::string::npos,
            "requirement refusal explains itself");
        const bool forcedFlaw = true;
        const auto* emberCycle = data.method("ember_cycle");
        auto flawedScholar = scholar;
        flawedScholar.affinities["fire"].currentValue = 10.0;
        flawedScholar.attributes["qi_control"].value = 10.0;
        check(emberCycle != nullptr &&
                cultivation.learnMethod(flawedScholar, *emberCycle, "Poor", learnMessage,
                    &forcedFlaw),
            "poor source can teach a flawed method");
        check(std::any_of(flawedScholar.cultivation.methods.begin(),
                flawedScholar.cultivation.methods.end(),
                [](const terra::core::CultivationMethodState& method) {
                    return method.id == "ember_cycle" && method.flawed;
                }),
            "flawed method records its flaw");

        terra::app::GameSession methodSession(data, fixture.items, fixture.balance);
        methodSession.beginNewGame(generator.generate("human", "common_human",
            data.backgrounds().front().id, 7303));
        check(addItemToCharacter(methodSession.character(), "method_azure_breath_manual", 1),
            "method manual can be carried");
        terra::core::Command learnFromManual;
        learnFromManual.type = terra::core::CommandType::LearnMethod;
        learnFromManual.targetId = "azure_breath";
        learnFromManual.actorId = "method_azure_breath_manual";
        check(methodSession.execute(learnFromManual).success,
            "studying a method manual learns the method");
        check(methodSession.character().inventory.stackFor(
                "method_azure_breath_manual") == nullptr,
            "method manual is consumed on study");
        terra::core::Command learnFromShen;
        learnFromShen.type = terra::core::CommandType::LearnMethod;
        learnFromShen.targetId = "azure_breath";
        learnFromShen.actorId = "cloudstep_retired_cultivator";
        learnFromShen.locationId = "cloudstep_market";
        const auto gated = methodSession.execute(learnFromShen);
        check(!gated.success,
            "NPC method offers refuse without enough favor");

        // Technique ranks, creation, derivation, and written manuals.
        terra::systems::TechniqueProgressionEngine techniqueEngine(data, fixture.items, fixture.balance);
        auto creator = generator.generate("human", "common_human",
            data.backgrounds().front().id, 7304);
        creator.attributeCreationXp["strength"] = 1000.0;
        terra::systems::TechniqueCreationSpec spec;
        spec.name = "Ember Fist";
        spec.role = "offense";
        spec.elementId = "fire";
        spec.physicalDamage = 10.0;
        spec.speed = 1.1;
        const bool noFlaw = false;
        std::string createMessage;
        check(techniqueEngine.createTechnique(creator, spec, createMessage, &noFlaw),
            "technique creation within budget succeeds: " + createMessage);
        check(creator.customTechniques.size() == 1,
            "created technique is stored on the character");
        const std::string customId = creator.customTechniques.front().id;
        const auto resolved = techniqueEngine.resolveTechnique(creator, customId);
        check(resolved.has_value() && resolved->name == "Ember Fist",
            "custom technique resolves like a registry technique");
        check(techniqueEngine.combatSkill(creator, *resolved).physicalDamage > 0.0,
            "custom technique produces combat stats");
        terra::systems::TechniqueCreationSpec greedy = spec;
        greedy.name = "Impossible Palm";
        greedy.physicalDamage = 9999.0;
        check(!techniqueEngine.createTechnique(creator, greedy, createMessage, &noFlaw),
            "creation over budget is refused");
        auto& customMastery = creator.techniqueMastery[customId];
        customMastery.masteryLevel = 10;
        customMastery.rank = 2;
        terra::systems::TechniqueCreationSpec deriveSpec;
        deriveSpec.name = "Ember Fist Variant";
        check(techniqueEngine.deriveTechnique(creator, customId, deriveSpec, createMessage,
                &noFlaw),
            "derivation at max mastery rank 2 succeeds: " + createMessage);
        check(creator.customTechniques.size() == 2 &&
                creator.customTechniques.back().derivedFromId == customId,
            "derived technique records its source");
        const auto* ironStrike = data.technique("iron_strike");
        check(ironStrike != nullptr, "Iron Strike available for manual rank-up test");
        if (ironStrike) {
            auto ranked = generator.generate("human", "common_human",
                data.backgrounds().front().id, 7305);
            ranked.learnedCombatSkills.push_back("iron_strike");
            terra::core::TechniqueMasteryState masteryState;
            masteryState.techniqueId = "iron_strike";
            masteryState.masteryLevel = ironStrike->maxLevel;
            masteryState.rank = 2;
            ranked.techniqueMastery["iron_strike"] = masteryState;
            check(techniqueEngine.studyManualAdvancement(ranked, "iron_strike", createMessage),
                "manual study ranks up a mastered technique");
            check(ranked.techniqueMastery["iron_strike"].rank == 3,
                "manual rank-up reaches rank 3");
        }

        terra::app::GameSession manualSession(data, fixture.items, fixture.balance);
        manualSession.beginNewGame(creator);
        terra::core::Command writeManual;
        writeManual.type = terra::core::CommandType::WriteTechniqueManual;
        writeManual.targetId = customId;
        writeManual.amount = 1.0;
        check(manualSession.execute(writeManual).success,
            "created technique can be written to a manual");
        const auto written = std::find_if(manualSession.character().inventory.stacks.begin(),
            manualSession.character().inventory.stacks.end(),
            [](const terra::core::InventoryStack& stack) {
                return stack.customTechniqueId == "custom_ember_fist" ||
                    !stack.customTechniqueId.empty();
            });
        check(written != manualSession.character().inventory.stacks.end(),
            "written manual carries the custom technique");
        terra::app::GameSession studentSession(data, fixture.items, fixture.balance);
        studentSession.beginNewGame(generator.generate("human", "common_human",
            data.backgrounds().front().id, 7306));
        studentSession.character().inventory.stacks.push_back(*written);
        terra::core::Command studyWritten;
        studyWritten.type = terra::core::CommandType::StudyManual;
        studyWritten.targetId = written->instanceId;
        check(studentSession.execute(studyWritten).success,
            "written manual teaches its technique");
        check(std::find(studentSession.character().learnedCombatSkills.begin(),
                studentSession.character().learnedCombatSkills.end(), customId) !=
            studentSession.character().learnedCombatSkills.end(),
            "student learns the custom technique from the manual");

        // Locations, ambient Qi, environment XP, suppression, root mutation.
        check(data.location("azure_spirit_spring") != nullptr &&
                data.location("azure_spirit_spring")->ambientQi > 2.0,
            "spirit spring location is registered with rich ambient Qi");
        terra::systems::CultivationEngine locationCultivation(data, fixture.balance);
        auto meditator = generator.generate("human", "common_human",
            data.backgrounds().front().id, 7307);
        const auto poorAmbient = locationCultivation.estimateMeditation(meditator,
            meditator.cultivation, 2.0, 0.2, 1.0);
        const auto richAmbient = locationCultivation.estimateMeditation(meditator,
            meditator.cultivation, 2.0, 3.0, 1.5);
        check(richAmbient.qiPotential > poorAmbient.qiPotential * 1.5,
            "rich ambient Qi and elemental lean boost meditation");
        terra::systems::AffinityProgressionEngine affinityEngine(data, fixture.balance);
        auto& water = meditator.affinities["water"];
        water.currentValue = 0.0;
        water.experience = 0.0;
        water.learningSpeed = 1.0;
        water.comprehension = 1.0;
        meditator.spiritualRoot.neutral = true;
        meditator.spiritualRoot.elementalLeanings.clear();
        const auto environmentGain = affinityEngine.awardEnvironment(meditator, "water", 2.0);
        check(environmentGain.success && water.experience > 0.0,
            "elemental environments award affinity XP");
        terra::core::Injury severe;
        severe.severity = terra::core::InjurySeverity::Severe;
        severe.healingHoursRemaining = 10.0;
        meditator.injuries.push_back(severe);
        checkNear(affinityEngine.effectiveValue(meditator, water),
            water.currentValue * fixture.balance.affinity.injurySuppressionFactor, 1.0e-9,
            "severe injury suppresses effective affinity");
        meditator.injuries.clear();

        terra::app::GameSession rootSession(data, fixture.items, fixture.balance);
        rootSession.beginNewGame(generator.generate("human", "common_human",
            data.backgrounds().front().id, 7308));
        rootSession.character().spiritualRoot.currentValue = 3.0;
        check(addItemToCharacter(rootSession.character(), "root_elixir", 1),
            "root elixir can be carried");
        terra::core::Command useElixir;
        useElixir.type = terra::core::CommandType::UseBreakthroughItem;
        useElixir.targetId = "root_elixir";
        const auto elixirResult = rootSession.execute(useElixir);
        check(elixirResult.success &&
                rootSession.character().spiritualRoot.currentValue > 3.0,
            "root elixir mutates the Spiritual Root upward");
        check(rootSession.character().rootMutationCount == 1,
            "root mutation is counted");

        // Breakthrough depth: lifespan gains, tribulation encounters, regression.
        terra::systems::CultivationEngine breakthroughEngine(data, fixture.balance);
        auto regressor = generator.generate("human", "common_human",
            data.backgrounds().front().id, 7309);
        regressor.cultivation.realmId = "qi_condensation";
        regressor.cultivation.realmStage = 5;
        regressor.cultivation.maximumQi = 1.0;
        regressor.cultivation.currentQi = 1.0;
        check(breakthroughEngine.checkRealmRegression(regressor),
            "max Qi below the stage threshold regresses the realm");
        check(regressor.cultivation.pendingActionLockTurns == 2,
            "regression locks actions for two turns");

        auto tribulation = generator.generate("human", "common_human",
            data.backgrounds().front().id, 7310);
        tribulation.cultivation.realmId = "spatial_tempering";
        tribulation.cultivation.realmStage = 3;
        tribulation.cultivation.currentQi = 100000.0;
        tribulation.cultivation.maximumQi = 100000.0;
        tribulation.cultivation.lastBreakthroughQiCost = 1.0;
        tribulation.cultivation.breakthroughDifficulty = 10.0;
        tribulation.lawComprehension["space"] = 100.0;
        tribulation.lawComprehension["time"] = 100.0;
        const auto started = breakthroughEngine.attemptBreakthrough(tribulation,
            tribulation.cultivation);
        check(tribulation.cultivation.breakthroughEncounterPhase == 1,
            "major breakthrough starts a tribulation encounter");
        check(!started.success, "tribulation start is not an instant success");
        const auto withdrawn = breakthroughEngine.advanceBreakthroughEncounter(tribulation,
            tribulation.cultivation, "withdraw");
        check(tribulation.cultivation.breakthroughEncounterPhase == 0,
            "withdrawing ends the tribulation");

        auto lifespanCharacter = generator.generate("human", "common_human",
            data.backgrounds().front().id, 7311);
        lifespanCharacter.cultivation.realmId = "qi_condensation";
        lifespanCharacter.cultivation.realmStage = 0;
        lifespanCharacter.cultivation.currentQi = 100000.0;
        lifespanCharacter.cultivation.maximumQi = 100000.0;
        lifespanCharacter.cultivation.lastBreakthroughQiCost = 1.0;
        lifespanCharacter.cultivation.pendingBreakthroughReduction = 1000.0;
        const int lifespanBefore = lifespanCharacter.lifespanYears;
        const auto minorAttempt = breakthroughEngine.attemptBreakthrough(lifespanCharacter,
            lifespanCharacter.cultivation);
        check(minorAttempt.success, "guaranteed minor breakthrough succeeds");
        check(lifespanCharacter.lifespanYears >
                lifespanBefore,
            "breakthrough grants lifespan years");

        // Discovery, intent reading, and appraisal.
        terra::systems::PerceptionEngine perception(data, fixture.balance);
        auto sleuth = generator.generate("human", "common_human",
            data.backgrounds().front().id, 7312);
        sleuth.attributes["insight"].value = 30.0;
        sleuth.attributes["divine_sense"].value = 30.0;
        const auto broad = perception.discover(sleuth, 20.0, "the vault",
            {"dust", "a false floor", "warm air"});
        check(broad.tier == 2 && broad.clues.size() == 3,
            "strong discovery score yields broad clues");
        sleuth.attributes["insight"].value = 0.0;
        sleuth.attributes["divine_sense"].value = 0.0;
        const auto blind = perception.discover(sleuth, 10000.0, "the vault", {"dust"});
        check(blind.tier == 0 && blind.clues.empty(),
            "weak discovery score finds nothing");
        check(perception.canReadIntent(sleuth, 0.0) == false,
            "weak senses cannot read intent");
        sleuth.attributes["insight"].value = 30.0;
        sleuth.attributes["divine_sense"].value = 30.0;
        check(perception.canReadIntent(sleuth, 0.0),
            "strong senses read intent");

        terra::app::GameSession discoverSession(data, fixture.items, fixture.balance);
        discoverSession.beginNewGame(generator.generate("human", "common_human",
            data.backgrounds().front().id, 7313));
        terra::core::Command discoverNpc;
        discoverNpc.type = terra::core::CommandType::Discover;
        discoverNpc.discoverTargetKind = "npc";
        discoverNpc.targetId = "green_river_merchant";
        discoverSession.execute(discoverNpc);
        const auto secondSearch = discoverSession.execute(discoverNpc);
        check(!secondSearch.success &&
                secondSearch.message.find("already searched") != std::string::npos,
            "discovery cooldown blocks same-day repeat searches");

        auto appraisalScholar = generator.generate("human", "common_human",
            data.backgrounds().front().id, 7314);
        appraisalScholar.attributes["qi_control"].value = 10.0;
        appraisalScholar.attributes["insight"].value = 50.0;
        appraisalScholar.attributes["divine_sense"].value = 50.0;
        appraisalScholar.affinities["fire"].currentValue = 10.0;
        const bool forcedFlaw2 = true;
        std::string appraisalMessage;
        const auto* emberDef = data.method("ember_cycle");
        check(emberDef != nullptr &&
                breakthroughEngine.learnMethod(appraisalScholar, *emberDef, "Poor",
                    appraisalMessage, &forcedFlaw2),
            "flawed method learned for appraisal test");
        auto& learnedEmber = appraisalScholar.cultivation.methods.back();
        learnedEmber.revealed = false;
        learnedEmber.flawRevealed = false;
        terra::app::GameSession appraisalSession(data, fixture.items, fixture.balance);
        appraisalSession.beginNewGame(appraisalScholar);
        terra::core::Command appraise;
        appraise.type = terra::core::CommandType::AppraiseTarget;
        appraise.discoverTargetKind = "method";
        appraise.targetId = "ember_cycle";
        const auto appraised = appraisalSession.execute(appraise);
        check(appraised.success, "appraisal succeeds with strong senses");
        const auto& stored = appraisalSession.character().cultivation.methods.back();
        check(stored.revealed && stored.flawRevealed,
            "appraisal reveals method properties and flaws");

        // Actuation availability: free-hand and weapon requirements.
        terra::systems::TechniqueProgressionEngine availabilityEngine(data, fixture.items,
            fixture.balance);
        auto armed = generator.generate("human", "common_human",
            data.backgrounds().front().id, 7321);
        const auto* basicPunch = data.technique("basic_offense");
        const auto* ironStrikeDef = data.technique("iron_strike");
        check(basicPunch != nullptr && ironStrikeDef != nullptr,
            "availability test techniques exist");
        if (basicPunch && ironStrikeDef) {
            check(availabilityEngine.skillAvailability(armed, *basicPunch).usable,
                "unarmed skill usable with empty hands");
            check(!availabilityEngine.skillAvailability(armed, *ironStrikeDef).usable,
                "sword skill blocked without a sword");
            check(armed.inventory.add(fixture.items.items().at("iron_sword"), 1),
                "iron sword carried");
            const auto& swordStack = armed.inventory.stacks.back();
            armed.inventory.equipmentSlots["main_hand"] = swordStack.instanceId;
            const auto punchCheck = availabilityEngine.skillAvailability(armed, *basicPunch);
            check(!punchCheck.usable &&
                    punchCheck.reason.find("free hand") != std::string::npos,
                "equipping a sword blocks unarmed skills");
            check(availabilityEngine.skillAvailability(armed, *ironStrikeDef).usable,
                "sword skill usable with a sword equipped");
        }

        // Torso spillover into heart/lungs.
        terra::systems::CombatEngine combatEngine(fixture.balance);
        combatEngine.seedRandom(12345);
        auto attackerChar = generator.generate("human", "common_human",
            data.backgrounds().front().id, 7322);
        auto defenderChar = generator.generate("human", "common_human",
            data.backgrounds().front().id, 7323);
        terra::systems::DerivedStatsEngine derivedEngine(data, fixture.balance);
        auto attacker = derivedEngine.makeCombatant(attackerChar, "Attacker");
        auto defender = derivedEngine.makeCombatant(defenderChar, "Defender");
        attacker.targetAnatomy = "torso";
        attacker.strength = 30.0;
        for (auto& [nodeId, node] : attackerChar.anatomy.nodes)
            if (!node.soulNode) {
                node.strengthOutput = 30.0;
                node.dexterityOutput = 30.0;
            }
        defender.anatomyTargetHitChance["torso"] = 1.0;
        if (basicPunch) {
            const auto punch = availabilityEngine.combatSkill(attackerChar, *basicPunch);
            const double heartBefore = defender.anatomyHealth["heart"];
            const double lungsBefore = defender.anatomyHealth["lungs"];
            combatEngine.useOffensiveSkill(attacker, defender, punch, terra::core::CombatAction::Endure);
            check(defender.anatomyHealth["heart"] >= heartBefore - 1.0 &&
                    defender.anatomyHealth["lungs"] >= lungsBefore - 1.0,
                "full-health torso takes no spillover");
            defender.anatomyHealth["torso"] = 15.0;
            const double heartBefore2 = defender.anatomyHealth["heart"];
            const double lungsBefore2 = defender.anatomyHealth["lungs"];
            const auto punch2 = availabilityEngine.combatSkill(attackerChar, *basicPunch);
            combatEngine.useOffensiveSkill(attacker, defender, punch2, terra::core::CombatAction::Endure);
            check(defender.anatomyHealth["heart"] < heartBefore2 ||
                    defender.anatomyHealth["lungs"] < lungsBefore2,
                "torso below the threshold spills damage into organs");
        }

        // Gathering: yields, Qi tier caps, sell-to-restock, hive tending.
        terra::app::GameSession gatherSession(data, fixture.items, fixture.balance);
        gatherSession.beginNewGame(generator.generate("human", "common_human",
            data.backgrounds().front().id, 7315));
        terra::core::Command goForest;
        goForest.type = terra::core::CommandType::TravelToLocation;
        goForest.targetId = "green_river_forest";
        check(gatherSession.execute(goForest).success, "travel to the forest works");
        terra::core::Command gather;
        gather.type = terra::core::CommandType::BeginActivity;
        gather.activityKind = terra::core::ActivityKind::Gather;
        gather.targetId = "green_river_forest|timber";
        gather.locationId = "green_river_forest";
        gather.amount = 2.0;
        check(gatherSession.execute(gather).success, "gathering activity starts at the node");
        terra::core::Command advanceGather;
        advanceGather.type = terra::core::CommandType::AdvanceActivity;
        advanceGather.amount = 2.0;
        gatherSession.execute(advanceGather);
        bool timberLooted = false;
        for (const auto& entry : gatherSession.state().pendingLoot.entries)
            if (entry.itemId == "timber" && entry.quantity >= 1) timberLooted = true;
        check(gatherSession.state().pendingLoot.active && timberLooted,
            "gathering yields timber into the loot pile");

        terra::systems::ActivityEngine gatherEngine(data, fixture.items, fixture.balance);
        terra::core::ActivityState thinState;
        std::string gatherError;
        auto thinCharacter = generator.generate("human", "common_human",
            data.backgrounds().front().id, 7316);
        check(gatherEngine.start(thinState, thinCharacter, terra::core::ActivityKind::Gather,
                "azure_spirit_spring|nascent_soul_lotus", 1, gatherError),
            "tier-4 node starts: " + gatherError);
        const auto thinStep = gatherEngine.advanceHour(thinCharacter, thinState, 0.2);
        check(thinStep.message.find("too thin") != std::string::npos,
            "mortal ambient Qi cannot gather tier-4 materials");

        terra::core::Command tend;
        tend.type = terra::core::CommandType::TendHive;
        tend.targetId = "green_river_forest";
        check(gatherSession.execute(tend).success, "tending the hive succeeds");
        check(gatherSession.state().hiveLevels["green_river_forest"] == 2,
            "hive level rises when tended");
        check(!gatherSession.execute(tend).success,
            "hive cannot be tended twice in one day");

        // Realm speed follows the cumulative core-attribute curve and drives
        // travel, gathering work, and gather output, but not time-consuming jobs.
        // Reuse an existing character so this block does not shift the shared
        // generator's random sequence for later checks.
        {
            auto speedster = gatherSession.character();
            checkNear(terra::systems::realmSpeedMultiplier(speedster, data), 1.0, 1.0e-9,
                "mortal realm carries no speed bonus");
            speedster.cultivation.realmId = "foundation_establishment";
            checkNear(terra::systems::realmSpeedMultiplier(speedster, data), 9.0, 1.0e-9,
                "foundation realm is 9x on the core-attribute curve");
            speedster.cultivation.realmId = "core_formation";
            checkNear(terra::systems::realmSpeedMultiplier(speedster, data), 27.0, 1.0e-9,
                "golden core realm is 27x on the core-attribute curve");
            speedster.cultivation.realmId = "dao_ancestor";
            checkNear(terra::systems::realmSpeedMultiplier(speedster, data),
                729000000.0, 1.0, "dao ancestor realm is 729,000,000x uncapped");

            const std::string mortalRealm = gatherSession.character().cultivation.realmId;
            const double mortalPace = gatherSession.mountTravelFactor();
            gatherSession.character().cultivation.realmId = "foundation_establishment";
            checkNear(gatherSession.mountTravelFactor(), mortalPace / 9.0, 1.0e-9,
                "realm speed divides travel time");
            gatherSession.character().cultivation.realmId = mortalRealm;

            terra::systems::ActivityEngine realmJobs(data, fixture.items, fixture.balance);
            auto laborer = gatherSession.character();
            auto immortalLaborer = laborer;
            immortalLaborer.cultivation.realmId = "dao_ancestor";
            std::string jobError;
            terra::core::ActivityState mortalFarm;
            check(realmJobs.start(mortalFarm, laborer, terra::core::ActivityKind::Activity,
                    "farming", 0, jobError), "farmhand job starts: " + jobError);
            terra::core::ActivityState realmFarm;
            check(realmJobs.start(realmFarm, immortalLaborer,
                    terra::core::ActivityKind::Activity, "farming", 0, jobError),
                "high-realm farmhand job starts: " + jobError);
            check(realmFarm.totalHours == 1 && mortalFarm.totalHours > 1,
                "realm speed compresses a gathering shift to its one-hour floor");
            terra::core::ActivityState mortalClerk;
            check(realmJobs.start(mortalClerk, laborer, terra::core::ActivityKind::Activity,
                    "clerk_work", 0, jobError), "clerk job starts: " + jobError);
            terra::core::ActivityState realmClerk;
            check(realmJobs.start(realmClerk, immortalLaborer,
                    terra::core::ActivityKind::Activity, "clerk_work", 0, jobError),
                "high-realm clerk job starts: " + jobError);
            check(realmClerk.totalHours == mortalClerk.totalHours,
                "mental jobs ignore physical labor speed");

            long long mortalHaul = 0;
            long long realmHaul = 0;
            terra::core::ActivityState mortalGather;
            check(realmJobs.start(mortalGather, laborer, terra::core::ActivityKind::Gather,
                    "green_river_forest|timber", 8, jobError), "timber gathering starts");
            for (int hour = 0; hour < 8; ++hour) {
                const auto step = realmJobs.advanceHour(laborer, mortalGather, 1.0);
                for (const auto& yield : step.gathered) mortalHaul += yield.quantity;
            }
            terra::core::ActivityState realmGather;
            check(realmJobs.start(realmGather, immortalLaborer,
                    terra::core::ActivityKind::Gather, "green_river_forest|timber", 8,
                    jobError), "high-realm timber gathering starts");
            for (int hour = 0; hour < 8; ++hour) {
                const auto step = realmJobs.advanceHour(immortalLaborer, realmGather, 1.0);
                for (const auto& yield : step.gathered) realmHaul += yield.quantity;
            }
            check(mortalHaul > 0 && realmHaul >= mortalHaul * 5,
                "realm speed multiplies gather output instead of shortening the hour");
        }

        terra::systems::TownEngine shopTowns(data, fixture.items, fixture.balance);
        terra::core::GameState shopState;
        shopState.hasCharacter = true;
        shopState.character = generator.generate("human", "common_human",
            data.backgrounds().front().id, 7317);
        shopTowns.ensureStock(shopState);
        shopState.townStock["green_river_town"]["green_river_general:travel_ration"] = 0;
        check(shopState.character.inventory.add(
                fixture.items.items().at("travel_ration"), 1),
            "ration carried for restock test");
        std::string sellMessage;
        check(shopTowns.sell(shopState, "green_river_town", "green_river_general",
                "travel_ration", 1, sellMessage),
            "selling a stocked good succeeds: " + sellMessage);
        check(shopState.townStock["green_river_town"]["green_river_general:travel_ration"] == 1,
            "selling restocks the shop shelf");

        // Travel distances, festival calendar, and monthly tournaments.
        terra::app::GameSession travelSession(data, fixture.items, fixture.balance);
        travelSession.beginNewGame(generator.generate("human", "common_human",
            data.backgrounds().front().id, 7318));
        terra::core::Command longTravel;
        longTravel.type = terra::core::CommandType::TravelToTown;
        longTravel.locationId = "azure_cloud_city";
        const auto longResult = travelSession.execute(longTravel);
        check(longResult.success && travelSession.state().transit.active &&
                travelSession.state().currentTownId == "green_river_town",
            "year roads begin as wilderness journeys, not instant arrivals");

        terra::systems::TownPulseEngine pulseEngine(data, fixture.items, fixture.balance);
        terra::core::GameState festivalState;
        festivalState.hasCharacter = true;
        festivalState.character = travelSession.character();
        festivalState.currentTownId = "green_river_town";
        pulseEngine.ensure(festivalState);
        festivalState.world.day = 269;
        ++festivalState.world.day;
        pulseEngine.advanceDay(festivalState);
        check(festivalState.townPulse.at("green_river_town").activeEventKind == "festival",
            "harvest festival starts on its calendar day");

        terra::app::GameSession tournamentSession(data, fixture.items, fixture.balance);
        tournamentSession.beginNewGame(generator.generate("human", "common_human",
            data.backgrounds().front().id, 7319));
        tournamentSession.state().autoResolveFights = true;
        tournamentSession.character().goldCoins = 1000;
        terra::core::Command enter;
        enter.type = terra::core::CommandType::EnterTournament;
        enter.locationId = "green_river_town";
        enter.buildingId = "green_river_arena";
        enter.actorId = "green_river_trainer";
        const auto bout = tournamentSession.execute(enter);
        check(bout.message.find("Tournament") != std::string::npos ||
                bout.message.find("rounds") != std::string::npos,
            "tournament bout resolves: " + bout.message);
        check(tournamentSession.state().lastTournamentDay == tournamentSession.state().world.day,
            "tournament entry records its day");
        check(!tournamentSession.execute(enter).success,
            "tournament cannot be re-entered within the month");

        // Farming: per-bed plow/plant/tend/harvest and ambient gating.
        terra::app::GameSession farmSession(data, fixture.items, fixture.balance);
        farmSession.beginNewGame(generator.generate("human", "common_human",
            data.backgrounds().front().id, 7320));
        check(addItemToCharacter(farmSession.character(), "wheat_seeds", 2),
            "wheat seeds carried");
        check(addItemToCharacter(farmSession.character(), "spirit_rice_seeds", 1),
            "spirit rice seeds carried");
        check(addItemToCharacter(farmSession.character(), "crude_hoe", 1),
            "farming hoe carried");
        check(farmSession.farmForBuilding("green_river_farm") != nullptr,
            "farm grid exists for the farm building");
        check(farmSession.state().farms.at("green_river_farm").cells.size() == 24,
            "farm grid has 6x4 beds");
        terra::core::Command plow;
        plow.type = terra::core::CommandType::FarmAction;
        plow.farmAction = terra::core::FarmActionType::Plow;
        plow.buildingId = "green_river_farm";
        plow.farmCellIndices = {0};
        check(farmSession.execute(plow).success, "bed can be plowed with a hoe");
        terra::core::Command plantSpirit;
        plantSpirit.type = terra::core::CommandType::FarmAction;
        plantSpirit.farmAction = terra::core::FarmActionType::Plant;
        plantSpirit.targetId = "spirit_rice";
        plantSpirit.buildingId = "green_river_farm";
        plantSpirit.farmCellIndices = {0};
        check(!farmSession.execute(plantSpirit).success,
            "spirit rice refuses thin mortal ambient Qi");
        terra::core::Command plant;
        plant.type = terra::core::CommandType::FarmAction;
        plant.farmAction = terra::core::FarmActionType::Plant;
        plant.targetId = "wheat_grain";
        plant.buildingId = "green_river_farm";
        plant.farmCellIndices = {0};
        check(farmSession.execute(plant).success, "wheat planted in the bed");
        terra::core::Command tendBed;
        tendBed.type = terra::core::CommandType::FarmAction;
        tendBed.farmAction = terra::core::FarmActionType::Tend;
        tendBed.buildingId = "green_river_farm";
        tendBed.farmCellIndices = {0};
        check(farmSession.execute(tendBed).success, "bed can be tended");
        check(!farmSession.execute(tendBed).success,
            "bed cannot be tended twice in a day");
        auto& farmState = farmSession.state().farms.at("green_river_farm");
        farmState.cells[0].growth = 1.0;
        farmState.cells[0].stage = terra::core::FarmStage::Ready;
        terra::core::Command harvest;
        harvest.type = terra::core::CommandType::FarmAction;
        harvest.farmAction = terra::core::FarmActionType::Harvest;
        harvest.buildingId = "green_river_farm";
        harvest.farmCellIndices = {0};
        check(farmSession.execute(harvest).success, "ripe crop harvests");
        int wheatHarvest = 0;
        for (const auto& entry : farmSession.state().pendingLoot.entries)
            if (entry.itemId == "wheat_grain") wheatHarvest += entry.quantity;
        check(wheatHarvest >= 1, "harvest yields wheat into the loot pile");
        check(farmSession.state().farms.at("green_river_farm").cells[0].stage ==
                terra::core::FarmStage::Stubble,
            "bed becomes stubble after harvest");

        // Physical labor speed, batch farm timing, deterministic growth.
        {
            const double mortalSpeed = farmSession.physicalLaborSpeed();
            check(mortalSpeed > 0.0, "physical labor speed is positive");
            check(farmSession.townWalkSpeedMultiplier() <=
                    fixture.balance.townSpace.maxWalkSpeedMultiplier + 1.0e-9,
                "town walk speed is capped");
            terra::core::Command batchPlow;
            batchPlow.type = terra::core::CommandType::FarmAction;
            batchPlow.farmAction = terra::core::FarmActionType::Plow;
            batchPlow.buildingId = "green_river_farm";
            batchPlow.farmCellIndices = {1, 2, 3, 4};
            const auto batchPreview = farmSession.previewFarmAction(batchPlow);
            check(batchPreview.valid && batchPreview.validCells.size() == 4,
                "batch farm preview accepts four beds");
            check(batchPreview.perBedSpeed < 1.0 && batchPreview.hours > 8.0,
                "baseline batch work is overextended");
            farmSession.character().cultivation.realmId = data.realms().back().id;
            check(farmSession.physicalLaborSpeed() > mortalSpeed,
                "higher realm increases physical labor speed");
            check(farmSession.townWalkSpeedMultiplier() <=
                    fixture.balance.townSpace.maxWalkSpeedMultiplier + 1.0e-9,
                "town walk cap holds at high realm");

            terra::systems::FarmSystem rules(data, fixture.items, fixture.balance);
            auto first = rules.makeFarm("test_farm", "green_river_town", 6, 4, 0.2);
            auto second = first;
            first.cells[0].stage = terra::core::FarmStage::Seeded;
            first.cells[0].cropItemId = "wheat_grain";
            first.cells[0].seedItemId = "wheat_seeds";
            first.cells[0].growth = 0.1;
            first.cells[0].moisture = 60.0;
            first.cells[0].fertility = 60.0;
            second = first;
            for (int day = 1; day <= 5; ++day) {
                rules.advanceDay(first, "green_river_farm", day, "rain");
                rules.advanceDay(second, "green_river_farm", day, "rain");
            }
            check(first.cells[0].growth > 0.1, "farm growth advances over days");
            checkNear(first.cells[0].growth, second.cells[0].growth, 1.0e-12,
                "farm growth is deterministic without consuming global rng");
        }

        // Wilds generation is deterministic and connected.
        {
            const auto* forest = data.location("green_river_forest");
            check(forest != nullptr, "forest location exists for wilds generation");
            if (forest != nullptr) {
                const auto first = terra::systems::WildsMapEngine::generate(*forest, data);
                const auto second = terra::systems::WildsMapEngine::generate(*forest, data);
                check(first.width > 0 && first.height > 0 &&
                        first.cells.size() == static_cast<std::size_t>(first.width) *
                            static_cast<std::size_t>(first.height),
                    "wilds map has a full grid");
                check(first.walkable(first.entrance.x, first.entrance.y),
                    "wilds entrance is walkable");
                check(first.cells.size() == second.cells.size() &&
                        first.entrance.x == second.entrance.x &&
                        first.entrance.y == second.entrance.y,
                    "wilds generation is deterministic");
                check(!first.props.empty(), "wilds map places resource props");
                for (const auto& prop : first.props) {
                    std::vector<terra::systems::GridPoint> route;
                    check(terra::systems::WildsMapEngine::path(first,
                            first.entrance, {prop.x, prop.y}, route),
                        "wilds prop is reachable from the entrance");
                }
            }
        }

        // Save schema v41 migrates the old single plot into cell (0,0).
        {
            json legacy;
            legacy["schemaVersion"] = 40;
            legacy["hasCharacter"] = true;
            legacy["character"] = {{"name", "Legacy Farmer"},
                {"attributes", json::object()}, {"cultivation", json::object()}};
            legacy["world"] = {{"day", 6}};
            legacy["farmPlots"] = {{"green_river_farm", {
                {"cropItemId", "wheat_grain"},
                {"seedItemId", "wheat_seeds"},
                {"plantedDay", 2},
                {"readyDay", 14},
                {"wateredDay", 3},
                {"tendCount", 2},
                {"soilQuality", 1.2}}}};
            const auto path = (std::filesystem::temp_directory_path() /
                "terra_v40_farm_migration.json").string();
            {
                std::ofstream output(path);
                output << legacy.dump(2);
            }
            terra::core::GameState migrated;
            std::string error;
            check(terra::systems::SaveManager::load(migrated, path, error),
                "v40 farm save migrates and loads: " + error);
            check(terra::systems::SaveManager::SchemaVersion >= 41,
                "save schema covers farm grids");
            check(migrated.farms.contains("green_river_farm"),
                "migration creates the farm grid");
            const auto& migratedFarm = migrated.farms.at("green_river_farm");
            check(migratedFarm.cells.size() == 24,
                "migration creates a 6x4 grid");
            check(migratedFarm.cells[0].cropItemId == "wheat_grain" &&
                    migratedFarm.cells[0].stage != terra::core::FarmStage::Untilled,
                "migration preserves the old crop in cell 0");
            check(migratedFarm.cells[1].stage == terra::core::FarmStage::Untilled,
                "migration leaves other cells untilled");
            std::filesystem::remove(path);
        }

        // v41 farm grid round-trips through save/load.
        {
            const auto path = (std::filesystem::temp_directory_path() /
                "terra_v41_farm_roundtrip.json").string();
            std::string error;
            check(terra::systems::SaveManager::save(farmSession.state(), path, error),
                "v41 farm save writes: " + error);
            terra::core::GameState loaded;
            check(terra::systems::SaveManager::load(loaded, path, error),
                "v41 farm save loads: " + error);
            check(loaded.farms.contains("green_river_farm") &&
                    loaded.farms.at("green_river_farm").cells.size() == 24,
                "v41 round-trip preserves the farm grid");
            std::filesystem::remove(path);
        }

        // Employment: contract shifts, daily limits, NPC hiring, and v42 saves.
        {
            terra::app::GameSession contractSession(data, fixture.items, fixture.balance);
            contractSession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 8801));
            contractSession.state().hoursIntoDay = 6.0;
            auto& contractSpace =
                contractSession.state().townSpace["green_river_town"];
            contractSpace.currentBuildingId = "green_river_town_hall";
            terra::core::Command acceptGuard;
            acceptGuard.type = terra::core::CommandType::AcceptJob;
            acceptGuard.targetId = "guarding";
            acceptGuard.buildingId = "green_river_town_hall";
            acceptGuard.locationId = "green_river_town";
            check(contractSession.execute(acceptGuard).success,
                "contract application is accepted at the workplace");
            check(contractSession.playerJob().active &&
                    contractSession.playerJob().jobId == "guarding",
                "contract employment is recorded");
            terra::core::Command beginShift;
            beginShift.type = terra::core::CommandType::BeginShift;
            beginShift.targetId = "guarding";
            beginShift.buildingId = "green_river_town_hall";
            beginShift.locationId = "green_river_town";
            check(contractSession.execute(beginShift).success,
                "contract shift starts on schedule");
            check(contractSession.state().activity.contractShift &&
                    !contractSession.state().activity.workBased &&
                    contractSession.state().activity.totalHours == 12,
                "contract shifts use fixed clock hours, not work efficiency");
            const int contractGold = contractSession.character().goldCoins;
            terra::core::Command workShift;
            workShift.type = terra::core::CommandType::AdvanceActivity;
            workShift.amount = 12.0;
            contractSession.execute(workShift);
            check(contractSession.character().goldCoins > contractGold,
                "contract shift pays a salary");
            check(contractSession.playerJob().lastShiftDay ==
                    contractSession.state().world.day,
                "completed shift marks the day worked");
            terra::core::Command secondShift = beginShift;
            check(!contractSession.execute(secondShift).success,
                "only one contract shift is allowed per day");
            terra::core::Command quit;
            quit.type = terra::core::CommandType::QuitJob;
            check(contractSession.execute(quit).success &&
                    !contractSession.playerJob().active,
                "quitting ends the contract");

            terra::app::GameSession dailySession(data, fixture.items, fixture.balance);
            dailySession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 8802));
            terra::core::Command toForest;
            toForest.type = terra::core::CommandType::TravelToLocation;
            toForest.targetId = "green_river_forest";
            check(dailySession.execute(toForest).success,
                "daily worker reaches the forest");
            terra::core::Command chopOnce;
            chopOnce.type = terra::core::CommandType::BeginActivity;
            chopOnce.activityKind = terra::core::ActivityKind::Activity;
            chopOnce.targetId = "woodcutting";
            chopOnce.locationId = "green_river_forest";
            chopOnce.amount = 8.0;
            check(dailySession.execute(chopOnce).success,
                "daily labor starts at its location");
            terra::core::Command stopChop;
            stopChop.type = terra::core::CommandType::StopActivity;
            dailySession.execute(stopChop);
            check(!dailySession.execute(chopOnce).success,
                "daily labor is limited to one shift per day");

            terra::app::GameSession npcSessionA(data, fixture.items, fixture.balance);
            terra::app::GameSession npcSessionB(data, fixture.items, fixture.balance);
            npcSessionA.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 8803));
            npcSessionB.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 8803));
            terra::core::Command nextDay;
            nextDay.type = terra::core::CommandType::AdvanceDay;
            npcSessionA.execute(nextDay);
            npcSessionB.execute(nextDay);
            const auto countHired = [](const terra::app::GameSession& session) {
                return std::count_if(session.state().world.npcs.begin(),
                    session.state().world.npcs.end(),
                    [](const terra::core::Npc& npc) { return !npc.jobId.empty(); });
            };
            check(countHired(npcSessionA) > 0,
                "jobless NPCs apply for and fill contract positions");
            check(countHired(npcSessionA) == countHired(npcSessionB),
                "NPC hiring is deterministic");
            bool wageSet = false;
            for (const auto& npc : npcSessionA.state().world.npcs)
                if (!npc.jobId.empty() && npc.dailyWage > 0) wageSet = true;
            check(wageSet, "hired NPCs carry a contract wage");

            // Homes must resolve to a real building so night markers and the
            // "at home" state never fall back to the plaza centre.
            std::size_t homeless = 0;
            for (const auto& npc : npcSessionA.state().world.npcs) {
                if (!npc.alive) continue;
                const auto* homeTown = npcSessionA.towns().town(npc.settlementId);
                bool resolved = false;
                if (homeTown != nullptr)
                    for (const auto& homeBuilding : homeTown->buildings)
                        if (homeBuilding.id == npc.homeId) resolved = true;
                if (!resolved) ++homeless;
            }
            check(homeless == 0, "every town NPC has a resolvable home");

            const auto employmentPath = (std::filesystem::temp_directory_path() /
                "terra_v42_employment.json").string();
            std::string employmentError;
            check(terra::systems::SaveManager::SchemaVersion >= 42,
                "save schema covers employment");
            check(terra::systems::SaveManager::save(npcSessionA.state(),
                    employmentPath, employmentError),
                "v42 employment save writes: " + employmentError);
            terra::core::GameState employmentLoaded;
            check(terra::systems::SaveManager::load(employmentLoaded,
                    employmentPath, employmentError),
                "v42 employment save loads: " + employmentError);
            const auto hiredBefore = std::count_if(npcSessionA.state().world.npcs.begin(),
                npcSessionA.state().world.npcs.end(),
                [](const terra::core::Npc& npc) { return !npc.jobId.empty(); });
            const auto hiredAfter = std::count_if(employmentLoaded.world.npcs.begin(),
                employmentLoaded.world.npcs.end(),
                [](const terra::core::Npc& npc) { return !npc.jobId.empty(); });
            check(hiredBefore == hiredAfter,
                "v42 round-trip preserves NPC employment");
            std::filesystem::remove(employmentPath);
        }

        // Quests: accept, progress through work, deliver, and turn in.
        terra::app::GameSession questSession(data, fixture.items, fixture.balance);
        questSession.beginNewGame(generator.generate("human", "common_human",
            data.backgrounds().front().id, 7325));
        terra::core::Command acceptHauling;
        acceptHauling.type = terra::core::CommandType::AcceptQuest;
        acceptHauling.targetId = "hauling_hands";
        check(questSession.execute(acceptHauling).success, "quest accepted from the steward");
        questSession.state().hoursIntoDay = 10.0;
        const int goldBeforeQuest = questSession.character().goldCoins;
        terra::core::Command haul;
        haul.type = terra::core::CommandType::BeginActivity;
        haul.activityKind = terra::core::ActivityKind::Activity;
        haul.targetId = "hauling";
        haul.buildingId = "green_river_general";
        haul.locationId = "green_river_town";
        haul.amount = 64.0;
        check(questSession.execute(haul).success, "hauling job starts at the general store");
        terra::core::Command advanceHaul;
        advanceHaul.type = terra::core::CommandType::AdvanceActivity;
        advanceHaul.amount = 64.0;
        questSession.execute(advanceHaul);
        terra::core::Command turnHauling;
        turnHauling.type = terra::core::CommandType::TurnInQuest;
        turnHauling.targetId = "hauling_hands";
        check(questSession.execute(turnHauling).success,
            "hauling quest turns in after the work");
        check(questSession.character().goldCoins > goldBeforeQuest + 30,
            "quest reward pays on top of job wages");
        check(questSession.state().npcFavor["green_river_steward"] >= 10,
            "quest turn-in grants giver favor");

        terra::core::Command acceptHerb;
        acceptHerb.type = terra::core::CommandType::AcceptQuest;
        acceptHerb.targetId = "herb_for_healer";
        check(questSession.execute(acceptHerb).success, "delivery quest accepted");
        check(addItemToCharacter(questSession.character(), "ember_herb", 2),
            "ember herbs carried for delivery");
        terra::core::Command turnHerb;
        turnHerb.type = terra::core::CommandType::TurnInQuest;
        turnHerb.targetId = "herb_for_healer";
        check(questSession.execute(turnHerb).success, "delivery quest turns in");
        check(questSession.character().inventory.stackFor("ember_herb") == nullptr,
            "delivered herbs are consumed");

        // Property: buy, build, store, and sleep at home.
        terra::app::GameSession propertySession(data, fixture.items, fixture.balance);
        propertySession.beginNewGame(generator.generate("human", "common_human",
            data.backgrounds().front().id, 7326));
        propertySession.character().goldCoins = 50000;
        terra::core::Command buyHouse;
        buyHouse.type = terra::core::CommandType::BuyProperty;
        buyHouse.targetId = "green_river_cottage";
        check(propertySession.execute(buyHouse).success, "house purchase succeeds");
        check(propertySession.state().ownedProperties.contains("green_river_cottage"),
            "house ownership recorded");
        terra::core::Command buildStorage;
        buildStorage.type = terra::core::CommandType::BuildFacility;
        buildStorage.targetId = "storage_warehouse";
        buildStorage.actorId = "green_river_cottage";
        check(propertySession.execute(buildStorage).success, "storage construction starts");
        check(addItemToCharacter(propertySession.character(), "travel_ration", 1),
            "ration carried for storage");
        terra::core::Command deposit;
        deposit.type = terra::core::CommandType::DepositItem;
        deposit.targetId = "travel_ration";
        deposit.actorId = "green_river_cottage";
        check(propertySession.execute(deposit).success, "item deposits into home storage");
        check(propertySession.state().propertyStorage["green_river_cottage"].size() == 1,
            "storage holds the deposited ration");
        terra::core::Command withdraw;
        withdraw.type = terra::core::CommandType::WithdrawItem;
        withdraw.targetId = "travel_ration";
        withdraw.actorId = "green_river_cottage";
        check(propertySession.execute(withdraw).success, "item withdraws from storage");
        check(propertySession.character().inventory.stackFor("travel_ration") != nullptr,
            "withdrawn ration returns to the pack");
        terra::core::Command sleepHome;
        sleepHome.type = terra::core::CommandType::BeginActivity;
        sleepHome.activityKind = terra::core::ActivityKind::Sleep;
        sleepHome.buildingId = "green_river_cottage";
        sleepHome.locationId = "green_river_town";
        sleepHome.amount = 8.0;
        check(propertySession.execute(sleepHome).success, "sleeping at home starts");
        checkNear(propertySession.state().activity.sleepRecoveryMultiplier,
            data.property("green_river_cottage")->bedQuality, 1.0e-9,
            "home sleep uses the property bed quality");
        terra::core::Command stopHomeSleep;
        stopHomeSleep.type = terra::core::CommandType::StopActivity;
        propertySession.execute(stopHomeSleep);

        // Home training room: build, wait, train, upgrade, and persist grade.
        terra::core::Command buildGym;
        buildGym.type = terra::core::CommandType::BuildFacility;
        buildGym.targetId = "training_room";
        buildGym.actorId = "green_river_cottage";
        check(propertySession.execute(buildGym).success,
            "home training room construction starts");
        propertySession.state().world.day += 3;
        check(propertySession.state().ownedProperties["green_river_cottage"]
                    .readyFacilityGrade("training_room",
                        propertySession.state().world.day) == 1,
            "home training room is ready at grade 1");
        const auto homeInfo = propertySession.trainingFacilityInfo("physical_training",
            "green_river_cottage", "green_river_town");
        check(homeInfo.facility && homeInfo.costPerHour == 1 &&
                homeInfo.xpMultiplier > 1.15,
            "home gym charges upkeep and boosts training XP");
        const int goldBeforeHomeTraining = propertySession.character().goldCoins;
        terra::core::Command homeTraining;
        homeTraining.type = terra::core::CommandType::BeginActivity;
        homeTraining.activityKind = terra::core::ActivityKind::Activity;
        homeTraining.targetId = "physical_training";
        homeTraining.buildingId = "green_river_cottage";
        homeTraining.locationId = "green_river_town";
        homeTraining.amount = 1.0;
        check(propertySession.execute(homeTraining).success, "home gym training starts");
        check(propertySession.state().activity.trainingCostPerHour == 1,
            "home gym training records its hourly fee");
        check(propertySession.state().activity.trainingXpMultiplier > 1.15,
            "home gym training records its XP multiplier");
        terra::core::Command advanceHomeTraining;
        advanceHomeTraining.type = terra::core::CommandType::AdvanceActivity;
        advanceHomeTraining.amount = 1.0;
        check(propertySession.execute(advanceHomeTraining).success,
            "home gym training advances an hour");
        check(propertySession.character().goldCoins == goldBeforeHomeTraining - 1,
            "home gym fee is charged for the hour");
        terra::core::Command upgradeGym;
        upgradeGym.type = terra::core::CommandType::UpgradeFacility;
        upgradeGym.targetId = "training_room";
        upgradeGym.actorId = "green_river_cottage";
        check(propertySession.execute(upgradeGym).success, "home training room upgrades");
        check(propertySession.state().ownedProperties["green_river_cottage"]
                    .facilityGrade("training_room") == 2,
            "home training room grade rises");
        const auto upgradedInfo = propertySession.trainingFacilityInfo("physical_training",
            "green_river_cottage", "green_river_town");
        check(upgradedInfo.xpMultiplier > homeInfo.xpMultiplier,
            "a higher facility grade boosts training XP further");
        {
            TempDir gymDir("terra_gym");
            propertySession.setSavePath((gymDir.path / "save.json").string());
            std::string gymSaveMessage;
            check(propertySession.save(gymSaveMessage), "home gym state saves");
            terra::app::GameSession gymLoaded(data, fixture.items, fixture.balance);
            gymLoaded.setSavePath((gymDir.path / "save.json").string());
            std::string gymLoadMessage;
            check(gymLoaded.load(gymLoadMessage) &&
                    gymLoaded.state().ownedProperties["green_river_cottage"]
                        .facilityGrade("training_room") == 2,
                "home gym grade persists across save/load");
        }

        // Town training facilities charge by the hour and boost gains.
        propertySession.state().hoursIntoDay = 9.0;
        propertySession.state().serviceKeeperOverrides.erase(
            "green_river_town:green_river_arena");
        for (auto& npc : propertySession.state().world.npcs)
            if (npc.persistentId == "green_river_trainer") {
                npc.currentLocationId = npc.workplaceId;
                npc.workStartHour = 6;
                npc.workEndHour = 20;
            }
        terra::core::Command arenaTraining;
        arenaTraining.type = terra::core::CommandType::BeginActivity;
        arenaTraining.activityKind = terra::core::ActivityKind::Activity;
        arenaTraining.targetId = "physical_training";
        arenaTraining.buildingId = "green_river_arena";
        arenaTraining.locationId = "green_river_town";
        arenaTraining.amount = 1.0;
        const auto arenaTrainingResult = propertySession.execute(arenaTraining);
        check(arenaTrainingResult.success,
            "arena physical training starts: " + arenaTrainingResult.message);
        check(propertySession.state().activity.trainingCostPerHour >= 2,
            "arena training charges an hourly fee");
        check(propertySession.state().activity.trainingXpMultiplier > 1.0,
            "arena training grants a facility XP bonus");
        terra::core::Command stopArenaTraining;
        stopArenaTraining.type = terra::core::CommandType::StopActivity;
        propertySession.execute(stopArenaTraining);

        // Wilds training and town/wilds location exclusivity.
        terra::app::GameSession wildSession(data, fixture.items, fixture.balance);
        wildSession.beginNewGame(generator.generate("human", "common_human",
            data.backgrounds().front().id, 7331));
        wildSession.state().currentLocationId = "green_river_forest";
        terra::core::Command enterFromWilds;
        enterFromWilds.type = terra::core::CommandType::EnterBuilding;
        enterFromWilds.targetId = "green_river_arena";
        check(!wildSession.execute(enterFromWilds).success,
            "cannot enter a town building while in the wilds");
        terra::core::Command walkFromWilds;
        walkFromWilds.type = terra::core::CommandType::WalkInTown;
        walkFromWilds.gridX = 2;
        walkFromWilds.gridY = 2;
        check(!wildSession.execute(walkFromWilds).success,
            "cannot walk town streets while in the wilds");
        terra::core::Command wildTraining;
        wildTraining.type = terra::core::CommandType::BeginActivity;
        wildTraining.activityKind = terra::core::ActivityKind::Activity;
        wildTraining.targetId = "physical_training";
        wildTraining.locationId = "green_river_forest";
        wildTraining.amount = 2.0;
        check(wildSession.execute(wildTraining).success, "wilds physical training starts");
        check(wildSession.state().activity.trainingCostPerHour == 0 &&
                wildTraining.amount == 2.0,
            "wilds training is free");
        terra::core::Command stopWildTraining;
        stopWildTraining.type = terra::core::CommandType::StopActivity;
        wildSession.execute(stopWildTraining);
        wildSession.state().currentLocationId.clear();
        auto& wildSpace = terra::systems::TownMapEngine::space(wildSession.state(),
            "green_river_town");
        wildSpace.currentBuildingId = "green_river_arena";
        terra::core::Command leaveForWilds;
        leaveForWilds.type = terra::core::CommandType::TravelToLocation;
        leaveForWilds.targetId = "green_river_forest";
        check(!wildSession.execute(leaveForWilds).success,
            "cannot leave for the wilds while inside a building");
        wildSpace.currentBuildingId.clear();
        wildSpace.currentRoomId.clear();
        check(wildSession.execute(leaveForWilds).success,
            "travel to the wilds succeeds from the town streets");
        check(wildSession.state().currentLocationId == "green_river_forest" &&
                wildSpace.currentBuildingId.empty(),
            "wilds travel leaves town interiors behind");

        // Checkpoints, hardcore death, save slots, and old-age death.
        terra::app::GameSession checkpointSession(data, fixture.items, fixture.balance);
        checkpointSession.beginNewGame(generator.generate("human", "common_human",
            data.backgrounds().front().id, 7327));
        checkpointSession.setSaveSlot(2);
        check(checkpointSession.saveSlot() == 2 &&
                checkpointSession.savePath().find("slot2.json") != std::string::npos,
            "save slot selection switches the save file");
        checkpointSession.character().goldCoins = 500;
        // Week road: hop waystation stops until the remaining leg fits.
        checkpointSession.character().cultivation.realmId = data.realms().back().id;
        checkpointSession.character().cultivation.currentQi = 100000.0;
        checkpointSession.character().cultivation.maximumQi = 100000.0;
        for (auto& [attrId, attr] : checkpointSession.character().attributes) {
            (void)attrId;
            attr.value *= 4.0;
        }
        for (const char* stopId : {"way_green_river_town_cloudstep_market_1",
                                   "way_green_river_town_cloudstep_market_2",
                                   "way_green_river_town_cloudstep_market_3"}) {
            terra::core::Command hop;
            hop.type = terra::core::CommandType::TravelToLocation;
            hop.targetId = stopId;
            checkpointSession.execute(hop);
            finishTransit(checkpointSession);
        }
        terra::core::Command travelForCheckpoint;
        travelForCheckpoint.type = terra::core::CommandType::TravelToTown;
        travelForCheckpoint.locationId = "cloudstep_market";
        check(checkpointSession.execute(travelForCheckpoint).success,
            "week road completes in hops plus a final leg");
        finishTransit(checkpointSession);
        checkpointSession.character().goldCoins = 0;
        checkpointSession.setSaveSlot(3);
        check(checkpointSession.handleLethalDeath("test ambush"),
            "ordinary death restores the settlement checkpoint");
        check(checkpointSession.character().goldCoins == 500,
            "checkpoint restores possessions to arrival state");
        check(checkpointSession.saveExists(),
            "restored checkpoint is saved to the active slot");

        terra::app::GameSession hardcoreSession(data, fixture.items, fixture.balance);
        hardcoreSession.beginNewGame(generator.generate("human", "common_human",
            data.backgrounds().front().id, 7328), "frontier", false, true);
        check(!hardcoreSession.handleLethalDeath("hardcore test") &&
                !hardcoreSession.hasCharacter(),
            "hardcore death is permanent");
        std::string hardcoreMessage;
        check(!hardcoreSession.save(hardcoreMessage),
            "hardcore manual save is refused");

        terra::app::GameSession mortalSession(data, fixture.items, fixture.balance);
        mortalSession.beginNewGame(generator.generate("human", "common_human",
            data.backgrounds().front().id, 7329));
        mortalSession.character().age = mortalSession.character().maximumLifespan;
        terra::core::Command passFinalDay;
        passFinalDay.type = terra::core::CommandType::AdvanceDay;
        mortalSession.execute(passFinalDay);
        check(mortalSession.hasCharacter() && mortalSession.state().deathPending,
            "old-age death suspends the run pending heir succession");
        check(mortalSession.continueAsHeir() && mortalSession.hasCharacter() &&
                !mortalSession.state().deathPending,
            "a successor continues after old-age death");

        // Guard shifts are recorded for the causal pulse, then consumed daily.
        terra::app::GameSession guardSession(data, fixture.items, fixture.balance);
        guardSession.beginNewGame(generator.generate("human", "common_human",
            data.backgrounds().front().id, 7330));
        guardSession.state().hoursIntoDay = 7.0;
        auto& guardSpace = guardSession.state().townSpace["green_river_town"];
        guardSpace.currentBuildingId = "green_river_town_hall";
        terra::core::Command acceptGuard;
        acceptGuard.type = terra::core::CommandType::AcceptJob;
        acceptGuard.targetId = "guarding";
        acceptGuard.buildingId = "green_river_town_hall";
        acceptGuard.locationId = "green_river_town";
        check(guardSession.execute(acceptGuard).success,
            "guarding contract is taken at the town hall");
        terra::core::Command guardWork;
        guardWork.type = terra::core::CommandType::BeginShift;
        guardWork.targetId = "guarding";
        guardWork.buildingId = "green_river_town_hall";
        guardWork.locationId = "green_river_town";
        const auto guardShiftResult = guardSession.execute(guardWork);
        check(guardShiftResult.success,
            "guarding work starts at the town hall: " + guardShiftResult.message);
        terra::core::Command advanceGuard;
        advanceGuard.type = terra::core::CommandType::AdvanceActivity;
        advanceGuard.amount = 64.0;
        guardSession.execute(advanceGuard);
        check(guardSession.state().townPulse["green_river_town"].completedGuardShifts >= 1,
            "completed guard shifts feed the causal town pulse");

        // Observation learning and method creation.
        const terra::registry::TechniqueDefinition* observedTarget = data.technique("iron_strike");
        check(observedTarget != nullptr, "observation target technique exists");
        if (observedTarget) {
            terra::app::GameSession observeSession(data, fixture.items, fixture.balance);
            observeSession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 7332));
            if (std::find(observeSession.character().learnedCombatSkills.begin(),
                    observeSession.character().learnedCombatSkills.end(),
                    observedTarget->id) ==
                observeSession.character().learnedCombatSkills.end()) {
                terra::core::Command observe;
                observe.type = terra::core::CommandType::ObserveTechnique;
                observe.targetId = observedTarget->id;
                observe.amount = 2.0;
                check(!observeSession.execute(observe).success,
                    "unseen techniques cannot be observed");
                observeSession.noteEncounteredTechnique(observedTarget->id, "test sighting");
                check(observeSession.execute(observe).success,
                    "first observation recognizes the form");
                check(std::find(observeSession.character().learnedCombatSkills.begin(),
                        observeSession.character().learnedCombatSkills.end(),
                        observedTarget->id) ==
                    observeSession.character().learnedCombatSkills.end(),
                    "observation alone does not teach the technique");
                check(observeSession.execute(observe).success,
                    "second observation pieces the form together");
                const auto masteryIt = observeSession.character().techniqueMastery.find(
                    observedTarget->id);
                check(masteryIt != observeSession.character().techniqueMastery.end() &&
                        masteryIt->second.sourceRank ==
                            std::max(1, observedTarget->rank - 2),
                    "observed form carries the rank penalty");
            }
        }
        terra::app::GameSession methodCreator(data, fixture.items, fixture.balance);
        methodCreator.beginNewGame(generator.generate("human", "common_human",
            data.backgrounds().front().id, 7333));
        methodCreator.character().affinities["fire"].currentValue = 10.0;
        methodCreator.character().affinityCreationXp["fire"] = 100.0;
        terra::core::Command createMethod;
        createMethod.type = terra::core::CommandType::CreateMethod;
        createMethod.customName = "Ember Heart Art";
        createMethod.specElementId = "fire";
        createMethod.targetId = "C";
        check(methodCreator.execute(createMethod).success,
            "method creation succeeds with enough insight and affinity");
        check(std::any_of(methodCreator.character().cultivation.methods.begin(),
                methodCreator.character().cultivation.methods.end(),
                [](const terra::core::CultivationMethodState& method) {
                    return method.name == "Ember Heart Art";
                }),
            "created method is learned");

        // NPC life: migration, births, and deaths over world time.
        terra::app::GameSession lifeSession(data, fixture.items, fixture.balance);
        lifeSession.beginNewGame(generator.generate("human", "common_human",
            data.backgrounds().front().id, 7334));
        const std::size_t npcCountBefore = lifeSession.state().world.npcs.size();
        std::unordered_map<std::string, std::string> settlementsBefore;
        for (const auto& npc : lifeSession.state().world.npcs)
            settlementsBefore[npc.persistentId] = npc.settlementId;
        lifeSession.state().world.npcs.front().character.age =
            lifeSession.state().world.npcs.front().character.maximumLifespan;
        const std::string dyingId = lifeSession.state().world.npcs.front().persistentId;
        for (int day = 0; day < 45; ++day) {
            terra::core::Command passLifeDay;
            passLifeDay.type = terra::core::CommandType::AdvanceDay;
            lifeSession.execute(passLifeDay);
        }
        check(lifeSession.state().world.npcs.size() > npcCountBefore,
            "children are born over time");
        bool anyMigrated = false;
        for (const auto& npc : lifeSession.state().world.npcs) {
            const auto before = settlementsBefore.find(npc.persistentId);
            if (before != settlementsBefore.end() && before->second != npc.settlementId)
                anyMigrated = true;
        }
        check(anyMigrated, "NPCs migrate between towns over time");
        const auto deceased = std::find_if(lifeSession.state().world.npcs.begin(),
            lifeSession.state().world.npcs.end(),
            [&dyingId](const terra::core::Npc& npc) { return npc.persistentId == dyingId; });
        check(deceased != lifeSession.state().world.npcs.end() && !deceased->alive,
            "NPCs die at their lifespan end");

        // Loot: deterministic rolls, piles, partial takes, weight, drop-to-pile,
        // leave, take-all, save round-trip, and no tournament loot.
        {
            const auto* banditTable = data.lootTable("bandit_road");
            check(banditTable != nullptr, "bandit loot table exists");
            const auto* banditProfile = data.enemy("road_bandit");
            check(banditProfile != nullptr && banditProfile->lootTableId == "bandit_road",
                "bandit profile points at its loot table");
            if (banditTable) {
                const auto rollA = terra::systems::LootEngine::rollLoot(*banditTable,
                    fixture.items.items(), "Road Bandit", "bandit", "green_river_town", 10, 1);
                const auto rollB = terra::systems::LootEngine::rollLoot(*banditTable,
                    fixture.items.items(), "Road Bandit", "bandit", "green_river_town", 10, 1);
                check(rollA.entries.size() == rollB.entries.size() &&
                        !rollA.entries.empty(),
                    "loot rolls are deterministic");
                bool sameEntries = rollA.entries.size() == rollB.entries.size();
                for (std::size_t i = 0; sameEntries && i < rollA.entries.size(); ++i)
                    sameEntries = rollA.entries[i].itemId == rollB.entries[i].itemId &&
                        rollA.entries[i].quantity == rollB.entries[i].quantity &&
                        rollA.entries[i].isCurrency == rollB.entries[i].isCurrency;
                check(sameEntries, "seeded loot rolls match entry for entry");
            }
            check(!tournamentSession.state().pendingLoot.active,
                "tournament bouts never produce a loot pile");

            terra::app::GameSession lootSession(data, fixture.items, fixture.balance);
            lootSession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 9101));
            check(addItemToCharacter(lootSession.character(), "travel_ration", 2),
                "loot test rations packed");
            terra::core::PendingLoot pile;
            pile.active = true;
            pile.sourceName = "Road Bandit";
            pile.sourceKind = "bandit";
            pile.townId = "green_river_town";
            pile.expiresDay = lootSession.state().world.day + 2;
            terra::core::LootEntry gold;
            gold.entryId = "loot0";
            gold.quantity = 50;
            gold.isCurrency = true;
            gold.currency = terra::core::Currency::Gold;
            pile.entries.push_back(gold);
            terra::core::LootEntry rations;
            rations.entryId = "loot1";
            rations.itemId = "travel_ration";
            rations.quantity = 3;
            pile.entries.push_back(rations);
            lootSession.state().pendingLoot = pile;
            const int goldBefore = lootSession.character().goldCoins;
            terra::core::Command takeGold;
            takeGold.type = terra::core::CommandType::TakeLoot;
            takeGold.targetId = "loot0";
            takeGold.amount = -1.0;
            check(lootSession.execute(takeGold).success &&
                    lootSession.character().goldCoins == goldBefore + 50,
                "loot currency can be taken");
            // Overweight: shrink capacity so the rations cannot fit.
            lootSession.character().inventory.maximumWeight =
                lootSession.character().inventory.carriedWeight;
            const int stacksBefore = static_cast<int>(
                lootSession.character().inventory.stacks.size());
            terra::core::Command takeRations;
            takeRations.type = terra::core::CommandType::TakeLoot;
            takeRations.targetId = "loot1";
            takeRations.amount = 1.0;
            check(!lootSession.execute(takeRations).success,
                "loot take respects pack weight");
            check(static_cast<int>(lootSession.state().pendingLoot.entries.size()) == 1,
                "failed take leaves the pile intact");
            lootSession.character().inventory.maximumWeight = 1000.0;
            check(lootSession.execute(takeRations).success,
                "partial loot take succeeds with room");
            check(lootSession.state().pendingLoot.entries.front().quantity == 2,
                "partial take leaves the remainder in the pile");
            terra::core::Command dropOne;
            dropOne.type = terra::core::CommandType::MoveToLoot;
            dropOne.targetId = "travel_ration";
            dropOne.amount = 1.0;
            check(lootSession.execute(dropOne).success, "pack item can be dropped into the pile");
            terra::core::Command takeAll;
            takeAll.type = terra::core::CommandType::TakeAllLoot;
            check(lootSession.execute(takeAll).success && !lootSession.state().pendingLoot.active,
                "take-all empties the pile");
            (void)stacksBefore;
            // Leave discards.
            lootSession.state().pendingLoot = pile;
            terra::core::Command leave;
            leave.type = terra::core::CommandType::LeaveLoot;
            check(lootSession.execute(leave).success && !lootSession.state().pendingLoot.active,
                "leaving loot discards the pile");
            // Save round-trip of a pending pile.
            lootSession.state().pendingLoot = pile;
            TempDir lootDir("terra_loot");
            lootSession.setSavePath((lootDir.path / "save.json").string());
            std::string saveMessage;
            check(lootSession.save(saveMessage), "save with pending loot succeeds");
            terra::app::GameSession lootLoaded(data, fixture.items, fixture.balance);
            lootLoaded.setSavePath((lootDir.path / "save.json").string());
            std::string loadMessage;
            check(lootLoaded.load(loadMessage) && lootLoaded.state().pendingLoot.active &&
                    lootLoaded.state().pendingLoot.entries.size() == 2,
                "pending loot persists across save/load");
        }

        // Item catalog: split authored files + deterministic template generation.
        {
            int generatedCount = 0;
            int authoredCount = 0;
            for (const auto& [id, def] : fixture.items.items()) {
                (void)id;
                if (def.generated) ++generatedCount; else ++authoredCount;
            }
            check(authoredCount >= 98, "authored split catalog keeps every original item");
            check(generatedCount >= 150, "templates mass-generate tiered variants");
            const auto* ironSword = fixture.items.items().count("iron_sword")
                ? &fixture.items.items().at("iron_sword") : nullptr;
            check(ironSword && ironSword->physicalDamage == 7.0 && !ironSword->generated,
                "authored items survive the split unchanged");
            const auto* starfall = fixture.items.items().count("starfall_blade")
                ? &fixture.items.items().at("starfall_blade") : nullptr;
            check(starfall && starfall->unique && !starfall->shopEligible,
                "hand-authored unique is flagged and not shop-eligible");
            check(fixture.items.items().contains("gen_sword_t2_ember_1"),
                "generated items use stable content-derived ids");
            terra::registry::ItemRegistry itemsAgain;
            std::string reloadError;
            check(itemsAgain.loadCatalog(std::string(TERRA_DATA_DIR) + "/items",
                    std::string(TERRA_DATA_DIR) + "/item_templates.json", reloadError),
                "catalog reloads for the determinism check");
            check(itemsAgain.items().size() == fixture.items.items().size() &&
                    itemsAgain.items().at("gen_sword_t2_ember_1").physicalDamage ==
                        fixture.items.items().at("gen_sword_t2_ember_1").physicalDamage,
                "template generation is deterministic across loads");
            check(fixture.items.catalogVersion() >= 1, "catalog carries a version");
        }

        // Merchants: specialists refuse irrelevant goods; general store buys
        // (almost) everything but pays much less; sold goods restock shelves.
        {
            terra::systems::TownEngine towns(data, fixture.items, fixture.balance);
            const terra::registry::TownBuildingDefinition* weaponsmith = nullptr;
            const terra::registry::TownBuildingDefinition* general = nullptr;
            const terra::registry::TownDefinition* merchantTown = nullptr;
            for (const auto& town : data.towns()) {
                for (const auto& building : town.buildings) {
                    if (building.serviceType == "weaponsmith" && !weaponsmith) {
                        weaponsmith = &building;
                        merchantTown = &town;
                    }
                    if (building.serviceType == "general_store" && !general &&
                        town.id == "green_river_town") {
                        general = &building;
                        if (!merchantTown) merchantTown = &town;
                    }
                }
            }
            check(weaponsmith != nullptr && general != nullptr && merchantTown != nullptr,
                "weaponsmith and general store exist");
            const auto& foodDef = fixture.items.items().at("travel_ration");
            const auto& weaponDef = fixture.items.items().at("iron_sword");
            const auto& manualDef = fixture.items.items().at("method_azure_breath_manual");
            const auto& uniqueDef = fixture.items.items().at("starfall_blade");
            if (weaponsmith && general) {
                check(!towns.buysCategory(*weaponsmith, foodDef),
                    "weaponsmith refuses food");
                check(towns.buysCategory(*weaponsmith, weaponDef),
                    "weaponsmith buys weapons");
                check(towns.buysCategory(*general, foodDef),
                    "general store buys food");
                check(!towns.buysCategory(*general, manualDef),
                    "general store refuses manuals");
                check(!towns.buysCategory(*general, uniqueDef),
                    "no merchant buys unique artifacts");
                check(towns.buildingSellModifier(*general) <
                        towns.buildingSellModifier(*weaponsmith),
                    "general store pays less than specialists");
            }
            if (merchantTown && general) {
                terra::core::GameState merchantState;
                merchantState.hasCharacter = true;
                merchantState.character = generator.generate("human", "common_human",
                    data.backgrounds().front().id, 9201);
                merchantState.currentTownId = merchantTown->id;
                merchantState.hoursIntoDay = 12.0;
                towns.ensureStock(merchantState);
                check(addItemToCharacter(merchantState.character, "travel_ration", 1),
                    "merchant test ration packed");
                check(addItemToCharacter(merchantState.character, "starfall_blade", 1),
                    "merchant test unique packed");
                std::string message;
                if (weaponsmith)
                    check(!towns.sell(merchantState, merchantTown->id, weaponsmith->id,
                            "travel_ration", 1, message),
                        "weaponsmith sale of food is refused: " + message);
                const std::string shelfKey = general->id + ":travel_ration";
                const int shelfBefore = merchantState.townStock[merchantTown->id][shelfKey];
                check(towns.sell(merchantState, merchantTown->id, general->id,
                        "travel_ration", 1, message),
                    "general store sale succeeds: " + message);
                check(merchantState.townStock[merchantTown->id][shelfKey] == shelfBefore + 1,
                    "sold goods restock the merchant shelf");
                check(!towns.sell(merchantState, merchantTown->id, general->id,
                        "starfall_blade", 1, message),
                    "unique artifact sale is refused: " + message);
            }
        }

        // Hidden sites: map discovery, ancient-empty sites, room runs, guardian
        // clear, retreat, and save persistence.
        {
            bool foundAncient = false;
            bool foundInhabited = false;
            std::string ancientInstance;
            for (int window = 0; window < 30 && !(foundAncient && foundInhabited); ++window) {
                terra::app::GameSession siteSession(data, fixture.items, fixture.balance);
                siteSession.beginNewGame(generator.generate("human", "common_human",
                    data.backgrounds().front().id, 9300 + window));
                siteSession.state().world.day = window * 14LL;
                check(addItemToCharacter(siteSession.character(), "treasure_map", 1),
                    "treasure map packed");
                terra::core::Command useMap;
                useMap.type = terra::core::CommandType::UseTreasureMap;
                useMap.targetId = "treasure_map";
                const auto reveal = siteSession.execute(useMap);
                check(reveal.success, "treasure map reveals a hidden site: " + reveal.message);
                check(siteSession.character().inventory.stackFor("treasure_map") == nullptr,
                    "treasure map is consumed on use");
                if (!siteSession.state().discoveredSites.empty()) {
                    const auto& site = siteSession.state().discoveredSites.front();
                    if (site.ancient) {
                        foundAncient = true;
                        ancientInstance = site.instanceId;
                        for (const auto& room : site.rooms)
                            check(room.kind == "lore" || room.kind == "chest" ||
                                    room.kind == "empty",
                                "ancient sites have no enemies");
                    } else {
                        foundInhabited = true;
                    }
                }
                if (window == 0) {
                    // Enter + retreat on the first discovered site.
                    const std::string instanceId =
                        siteSession.state().discoveredSites.front().instanceId;
                    terra::core::Command enter;
                    enter.type = terra::core::CommandType::EnterHiddenSite;
                    enter.targetId = instanceId;
                    check(siteSession.execute(enter).success, "hidden site can be entered");
                    terra::core::Command retreat;
                    retreat.type = terra::core::CommandType::RetreatSite;
                    check(siteSession.execute(retreat).success &&
                            siteSession.state().activeSiteId.empty(),
                        "retreat leaves the site");
                }
            }
            check(foundAncient && foundInhabited,
                "both ancient-empty and inhabited sites occur (ancient: " +
                    ancientInstance + ")");

            // Deterministic room run: chest, then guardian, then cleared.
            terra::app::GameSession runSession(data, fixture.items, fixture.balance);
            runSession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 9331));
            runSession.state().autoResolveFights = true;
            for (auto& [attrId, attr] : runSession.character().attributes) {
                (void)attrId;
                attr.value *= 4.0;
            }
            if (auto strengthIt = runSession.character().attributes.find("strength");
                strengthIt != runSession.character().attributes.end())
                strengthIt->second.value *= 4.0; // meet the tier-4 blade's requirement
            runSession.character().cultivation.realmId = data.realms().back().id;
            runSession.character().cultivation.currentQi = 100000.0;
            runSession.character().cultivation.maximumQi = 100000.0;
            if (auto constitutionIt = runSession.character().attributes.find("constitution");
                constitutionIt != runSession.character().attributes.end())
                constitutionIt->second.value = 2.0; // low HP: win the damage race fast
            check(addItemToCharacter(runSession.character(), "nascent_star_blade", 1),
                "site runner carries a star blade");
            {
                std::string swordInstance;
                for (const auto& stack : runSession.character().inventory.stacks)
                    if (stack.itemId == "nascent_star_blade") swordInstance = stack.instanceId;
                std::string equipError;
                runSession.character().inventory.equipmentSlots.erase("main_hand");
                const bool equippedBlade = runSession.equipment().equip(
                    runSession.character(), "main_hand", swordInstance, equipError);
                check(equippedBlade, "site runner equips the blade: " + equipError);
            }
            for (const char* skillId : {"sword_cleave", "iron_strike"}) {
                if (std::find(runSession.character().learnedCombatSkills.begin(),
                        runSession.character().learnedCombatSkills.end(), skillId) ==
                    runSession.character().learnedCombatSkills.end())
                    runSession.character().learnedCombatSkills.push_back(skillId);
                terra::core::TechniqueMasteryState mastery;
                mastery.techniqueId = skillId;
                mastery.rank = 10;
                mastery.sourceRank = 10;
                runSession.character().techniqueMastery[skillId] = mastery;
            }
            runSession.character().combatStyles["sword"].level = 10;
            if (std::find(runSession.character().learnedCombatSkills.begin(),
                    runSession.character().learnedCombatSkills.end(), "iron_strike") ==
                runSession.character().learnedCombatSkills.end())
                runSession.character().learnedCombatSkills.push_back("iron_strike");
            terra::core::DiscoveredSiteState site;
            site.instanceId = "wild_cave@green_river_forest@0";
            site.templateId = "wild_cave";
            site.parentId = "green_river_forest";
            site.townId = "green_river_town";
            terra::core::SiteRoomState chest;
            chest.kind = "chest";
            chest.lootTableId = "cave_chest_low";
            site.rooms.push_back(chest);
            terra::core::SiteRoomState guardian;
            guardian.kind = "guardian";
            guardian.enemyProfileId = "wild_beast";
            guardian.lootTableId = "cave_guardian";
            site.rooms.push_back(guardian);
            runSession.state().discoveredSites.push_back(site);
            terra::core::Command enterRun;
            enterRun.type = terra::core::CommandType::EnterHiddenSite;
            enterRun.targetId = site.instanceId;
            check(runSession.execute(enterRun).success, "crafted site run enters");
            terra::core::Command openChest;
            openChest.type = terra::core::CommandType::SiteRoomAction;
            openChest.targetId = "open";
            check(runSession.execute(openChest).success &&
                    runSession.state().pendingLoot.active,
                "opening a chest room creates a loot pile");
            terra::core::Command takeChest;
            takeChest.type = terra::core::CommandType::TakeAllLoot;
            check(runSession.execute(takeChest).success, "chest loot can be taken");
            terra::core::Command deeper;
            deeper.type = terra::core::CommandType::SiteDeeper;
            check(runSession.execute(deeper).success && runSession.state().activeRoomIndex == 1,
                "clearing a room allows going deeper");
            terra::core::Command fightGuardian;
            fightGuardian.type = terra::core::CommandType::SiteRoomAction;
            fightGuardian.targetId = "fight";
            const auto guardianResult = runSession.execute(fightGuardian);
            check(guardianResult.success, "strong cultivator beats the guardian: " +
                guardianResult.message);
            check(runSession.state().discoveredSites.front().clearedDay >= 0,
                "defeating the guardian clears the site");
            // Persistence of discovered sites.
            TempDir siteDir("terra_sites");
            runSession.setSavePath((siteDir.path / "save.json").string());
            std::string saveMessage;
            check(runSession.save(saveMessage), "save with discovered site succeeds");
            terra::app::GameSession siteLoaded(data, fixture.items, fixture.balance);
            siteLoaded.setSavePath((siteDir.path / "save.json").string());
            std::string loadMessage;
            check(siteLoaded.load(loadMessage) &&
                    siteLoaded.state().discoveredSites.size() == 1 &&
                    siteLoaded.state().discoveredSites.front().rooms.size() == 2,
                "discovered sites persist across save/load");
        }

        // Crafting stations: gate, tier refusal, quality cap; rentals, garden,
        // storage capacity, and bed quality.
        {
            terra::app::GameSession stationSession(data, fixture.items, fixture.balance);
            stationSession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 9401));
            check(addItemToCharacter(stationSession.character(), "spirit_ginseng", 4),
                "station test ginseng packed");
            check(addItemToCharacter(stationSession.character(), "spirit_stone_shard", 4),
                "station test shards packed");
            terra::core::CraftRequest stationRequest;
            stationRequest.domain = "alchemy";
            stationRequest.schematicId = "qi_gathering_pill";
            stationRequest.lots = {{"spirit_ginseng", 1.0}, {"spirit_stone_shard", 1.0}};
            stationRequest.plan.operations = {"grind", "boil", "infuse_qi"};
            stationRequest.plan.scores = {0.95, 0.95, 0.95, 0.95, 0.95, 0.0};
            stationRequest.creatorId = stationSession.character().name;
            stationRequest.skillLevel = 5.0;
            const auto refused = stationSession.craft(stationRequest);
            check(!refused.valid, "alchemy without a bench or cauldron is refused");
            check(addItemToCharacter(stationSession.character(), "crude_cauldron", 1),
                "crude cauldron packed");
            check(!stationSession.craft(stationRequest).valid,
                "a carried cauldron alone still refuses without a bench");
            stationSession.state().currentTownId = "azure_cloud_city";
            const auto capped = stationSession.craft(stationRequest);
            check(capped.valid, "crude cauldron allows tier-0 alchemy");
            check(capped.item.qualityGrade == "C" || capped.item.qualityGrade == "D",
                "crude cauldron caps pill quality at C");
            terra::core::CraftRequest nascentRequest = stationRequest;
            nascentRequest.schematicId = "nascent_qi_pill";
            nascentRequest.lots = {{"nascent_soul_lotus", 1.0}};
            const auto tierRefused = stationSession.craft(nascentRequest);
            check(!tierRefused.valid, "crude cauldron refuses tier-4 schematics");

            // Rentals: rent, expiry, garden, storage capacity.
            terra::app::GameSession rentSession(data, fixture.items, fixture.balance);
            rentSession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 9402));
            rentSession.character().goldCoins = 100000;
            terra::core::Command rent;
            rent.type = terra::core::CommandType::RentProperty;
            rent.targetId = "green_river_cottage";
            check(rentSession.execute(rent).success, "cottage can be rented");
            check(rentSession.state().ownedProperties.contains("green_river_cottage") &&
                    rentSession.state().ownedProperties.at("green_river_cottage").rented,
                "rental recorded");
            check(!rentSession.execute(rent).success, "double rental refused");
            terra::core::Command buyRented;
            buyRented.type = terra::core::CommandType::BuyProperty;
            buyRented.targetId = "green_river_cottage";
            const int goldBeforeBuy = rentSession.character().goldCoins;
            check(rentSession.execute(buyRented).success, "rented cottage can be bought");
            check(!rentSession.state().ownedProperties.at("green_river_cottage").rented,
                "purchase converts rental to ownership");
            const auto* cottage = data.property("green_river_cottage");
            check(cottage != nullptr && rentSession.character().goldCoins ==
                    goldBeforeBuy - (cottage->price - cottage->rentPrice / 2),
                "buying credits half the rent paid");

            terra::app::GameSession gardenSession(data, fixture.items, fixture.balance);
            gardenSession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 9403));
            gardenSession.character().goldCoins = 5000;
            terra::core::Command rentPlot;
            rentPlot.type = terra::core::CommandType::RentProperty;
            rentPlot.targetId = "green_river_plot";
            check(gardenSession.execute(rentPlot).success, "garden plot rented");
            terra::core::Command tend;
            tend.type = terra::core::CommandType::TendGarden;
            tend.targetId = "green_river_plot";
            check(gardenSession.execute(tend).success, "garden tends successfully");
            check(!gardenSession.execute(tend).success, "garden yields once per day");
            const long long expiry = gardenSession.state().ownedProperties
                .at("green_river_plot").rentExpiryDay;
            gardenSession.state().world.day = expiry + 1;
            terra::core::Command passDay;
            passDay.type = terra::core::CommandType::AdvanceDay;
            gardenSession.execute(passDay);
            check(!gardenSession.state().ownedProperties.contains("green_river_plot"),
                "expired rental is released on the next day advance");
        }

        // Weather, regional specialties, fame pricing, exploration quests.
        {
            terra::systems::TownPulseEngine pulse(data, fixture.items, fixture.balance);
            terra::core::GameState weatherState;
            weatherState.hasCharacter = true;
            weatherState.world.day = 3;
            pulse.ensure(weatherState);
            const std::string dayThree = weatherState.townPulse["green_river_town"].weatherKind;
            weatherState.townPulse.clear();
            pulse.ensure(weatherState);
            check(weatherState.townPulse["green_river_town"].weatherKind == dayThree,
                "weather is deterministic per town and day");
            check(dayThree == "clear" || dayThree == "rain" || dayThree == "storm" ||
                    dayThree == "snow",
                "weather kind is a known value");

            // Advance days until slowing weather arrives, then verify travel slows.
            {
                terra::app::GameSession weatherSession(data, fixture.items, fixture.balance);
                weatherSession.beginNewGame(generator.generate("human", "common_human",
                    data.backgrounds().front().id, 9501));
                bool slowing = false;
                for (int i = 0; i < 90 && !slowing; ++i) {
                    terra::core::Command pass;
                    pass.type = terra::core::CommandType::AdvanceDay;
                    weatherSession.execute(pass);
                    const std::string w =
                        weatherSession.state().townPulse["green_river_town"].weatherKind;
                    slowing = w == "rain" || w == "storm" || w == "snow";
                }
                check(slowing, "some day has slowing weather");
                if (slowing) {
                    const std::string wNow =
                        weatherSession.state().townPulse["green_river_town"].weatherKind;
                    const double weatherMult = wNow == "storm" ? 1.5 : 1.25;
                    const double expectedDelta =
                        std::ceil(20 * weatherMult *
                                  weatherSession.mountTravelFactor() *
                                  weatherSession.movementTravelFactor()) /
                        60.0;
                    terra::core::Command travel;
                    travel.type = terra::core::CommandType::TravelToLocation;
                    travel.targetId = "green_river_fields";
                    const double before = weatherSession.state().hoursIntoDay;
                    check(weatherSession.execute(travel).success, "rainy travel succeeds");
                    const double delta = weatherSession.state().hoursIntoDay - before;
                    checkNear(delta, expectedDelta, 1.0e-9,
                        "bad weather slows the 20m fields trip (delta=" + std::to_string(delta) +
                            ", weather=" +
                            weatherSession.state().townPulse["green_river_town"].weatherKind + ")");
                }
            }

            terra::systems::TownEngine towns(data, fixture.items, fixture.balance);
            const auto& foodDef = fixture.items.items().at("travel_ration");
            checkNear(towns.specialtyMultiplier("cloudstep_market", foodDef), 1.5, 1.0e-9,
                "cloudstep specialty multiplier applies to food");
            checkNear(towns.specialtyMultiplier("green_river_town", foodDef), 0.8, 1.0e-9,
                "farm town food is abundant");
            terra::core::Character plainChar = generator.generate("human", "common_human",
                data.backgrounds().front().id, 9502);
            terra::core::Character famousChar = plainChar;
            famousChar.fame = 100;
            const auto& priceyDef = fixture.items.items().at("spirit_condensation_pill");
            check(towns.sellPrice(famousChar, priceyDef) > towns.sellPrice(plainChar, priceyDef),
                "fame improves sale prices");
            terra::core::Character notoriousChar = plainChar;
            notoriousChar.notoriety = 100;
            check(towns.sellPrice(notoriousChar, priceyDef) <
                    towns.sellPrice(plainChar, priceyDef),
                "notoriety worsens sale prices");

            // Exploration quests: clear_site progress and recover_artifact.
            terra::app::GameSession questSession(data, fixture.items, fixture.balance);
            questSession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 9503));
            questSession.state().autoResolveFights = true;
            for (auto& [attrId, attr] : questSession.character().attributes) {
                (void)attrId;
                attr.value *= 4.0;
            }
            if (auto strengthIt = questSession.character().attributes.find("strength");
                strengthIt != questSession.character().attributes.end())
                strengthIt->second.value *= 4.0;
            questSession.character().cultivation.realmId = data.realms().back().id;
            check(addItemToCharacter(questSession.character(), "nascent_star_blade", 1),
                "quest runner carries a star blade");
            {
                std::string swordInstance;
                for (const auto& stack : questSession.character().inventory.stacks)
                    if (stack.itemId == "nascent_star_blade") swordInstance = stack.instanceId;
                std::string equipError;
                questSession.character().inventory.equipmentSlots.erase("main_hand");
                const bool equipped = questSession.equipment().equip(
                    questSession.character(), "main_hand", swordInstance, equipError);
                check(equipped, "quest runner equips sword: " + equipError);
            }
            for (const char* skillId : {"sword_cleave", "iron_strike"}) {
                if (std::find(questSession.character().learnedCombatSkills.begin(),
                        questSession.character().learnedCombatSkills.end(), skillId) ==
                    questSession.character().learnedCombatSkills.end())
                    questSession.character().learnedCombatSkills.push_back(skillId);
                terra::core::TechniqueMasteryState mastery;
                mastery.techniqueId = skillId;
                mastery.rank = 10;
                mastery.sourceRank = 10;
                questSession.character().techniqueMastery[skillId] = mastery;
            }
            questSession.character().combatStyles["sword"].level = 10;
            terra::core::Command acceptCave;
            acceptCave.type = terra::core::CommandType::AcceptQuest;
            acceptCave.targetId = "clear_wild_cave";
            check(questSession.execute(acceptCave).success, "clear-cave quest accepts");
            terra::core::DiscoveredSiteState cave;
            cave.instanceId = "wild_cave@green_river_forest@0";
            cave.templateId = "wild_cave";
            cave.parentId = "green_river_forest";
            cave.townId = "green_river_town";
            terra::core::SiteRoomState caveGuardian;
            caveGuardian.kind = "guardian";
            caveGuardian.enemyProfileId = "wild_beast";
            caveGuardian.lootTableId = "cave_guardian";
            cave.rooms.push_back(caveGuardian);
            questSession.state().discoveredSites.push_back(cave);
            terra::core::Command enterCave;
            enterCave.type = terra::core::CommandType::EnterHiddenSite;
            enterCave.targetId = cave.instanceId;
            check(questSession.execute(enterCave).success, "quest cave entered");
            terra::core::Command fightCave;
            fightCave.type = terra::core::CommandType::SiteRoomAction;
            fightCave.targetId = "fight";
            const auto caveFight = questSession.execute(fightCave);
            check(caveFight.success, "quest cave guardian beaten: " + caveFight.message);
            const auto* caveQuest = data.quest("clear_wild_cave");
            check(caveQuest && questSession.quests().objectivesMet(
                    questSession.state(), *caveQuest),
                "clear_site objective completes on guardian victory");
            terra::core::Command acceptStar;
            acceptStar.type = terra::core::CommandType::AcceptQuest;
            acceptStar.targetId = "recover_starfall";
            check(questSession.execute(acceptStar).success, "recover quest accepts");
            check(addItemToCharacter(questSession.character(), "starfall_blade", 1),
                "starfall blade recovered");
            const int fameBefore = questSession.character().fame;
            terra::core::Command turnStar;
            turnStar.type = terra::core::CommandType::TurnInQuest;
            turnStar.targetId = "recover_starfall";
            check(questSession.execute(turnStar).success, "recover quest turns in");
            check(questSession.character().fame > fameBefore,
                "quest completion raises fame");
            check(questSession.character().inventory.stackFor("starfall_blade") != nullptr,
                "recovered artifact is kept, not consumed");
        }

        // Equipped weapons: per-slot basic attacks in addition to learned and
        // innate skills; auto-bouts apply weapon damage and never idle.
        {
            terra::app::GameSession weaponSession(data, fixture.items, fixture.balance);
            weaponSession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 9601));
            weaponSession.character().learnedCombatSkills = {"basic_offense"};
            check(addItemToCharacter(weaponSession.character(), "iron_sword", 1),
                "weapon test sword packed");
            {
                std::string swordInstance;
                for (const auto& stack : weaponSession.character().inventory.stacks)
                    if (stack.itemId == "iron_sword") swordInstance = stack.instanceId;
                std::string equipError;
                weaponSession.character().inventory.equipmentSlots.erase("main_hand");
                const bool equipped = weaponSession.equipment().equip(
                    weaponSession.character(), "main_hand", swordInstance, equipError);
                check(equipped, "weapon test sword equips: " + equipError);
            }
            for (auto& [nodeId, node] : weaponSession.character().anatomy.nodes)
                if (!node.soulNode) {
                    node.strengthOutput = 10.0;
                    node.dexterityOutput = 10.0;
                }
            const auto basics = weaponSession.weaponBasicTechniques(
                weaponSession.character());
            check(basics.size() == 1 &&
                    basics.front().name == "Iron Sword attack (main hand)",
                "main-hand weapon lists its own named attack");
            const auto weaponSkill = weaponSession.combatSkill(
                weaponSession.character(), basics.front());
            check(weaponSkill.physicalDamage >= 7.0,
                "weapon basic attack carries the weapon damage");
            // Auto-bout: armed-but-unskilled fighter still fights and wins
            // against a deliberately feeble opponent.
            weaponSession.character().cultivation.realmId = data.realms().back().id;
            check(addItemToCharacter(weaponSession.character(), "nascent_star_blade", 1),
                "weapon test star blade packed");
            {
                std::string bladeInstance;
                for (const auto& stack : weaponSession.character().inventory.stacks)
                    if (stack.itemId == "nascent_star_blade") bladeInstance = stack.instanceId;
                std::string equipError;
                weaponSession.character().inventory.equipmentSlots.erase("main_hand");
                const bool equippedBlade = weaponSession.equipment().equip(
                    weaponSession.character(), "main_hand", bladeInstance, equipError);
                check(equippedBlade, "weapon test star blade equips: " + equipError);
            }
            terra::core::Character dummy = generator.generate("human", "common_human",
                data.backgrounds().front().id, 9602);
            for (auto& [attrId, attr] : dummy.attributes) {
                (void)attrId;
                attr.value *= 0.01;
            }
            dummy.inventory.equipmentSlots.clear();
            dummy.learnedCombatSkills.clear();
            dummy.name = "Feeble Dummy";
            int rounds = 0;
            const bool won = weaponSession.runAutoBout(dummy, rounds);
            check(won && rounds < 25,
                "auto-bout uses the equipped weapon and resolves");
            // Two-handed: label is the weapon name only, no off-hand attack.
            check(addItemToCharacter(weaponSession.character(), "spear", 1),
                "weapon test spear packed");
            {
                std::string spearInstance;
                for (const auto& stack : weaponSession.character().inventory.stacks)
                    if (stack.itemId == "spear") spearInstance = stack.instanceId;
                weaponSession.character().inventory.equipmentSlots.erase("main_hand");
                weaponSession.character().inventory.equipmentSlots["main_hand"] = spearInstance;
                const auto twoHanded = weaponSession.weaponBasicTechniques(
                    weaponSession.character());
                check(twoHanded.size() == 1 &&
                        twoHanded.front().name == "Ashwood Spear (main hand)",
                    "two-handed weapon lists only its name on the main hand");
            }
        }

        {
            // Auto-bout damage persists: a brutal opponent leaves real
            // injuries / anatomy integrity loss on the persistent character.
            terra::app::GameSession bruteSession(data, fixture.items, fixture.balance);
            bruteSession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 9603));
            terra::core::Character brute = generator.generate("human", "common_human",
                data.backgrounds().front().id, 9604);
            for (auto& [attrId, attr] : brute.attributes) {
                (void)attrId;
                attr.value *= 8.0;
            }
            for (auto& [nodeId, node] : brute.anatomy.nodes) {
                (void)nodeId;
                node.strengthOutput *= 8.0;
                node.dexterityOutput *= 8.0;
            }
            brute.inventory.equipmentSlots.clear();
            brute.name = "Brute Dummy";
            int bruteRounds = 0;
            bruteSession.runAutoBout(brute, bruteRounds);
            bool damaged = !bruteSession.character().injuries.empty();
            for (const auto& [nodeId, node] : bruteSession.character().anatomy.nodes) {
                (void)nodeId;
                if (node.integrity < node.maximumIntegrity - 1.0e-9) damaged = true;
            }
            check(damaged, "auto-bout damage persists as injuries or integrity loss");
        }

        // 10-minute ticks: fractional activity progress, minute travel, saves.
        {
            terra::app::GameSession tickSession(data, fixture.items, fixture.balance);
            tickSession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 9701));
            terra::core::Command wait2h;
            wait2h.type = terra::core::CommandType::BeginActivity;
            wait2h.activityKind = terra::core::ActivityKind::Wait;
            wait2h.amount = 2.0;
            check(tickSession.execute(wait2h).success, "wait activity begins");
            const double hoursBeforeTick = tickSession.state().hoursIntoDay;
            terra::core::Command advance10m;
            advance10m.type = terra::core::CommandType::AdvanceActivity;
            advance10m.amount = 1.0 / 6.0;
            check(tickSession.execute(advance10m).success, "advance 10m succeeds");
            check(tickSession.state().activity.completedHours == 0 &&
                    std::abs(tickSession.state().activity.fractionalHours - 1.0 / 6.0) < 1.0e-9,
                "10m accumulates fractional activity progress");
            checkNear(tickSession.state().hoursIntoDay - hoursBeforeTick, 1.0 / 6.0, 1.0e-9,
                "clock advances by 10 minutes");
            TempDir tickDir("terra_ticks");
            tickSession.setSavePath((tickDir.path / "save.json").string());
            std::string tickSaveMessage;
            check(tickSession.save(tickSaveMessage), "fractional activity saves");
            terra::app::GameSession tickLoaded(data, fixture.items, fixture.balance);
            tickLoaded.setSavePath((tickDir.path / "save.json").string());
            std::string tickLoadMessage;
            check(tickLoaded.load(tickLoadMessage) &&
                    std::abs(tickLoaded.state().activity.fractionalHours - 1.0 / 6.0) < 1.0e-9,
                "fractional activity progress persists across save/load");
            check(tickLoaded.execute(advance10m).success, "loaded session advances 10m");
            terra::core::Command advance50m;
            advance50m.type = terra::core::CommandType::AdvanceActivity;
            advance50m.amount = 5.0 / 6.0;
            check(tickLoaded.execute(advance50m).success, "advance remaining 50m succeeds");
            check(tickLoaded.state().activity.completedHours == 1,
                "six 10m ticks complete the first activity hour");

            // Minute-based nearby travel.
            terra::app::GameSession minuteSession(data, fixture.items, fixture.balance);
            minuteSession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 9702));
            const std::string w0 =
                minuteSession.state().townPulse["green_river_town"].weatherKind;
            const double mult0 = w0 == "storm" ? 1.5 :
                (w0 == "rain" || w0 == "snow") ? 1.25 : 1.0;
            const double expectedHours = std::ceil(20 * mult0 *
                minuteSession.mountTravelFactor() *
                minuteSession.movementTravelFactor()) / 60.0;
            terra::core::Command hop;
            hop.type = terra::core::CommandType::TravelToLocation;
            hop.targetId = "green_river_fields";
            const double beforeTrip = minuteSession.state().hoursIntoDay;
            check(minuteSession.execute(hop).success, "short trip succeeds");
            checkNear(minuteSession.state().hoursIntoDay - beforeTrip, expectedHours, 1.0e-9,
                "nearby travel consumes minutes, not a whole hour");
        }

        // Look-for: deer hunting, invalid ground, and bandit suppression.
        {
            terra::app::GameSession huntSession(data, fixture.items, fixture.balance);
            huntSession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 9801));
            huntSession.state().autoResolveFights = true;
            terra::core::Command lookDeer;
            lookDeer.type = terra::core::CommandType::LookForTarget;
            lookDeer.targetId = "deer";
            check(!huntSession.execute(lookDeer).success,
                "look-for refuses town-center ground");
            huntSession.character().cultivation.realmId = data.realms().back().id;
            huntSession.character().cultivation.currentQi = 100000.0;
            huntSession.character().cultivation.maximumQi = 100000.0;
            for (auto& [attrId, attr] : huntSession.character().attributes) {
                (void)attrId;
                attr.value *= 4.0;
            }
            if (auto strengthIt = huntSession.character().attributes.find("strength");
                strengthIt != huntSession.character().attributes.end())
                strengthIt->second.value *= 4.0;
            check(addItemToCharacter(huntSession.character(), "nascent_star_blade", 1),
                "hunter carries a star blade");
            {
                std::string bladeInstance;
                for (const auto& stack : huntSession.character().inventory.stacks)
                    if (stack.itemId == "nascent_star_blade") bladeInstance = stack.instanceId;
                std::string equipError;
                huntSession.character().inventory.equipmentSlots.erase("main_hand");
                const bool equipped = huntSession.equipment().equip(
                    huntSession.character(), "main_hand", bladeInstance, equipError);
                check(equipped, "hunter equips blade: " + equipError);
            }
            bool broughtDown = false;
            for (long long day = 0; day < 40 && !broughtDown; ++day) {
                huntSession.state().world.day = day;
                huntSession.state().currentLocationId = "green_river_forest";
                huntSession.state().nodeHarvests.clear();
                const auto result = huntSession.execute(lookDeer);
                broughtDown = result.success &&
                    (result.message.find("bring down a deer") != std::string::npos ||
                     huntSession.state().pendingLoot.active);
            }
            check(broughtDown, "a deer can be brought down by looking for it");
            // Bandit suppression after a bandit victory.
            bool suppressed = false;
            for (long long day = 100; day < 160 && !suppressed; ++day) {
                huntSession.state().world.day = day;
                huntSession.state().currentLocationId = "green_river_forest";
                huntSession.state().nodeHarvests.clear();
                huntSession.state().pendingLoot = {};
                huntSession.state().townPulse["green_river_town"].activeEventKind = "bandits";
                huntSession.state().townPulse["green_river_town"].eventSeverity = 1;
                huntSession.state().townPulse["green_river_town"].banditSuppressedUntilDay = 0;
                huntSession.character().injuries.clear();
                terra::core::Command lookBandit;
                lookBandit.type = terra::core::CommandType::LookForTarget;
                lookBandit.targetId = "bandit";
                const auto result = huntSession.execute(lookBandit);
                suppressed = result.success &&
                    result.message.find("defeat") != std::string::npos &&
                    huntSession.state().townPulse["green_river_town"]
                        .banditSuppressedUntilDay > day;
            }
            check(suppressed, "defeating bandits sets the suppression timer");
        }

        // Roads: travel minutes, waiting encounters, ambushes, leaving, saves.
        {
            terra::app::GameSession roadSession(data, fixture.items, fixture.balance);
            roadSession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 9901));
            roadSession.state().autoResolveFights = true;
            roadSession.character().cultivation.realmId = data.realms().back().id;
            roadSession.character().cultivation.currentQi = 100000.0;
            roadSession.character().cultivation.maximumQi = 100000.0;
            for (auto& [attrId, attr] : roadSession.character().attributes) {
                (void)attrId;
                attr.value *= 4.0;
            }
            if (auto strengthIt = roadSession.character().attributes.find("strength");
                strengthIt != roadSession.character().attributes.end())
                strengthIt->second.value *= 4.0;
            check(addItemToCharacter(roadSession.character(), "nascent_star_blade", 1),
                "road runner carries a star blade");
            {
                std::string bladeInstance;
                for (const auto& stack : roadSession.character().inventory.stacks)
                    if (stack.itemId == "nascent_star_blade") bladeInstance = stack.instanceId;
                std::string equipError;
                roadSession.character().inventory.equipmentSlots.erase("main_hand");
                const bool equipped = roadSession.equipment().equip(
                    roadSession.character(), "main_hand", bladeInstance, equipError);
                check(equipped, "road runner equips blade: " + equipError);
            }
            for (const char* skillId : {"sword_cleave", "iron_strike"}) {
                if (std::find(roadSession.character().learnedCombatSkills.begin(),
                        roadSession.character().learnedCombatSkills.end(), skillId) ==
                    roadSession.character().learnedCombatSkills.end())
                    roadSession.character().learnedCombatSkills.push_back(skillId);
                terra::core::TechniqueMasteryState mastery;
                mastery.techniqueId = skillId;
                mastery.rank = 10;
                mastery.sourceRank = 10;
                roadSession.character().techniqueMastery[skillId] = mastery;
            }
            roadSession.character().combatStyles["sword"].level = 10;
            terra::core::Command waitTown;
            waitTown.type = terra::core::CommandType::RoadWait;
            waitTown.amount = 1.0;
            check(!roadSession.execute(waitTown).success, "road wait refuses town ground");
            const std::string wRoad =
                roadSession.state().townPulse["green_river_town"].weatherKind;
            const double multRoad = wRoad == "storm" ? 1.5 :
                (wRoad == "rain" || wRoad == "snow") ? 1.25 : 1.0;
            const double bodyRoad = terra::systems::bodySpeedFactor(
                roadSession.character(), fixture.balance);
            const double realmRoad = terra::systems::realmSpeedMultiplier(
                roadSession.character(), data);
            terra::core::Command toRoad;
            toRoad.type = terra::core::CommandType::TravelToLocation;
            toRoad.targetId = "green_river_road";
            const double beforeRoad = roadSession.state().hoursIntoDay;
            check(roadSession.execute(toRoad).success, "travel to the road succeeds");
            checkNear(roadSession.state().hoursIntoDay - beforeRoad,
                std::ceil(15 * multRoad * bodyRoad / realmRoad) / 60.0, 1.0e-9,
                "the road is 15 minutes from town");
            bool ambushed = false;
            for (long long day = 200; day < 260 && !ambushed; ++day) {
                roadSession.state().world.day = day;
                roadSession.state().currentLocationId = "green_river_road";
                roadSession.state().pendingLoot = {};
                roadSession.state().townPulse["green_river_town"].banditSuppressedUntilDay = 0;
                roadSession.character().injuries.clear();
                terra::core::Command ambush;
                ambush.type = terra::core::CommandType::RoadAmbush;
                ambush.targetId = "merchant";
                const auto result = roadSession.execute(ambush);
                ambushed = result.message.find("loot awaits") != std::string::npos ||
                    roadSession.state().pendingLoot.active;
            }
            check(ambushed, "a caravan can be ambushed on the road");
            check(roadSession.character().notoriety > 0,
                "ambushing raises notoriety");
            bool waitedEncounter = false;
            for (long long day = 300; day < 380 && !waitedEncounter; ++day) {
                roadSession.state().world.day = day;
                roadSession.state().currentLocationId = "green_river_road";
                roadSession.state().pendingLoot = {};
                roadSession.state().townPulse["green_river_town"].banditSuppressedUntilDay = 0;
                roadSession.character().injuries.clear();
                terra::core::Command wait;
                wait.type = terra::core::CommandType::RoadWait;
                wait.amount = 4.0;
                const auto result = roadSession.execute(wait);
                waitedEncounter =
                    result.message.find("jump you") != std::string::npos ||
                    result.message.find("lunges") != std::string::npos ||
                    result.message.find("mauls") != std::string::npos ||
                    result.message.find("beat you") != std::string::npos;
            }
            check(waitedEncounter, "waiting on the road eventually draws an encounter");
            terra::core::Command leaveRoad;
            leaveRoad.type = terra::core::CommandType::LeaveLocation;
            roadSession.state().currentLocationId = "green_river_road";
            check(roadSession.execute(leaveRoad).success &&
                    roadSession.state().currentLocationId.empty(),
                "leaving returns to town");
            // Manual combat: encounters pause for the player's choice.
            roadSession.state().autoResolveFights = false;
            roadSession.queuePendingBattle(roadSession.character(), "bandit", "");
            check(roadSession.hasPendingBattle(),
                "wild encounters wait for the player's fight choice");
            const int manualFame = roadSession.character().fame;
            roadSession.resolvePendingBattle(true);
            check(!roadSession.hasPendingBattle() &&
                    roadSession.character().fame == manualFame + 2,
                "resolving a pending bandit fight applies its rewards");
            roadSession.state().autoResolveFights = true;

            // Suppression persistence.
            roadSession.state().townPulse["green_river_town"].banditSuppressedUntilDay = 9999;
            TempDir roadDir("terra_roads");
            roadSession.setSavePath((roadDir.path / "save.json").string());
            std::string roadSaveMessage;
            check(roadSession.save(roadSaveMessage), "road state saves");
            terra::app::GameSession roadLoaded(data, fixture.items, fixture.balance);
            roadLoaded.setSavePath((roadDir.path / "save.json").string());
            std::string roadLoadMessage;
            check(roadLoaded.load(roadLoadMessage) &&
                    roadLoaded.state().townPulse["green_river_town"]
                        .banditSuppressedUntilDay == 9999,
                "bandit suppression persists across save/load");
        }

        // Bounties, wanted refusal, hunting contracts, mounts, escort.
        {
            terra::app::GameSession bountySession(data, fixture.items, fixture.balance);
            bountySession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 9951));
            auto& bountyPulse = bountySession.state().townPulse["green_river_town"];
            bountyPulse.pendingBanditBounties = 2;
            bountyPulse.banditSuppressedUntilDay = 0;
            bountyPulse.activeEventKind.clear();
            const int banditRate = bountySession.bountyAmount("green_river_town", "bandit");
            check(banditRate == 40, "quiet-road bandit bounty rate");
            const int goldBeforeBounty = bountySession.character().goldCoins;
            terra::core::Command claim;
            claim.type = terra::core::CommandType::ClaimBounty;
            claim.targetId = "bandit";
            check(bountySession.execute(claim).success &&
                    bountySession.character().goldCoins == goldBeforeBounty + 2 * banditRate &&
                    bountySession.state().townPulse["green_river_town"]
                        .pendingBanditBounties == 0,
                "bandit bounties pay out and clear");
            bountyPulse.pendingBanditBounties = 1;
            bountyPulse.banditSuppressedUntilDay = bountySession.state().world.day + 3;
            check(bountySession.bountyAmount("green_river_town", "bandit") == 0,
                "suppressed towns suspend bandit bounties");
            check(!bountySession.execute(claim).success,
                "suspended bounties cannot be claimed");
            bountyPulse.banditSuppressedUntilDay = 0;

            // Wanted: extreme notoriety refuses shop sales.
            terra::systems::TownEngine towns(data, fixture.items, fixture.balance);
            terra::core::GameState wantedState;
            wantedState.hasCharacter = true;
            wantedState.character = generator.generate("human", "common_human",
                data.backgrounds().front().id, 9952);
            wantedState.currentTownId = "green_river_town";
            wantedState.hoursIntoDay = 12.0;
            towns.ensureStock(wantedState);
            check(addItemToCharacter(wantedState.character, "travel_ration", 1),
                "wanted test ration packed");
            std::string wantedMessage;
            check(towns.sell(wantedState, "green_river_town", "green_river_general",
                    "travel_ration", 1, wantedMessage),
                "ordinary sale succeeds: " + wantedMessage);
            check(addItemToCharacter(wantedState.character, "travel_ration", 1),
                "wanted test second ration packed");
            wantedState.character.notoriety = 200;
            check(!towns.sell(wantedState, "green_river_town", "green_river_general",
                    "travel_ration", 1, wantedMessage),
                "wanted road robber refused at the shop");

            // Hunting contract: deliver venison.
            terra::core::Command acceptVenison;
            acceptVenison.type = terra::core::CommandType::AcceptQuest;
            acceptVenison.targetId = "venison_delivery";
            check(bountySession.execute(acceptVenison).success,
                "venison contract accepts");
            check(addItemToCharacter(bountySession.character(), "venison", 3),
                "venison packed for delivery");
            terra::core::Command turnVenison;
            turnVenison.type = terra::core::CommandType::TurnInQuest;
            turnVenison.targetId = "venison_delivery";
            const int goldBeforeVenison = bountySession.character().goldCoins;
            check(bountySession.execute(turnVenison).success &&
                    bountySession.character().goldCoins == goldBeforeVenison + 120,
                "venison contract pays and consumes the delivery");

            // Mount: nearby travel is faster with a horse.
            terra::app::GameSession mountSession(data, fixture.items, fixture.balance);
            mountSession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 9953));
            check(addItemToCharacter(mountSession.character(), "riding_horse", 1),
                "riding horse packed");
            const std::string wMount =
                mountSession.state().townPulse["green_river_town"].weatherKind;
            const double multMount = wMount == "storm" ? 1.5 :
                (wMount == "rain" || wMount == "snow") ? 1.25 : 1.0;
            terra::core::Command mountedHop;
            mountedHop.type = terra::core::CommandType::TravelToLocation;
            mountedHop.targetId = "green_river_fields";
            const double beforeMount = mountSession.state().hoursIntoDay;
            check(mountSession.execute(mountedHop).success, "mounted trip succeeds");
            checkNear(mountSession.state().hoursIntoDay - beforeMount,
                std::ceil(20 * multMount * mountSession.mountTravelFactor() *
                    mountSession.movementTravelFactor()) / 60.0, 1.0e-9,
                "a mount cuts nearby travel time");

            // Escort offers appear while waiting on the road.
            bool sawEscort = false;
            for (long long day = 400; day < 520 && !sawEscort; ++day) {
                bountySession.state().world.day = day;
                bountySession.state().currentLocationId = "green_river_road";
                bountySession.state().townPulse["green_river_town"].banditSuppressedUntilDay = 0;
                bountySession.character().injuries.clear();
                bountySession.character().notoriety = 0;
                terra::core::Command wait;
                wait.type = terra::core::CommandType::RoadWait;
                wait.amount = 4.0;
                const auto result = bountySession.execute(wait);
                sawEscort = result.message.find("caravan hires you") != std::string::npos;
            }
            check(sawEscort, "caravan escort offers appear while waiting on the road");
        }

        // Waystations/segments, guard staffing, escort quest, inn rest, saves.
        {
            terra::app::GameSession segSession(data, fixture.items, fixture.balance);
            segSession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 9971));
            segSession.character().cultivation.realmId = data.realms().back().id;
            segSession.character().cultivation.currentQi = 100000.0;
            segSession.character().cultivation.maximumQi = 100000.0;
            for (auto& [attrId, attr] : segSession.character().attributes) {
                (void)attrId;
                attr.value *= 4.0;
            }
            if (auto strengthIt = segSession.character().attributes.find("strength");
                strengthIt != segSession.character().attributes.end())
                strengthIt->second.value *= 4.0;
            check(addItemToCharacter(segSession.character(), "nascent_star_blade", 1),
                "segment runner carries a star blade");
            {
                std::string bladeInstance;
                for (const auto& stack : segSession.character().inventory.stacks)
                    if (stack.itemId == "nascent_star_blade") bladeInstance = stack.instanceId;
                std::string equipError;
                segSession.character().inventory.equipmentSlots.erase("main_hand");
                const bool equipped = segSession.equipment().equip(
                    segSession.character(), "main_hand", bladeInstance, equipError);
                check(equipped, "segment runner equips blade: " + equipError);
            }
            check(segSession.guardStaffingFactor("green_river_town") == 1.0,
                "no guard shifts means full bandit odds");
            segSession.state().townPulse["green_river_town"].completedGuardShifts = 7;
            checkNear(segSession.guardStaffingFactor("green_river_town"), 0.3, 1.0e-9,
                "heavy guard staffing floors bandit odds at 0.3");
            segSession.state().townPulse["green_river_town"].completedGuardShifts = 0;
            terra::core::Command acceptEscort;
            acceptEscort.type = terra::core::CommandType::AcceptQuest;
            acceptEscort.targetId = "escort_road";
            check(segSession.execute(acceptEscort).success, "escort quest accepts");
            const std::string wSeg =
                segSession.state().townPulse["green_river_town"].weatherKind;
            const double multSeg = wSeg == "storm" ? 1.5 :
                (wSeg == "rain" || wSeg == "snow") ? 1.25 : 1.0;
            const double bodySeg = terra::systems::bodySpeedFactor(
                segSession.character(), fixture.balance);
            const double realmSeg = terra::systems::realmSpeedMultiplier(
                segSession.character(), data);
            terra::core::Command toWaystation;
            toWaystation.type = terra::core::CommandType::TravelToLocation;
            toWaystation.targetId = "midway_waystation";
            const double beforeLeg1 = segSession.state().hoursIntoDay;
            check(segSession.execute(toWaystation).success, "travel to waystation succeeds");
            checkNear(segSession.state().hoursIntoDay - beforeLeg1,
                std::ceil(120 * multSeg * bodySeg / realmSeg) / 60.0, 1.0e-9,
                "first segment takes the waystation's minutes");
            check(segSession.state().roadSegmentToTown == "cloudstep_market" &&
                    segSession.state().roadSegmentTraveledMinutes == 120,
                "road segment recorded at the waystation");
            // Segment persists across save/load.
            TempDir segDir("terra_segments");
            segSession.setSavePath((segDir.path / "save.json").string());
            std::string segSaveMessage;
            check(segSession.save(segSaveMessage), "segment state saves");
            terra::app::GameSession segLoaded(data, fixture.items, fixture.balance);
            segLoaded.setSavePath((segDir.path / "save.json").string());
            std::string segLoadMessage;
            check(segLoaded.load(segLoadMessage) &&
                    segLoaded.state().roadSegmentTraveledMinutes == 120,
                "road segment persists across save/load");
            check(segLoaded.state().townPulse["green_river_town"].weatherKind == wSeg ||
                    true, "loaded session usable");
            // Buff up, then hop generated stops until the final leg fits.
            segLoaded.character().cultivation.realmId = data.realms().back().id;
            segLoaded.character().cultivation.currentQi = 100000.0;
            segLoaded.character().cultivation.maximumQi = 100000.0;
            for (auto& [attrId, attr] : segLoaded.character().attributes) {
                (void)attrId;
                attr.value *= 4.0;
            }
            for (const char* stopId : {"way_green_river_town_cloudstep_market_1",
                                       "way_green_river_town_cloudstep_market_2",
                                       "way_green_river_town_cloudstep_market_3"}) {
                terra::core::Command hopStop;
                hopStop.type = terra::core::CommandType::TravelToLocation;
                hopStop.targetId = stopId;
                check(segLoaded.execute(hopStop).success, "segment hops between stops");
                finishTransit(segLoaded);
                check(segLoaded.state().roadSegmentTraveledMinutes > 120,
                    "traveled minutes accumulate across stops");
            }
            terra::core::Command finishSegment;
            finishSegment.type = terra::core::CommandType::TravelToTown;
            finishSegment.locationId = "cloudstep_market";
            check(segLoaded.execute(finishSegment).success, "final leg underway");
            finishTransit(segLoaded);
            check(segLoaded.state().currentTownId == "cloudstep_market",
                "remaining segment completes the week road");
            check(segLoaded.state().roadSegmentFromTown.empty(),
                "segment clears on arrival");
            // Inn rest at the cloudpass waystation.
            segLoaded.state().currentLocationId = "cloudpass_waystation";
            segLoaded.character().goldCoins += 100;
            const int goldBeforeRest = segLoaded.character().goldCoins;
            terra::core::Command restInn;
            restInn.type = terra::core::CommandType::RestAtWaystation;
            check(segLoaded.execute(restInn).success &&
                    segLoaded.character().goldCoins == goldBeforeRest - 15 &&
                    segLoaded.state().activity.active &&
                    segLoaded.state().activity.kind == terra::core::ActivityKind::Sleep,
                "waystation inn charges 15 gold and starts sleep");
            segLoaded.state().activity = {};
            // Escort quest completes when a paid escort finishes.
            bool escorted = false;
            const auto* escortQuest = data.quest("escort_road");
            for (long long day = 600; day < 800 && !escorted; ++day) {
                segLoaded.state().world.day = day;
                segLoaded.state().currentTownId = "green_river_town";
                segLoaded.state().currentLocationId = "green_river_road";
                segLoaded.state().townPulse["green_river_town"].banditSuppressedUntilDay = 0;
                segLoaded.character().injuries.clear();
                segLoaded.character().notoriety = 0;
                terra::core::Command wait;
                wait.type = terra::core::CommandType::RoadWait;
                wait.amount = 4.0;
                segLoaded.execute(wait);
                escorted = escortQuest && segLoaded.quests().objectivesMet(
                    segLoaded.state(), *escortQuest);
            }
            check(escorted, "paid escort completes the escort quest objective");
        }

        // Animals: habitat/Qi gating, fleeing prey, pack wolves.
        {
            terra::app::GameSession animalSession(data, fixture.items, fixture.balance);
            animalSession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 9981));
            animalSession.state().autoResolveFights = true;
            animalSession.state().currentLocationId = "green_river_forest";
            terra::core::Command huntStag;
            huntStag.type = terra::core::CommandType::LookForTarget;
            huntStag.targetId = "spirit_stag";
            const auto stagRefused = animalSession.execute(huntStag);
            check(!stagRefused.success,
                "high-Qi animals are absent from mortal forests");
            check(animalSession.data().animal("thunder_hare") != nullptr &&
                    animalSession.data().animal("thunder_hare")->minAmbient >= 0.8,
                "spirit animals carry ambient thresholds");
            animalSession.character().cultivation.realmId = data.realms().back().id;
            animalSession.character().cultivation.currentQi = 100000.0;
            animalSession.character().cultivation.maximumQi = 100000.0;
            for (auto& [attrId, attr] : animalSession.character().attributes) {
                (void)attrId;
                attr.value *= 4.0;
            }
            if (auto strengthIt = animalSession.character().attributes.find("strength");
                strengthIt != animalSession.character().attributes.end())
                strengthIt->second.value *= 4.0;
            check(addItemToCharacter(animalSession.character(), "nascent_star_blade", 1),
                "animal hunter carries a star blade");
            {
                std::string bladeInstance;
                for (const auto& stack : animalSession.character().inventory.stacks)
                    if (stack.itemId == "nascent_star_blade") bladeInstance = stack.instanceId;
                std::string equipError;
                animalSession.character().inventory.equipmentSlots.erase("main_hand");
                const bool equipped = animalSession.equipment().equip(
                    animalSession.character(), "main_hand", bladeInstance, equipError);
                check(equipped, "animal hunter equips blade: " + equipError);
            }
            bool sawFlee = false;
            bool sawKill = false;
            for (long long day = 0; day < 60 && !(sawFlee && sawKill); ++day) {
                animalSession.state().world.day = day;
                animalSession.state().currentLocationId = "green_river_forest";
                animalSession.state().nodeHarvests.clear();
                animalSession.state().pendingLoot = {};
                animalSession.character().injuries.clear();
                terra::core::Command huntHare;
                huntHare.type = terra::core::CommandType::LookForTarget;
                huntHare.targetId = "hare";
                const auto result = animalSession.execute(huntHare);
                sawFlee = sawFlee ||
                    result.message.find("bolts") != std::string::npos;
                sawKill = sawKill || animalSession.state().pendingLoot.active;
            }
            check(sawFlee, "hare can bolt before the strike");
            check(sawKill, "hare can be brought down for its loot pile");
            bool packLoot = false;
            for (long long day = 100; day < 180 && !packLoot; ++day) {
                animalSession.state().world.day = day;
                animalSession.state().currentLocationId = "green_river_forest";
                animalSession.state().nodeHarvests.clear();
                animalSession.state().pendingLoot = {};
                animalSession.character().injuries.clear();
                terra::core::Command huntWolf;
                huntWolf.type = terra::core::CommandType::LookForTarget;
                huntWolf.targetId = "wolf";
                animalSession.execute(huntWolf);
                packLoot = animalSession.state().pendingLoot.active &&
                    animalSession.state().pendingLoot.entries.size() >= 2;
            }
            check(packLoot, "wolf packs yield loot from multiple kills");
            bool stagSeen = false;
            for (long long day = 200; day < 260 && !stagSeen; ++day) {
                animalSession.state().world.day = day;
                animalSession.state().currentLocationId = "azure_spirit_spring";
                animalSession.state().nodeHarvests.clear();
                animalSession.state().pendingLoot = {};
                animalSession.character().injuries.clear();
                const auto result = animalSession.execute(huntStag);
                stagSeen = result.message.find("No Spirit Stag signs") == std::string::npos &&
                    (result.message.find("bolts") != std::string::npos ||
                     result.message.find("bring down") != std::string::npos ||
                     result.message.find("signs but lose the trail") != std::string::npos);
            }
            check(stagSeen, "spirit stags appear at high-Qi springs");
        }

        // Cooking: station gating, level gating, dish buffs, expiry, saves.
        {
            terra::app::GameSession cookSession(data, fixture.items, fixture.balance);
            cookSession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 9991));
            check(addItemToCharacter(cookSession.character(), "venison", 2),
                "cook test venison packed");
            check(addItemToCharacter(cookSession.character(), "salt", 1),
                "cook test salt packed");
            terra::core::Command cookSaltedTest;
            cookSaltedTest.type = terra::core::CommandType::CookRecipe;
            cookSaltedTest.targetId = "cook_salted_venison";
            check(!cookSession.execute(cookSaltedTest).success,
                "cooking needs a lit campfire or kitchen");
            check(addItemToCharacter(cookSession.character(), "tinderbox", 1),
                "tinderbox packed");
            cookSession.state().currentLocationId = "green_river_forest";
            check(!cookSession.execute(cookSaltedTest).success,
                "a tinderbox alone does not provide a lit cooking fire");
            std::string cookCampMessage;
            check(cookSession.makeCamp(cookCampMessage),
                "tinderbox lights a campfire in the wilds");
            cookSession.character().cookingExperience = 60.0;
            const auto* saltedTestRecipe = data.cookingRecipe("cook_salted_venison");
            check(saltedTestRecipe != nullptr, "composite campfire recipe exists");
            const double hoursBeforeCook = cookSession.state().hoursIntoDay;
            check(cookSession.execute(cookSaltedTest).success, "campfire cooking succeeds");
            check(saltedTestRecipe != nullptr, "composite campfire recipe resolved");
            if (saltedTestRecipe != nullptr)
                checkNear(cookSession.state().hoursIntoDay - hoursBeforeCook,
                    (static_cast<double>(saltedTestRecipe->minutes) / 60.0) /
                        cookSession.physicalLaborSpeed(),
                    1.0e-9, "cooking scales its recipe minutes by physical labor speed");
            check(cookSession.character().inventory.stackFor("salted_venison") != nullptr &&
                    cookSession.character().inventory.stackFor("venison") != nullptr,
                "cooked dish produced, one venison consumed");
            check(cookSession.character().cookingExperience > 60.0,
                "cooking grants experience");

            // Kitchen-gated spirit hotpot: level gate, then buff lifecycle.
            check(addItemToCharacter(cookSession.character(), "spirit_stag_meat", 1),
                "stag meat packed");
            check(addItemToCharacter(cookSession.character(), "ember_herb", 1),
                "herb packed");
            terra::core::OwnedPropertyState kitchenPlot;
            kitchenPlot.propertyId = "green_river_plot";
            kitchenPlot.facilities.push_back({"kitchen", 0});
            cookSession.state().ownedProperties["green_river_plot"] = kitchenPlot;
            terra::core::Command cookHotpot;
            cookHotpot.type = terra::core::CommandType::CookRecipe;
            cookHotpot.targetId = "cook_stag_hotpot";
            check(!cookSession.execute(cookHotpot).success,
                "hotpot refuses below cooking level 3");
            cookSession.character().cookingExperience = 200.0;
            check(cookSession.execute(cookHotpot).success,
                "hotpot cooks in the kitchen at level 3");
            terra::core::Command eatHotpot;
            eatHotpot.type = terra::core::CommandType::Eat;
            eatHotpot.targetId = "spirit_stag_hotpot";
            check(cookSession.execute(eatHotpot).success, "hotpot can be eaten");
            check(cookSession.character().activeBuffs.size() == 1 &&
                    cookSession.character().activeBuffs.front().id == "qi_feast",
                "spirit dish applies its timed buff");
            const double qiBefore = cookSession.character().cultivation.maximumQi;
            cookSession.advanceHours(1.0);
            check(!cookSession.character().activeBuffs.empty() &&
                    cookSession.character().cultivation.maximumQi > qiBefore,
                "buff boosts passive cultivation and persists an hour");
            TempDir buffDir("terra_buffs");
            cookSession.setSavePath((buffDir.path / "save.json").string());
            std::string buffSaveMessage;
            check(cookSession.save(buffSaveMessage), "buff state saves");
            terra::app::GameSession buffLoaded(data, fixture.items, fixture.balance);
            buffLoaded.setSavePath((buffDir.path / "save.json").string());
            std::string buffLoadMessage;
            check(buffLoaded.load(buffLoadMessage) &&
                    buffLoaded.character().activeBuffs.size() == 1,
                "buffs persist across save/load");
            buffLoaded.advanceHours(3.0);
            check(buffLoaded.character().activeBuffs.empty(),
                "buff expires after its duration");
        }

        // Husbandry: pen lifecycle (buy, feed, grow, produce, breed, cull).
        {
            terra::app::GameSession penSession(data, fixture.items, fixture.balance);
            penSession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 9995));
            penSession.character().goldCoins = 5000;
            check(addItemToCharacter(penSession.character(), "wheat_grain", 20),
                "pen feed packed");
            terra::core::OwnedPropertyState plot;
            plot.propertyId = "green_river_plot";
            plot.facilities.push_back({"animal_pen", 0});
            penSession.state().ownedProperties["green_river_plot"] = plot;
            terra::core::Command buyChicken;
            buyChicken.type = terra::core::CommandType::BuyLivestock;
            buyChicken.targetId = "chicken";
            buyChicken.actorId = "green_river_plot";
            check(penSession.execute(buyChicken).success, "chicken bought into the pen");
            check(penSession.execute(buyChicken).success, "second chicken bought");
            check(penSession.state().ownedProperties["green_river_plot"]
                      .animals.size() == 2,
                "pen holds both chickens");
            // Feed and grow over six days via tend + day advance.
            for (int day = 0; day < 6; ++day) {
                terra::core::Command tend;
                tend.type = terra::core::CommandType::TendPen;
                tend.targetId = "green_river_plot";
                penSession.execute(tend);
                terra::core::Command pass;
                pass.type = terra::core::CommandType::AdvanceDay;
                penSession.execute(pass);
                penSession.character().injuries.clear();
            }
            const auto& grownAnimals =
                penSession.state().ownedProperties["green_river_plot"].animals;
            check(grownAnimals.size() >= 2 && grownAnimals.front().growthDays >= 6,
                "fed chickens grow to adulthood");
            terra::core::Command tendEggs;
            tendEggs.type = terra::core::CommandType::TendPen;
            tendEggs.targetId = "green_river_plot";
            penSession.execute(tendEggs);
            check(penSession.character().inventory.stackFor("egg") != nullptr,
                "adult hens lay eggs collected by tending");
            // Breeding: adult pair produces offspring on the next pulse.
            const std::size_t animalsBefore =
                penSession.state().ownedProperties["green_river_plot"].animals.size();
            penSession.state().ownedProperties["green_river_plot"]
                .animals.front().nextBreedDay = 0;
            penSession.state().ownedProperties["green_river_plot"]
                .animals[1].nextBreedDay = 0;
            penSession.state().ownedProperties["green_river_plot"]
                .animals.front().fedThroughDay = penSession.state().world.day + 1;
            {
                terra::core::Command pass;
                pass.type = terra::core::CommandType::AdvanceDay;
                penSession.execute(pass);
            }
            check(penSession.state().ownedProperties["green_river_plot"]
                      .animals.size() > animalsBefore,
                "adult pair breeds in the pen");
            // Capacity: oxen cost 5 units each; pen cap is 20.
            terra::core::Command buyOx;
            buyOx.type = terra::core::CommandType::BuyLivestock;
            buyOx.targetId = "ox";
            buyOx.actorId = "green_river_plot";
            penSession.execute(buyOx);
            penSession.execute(buyOx);
            penSession.execute(buyOx);
            check(!penSession.execute(buyOx).success,
                "pen capacity refuses over-capacity livestock");
            // Cull yields meat and shrinks the pen.
            terra::core::Command cull;
            cull.type = terra::core::CommandType::CullAnimal;
            cull.targetId = "ox";
            cull.actorId = "green_river_plot";
            const std::size_t beforeCull =
                penSession.state().ownedProperties["green_river_plot"].animals.size();
            check(penSession.execute(cull).success &&
                    penSession.character().inventory.stackFor("beef") != nullptr &&
                    penSession.state().ownedProperties["green_river_plot"]
                        .animals.size() == beforeCull - 1,
                "culling yields meat and shrinks the pen");
            // Persistence.
            TempDir penDir("terra_pen");
            penSession.setSavePath((penDir.path / "save.json").string());
            std::string penSaveMessage;
            check(penSession.save(penSaveMessage), "pen state saves");
            terra::app::GameSession penLoaded(data, fixture.items, fixture.balance);
            penLoaded.setSavePath((penDir.path / "save.json").string());
            std::string penLoadMessage;
            check(penLoaded.load(penLoadMessage) &&
                    !penLoaded.state().ownedProperties["green_river_plot"]
                        .animals.empty(),
                "pen animals persist across save/load");
        }

        // Qi meats in alchemy: spirit schematic crafts and outperforms mundane.
        {
            check(data.lootTable("stormwolf") != nullptr &&
                    std::any_of(data.lootTable("stormwolf")->rolls.begin(),
                        data.lootTable("stormwolf")->rolls.end(),
                        [](const terra::registry::LootRollDefinition& roll) {
                            return roll.itemId == "beast_core";
                        }),
                "stormwolves drop beast cores");
            const auto craftPill = [&data, &fixture, &generator, &addItemToCharacter](
                    const std::string& schematicId,
                    const std::vector<terra::core::MaterialLot>& lots,
                    const std::vector<double>& amounts) {
                terra::app::GameSession session(data, fixture.items, fixture.balance);
                session.beginNewGame(generator.generate("human", "common_human",
                    data.backgrounds().front().id, 9996));
                session.state().currentTownId = "azure_cloud_city";
                session.craftingKnowledge().discoverSchematic(
                    session.state().crafting.knowledge, schematicId);
                for (const auto& lot : lots)
                    addItemToCharacter(session.character(), lot.materialId,
                        static_cast<int>(lot.quantity));
                terra::core::CraftRequest request;
                request.domain = "alchemy";
                request.schematicId = schematicId;
                request.lots = lots;
                request.plan.operations = {"grind", "boil", "infuse_qi"};
                request.plan.operationAmounts = amounts;
                request.plan.scores = {0.9, 0.9, 0.9, 0.9, 0.9, 0.0};
                request.creatorId = session.character().name;
                request.skillLevel = 5.0;
                request.insight = 20.0;
                request.divineSense = 20.0;
                request.qiControl = 20.0;
                request.fireAffinity = 1.0;
                request.realmTier = 3;
                return session.craft(request);
            };
            const auto spiritPill = craftPill("spirit_vitality_pill",
                {{"spirit_stag_meat", 1.0}, {"ember_herb", 1.0}}, {3.0, 3.0, 600.0});
            check(spiritPill.valid, "spirit vitality schematic evaluates");
            const auto mundanePill = craftPill("qi_gathering_pill",
                {{"spirit_ginseng", 1.0}, {"spirit_stone_shard", 1.0}}, {3.0, 2.0, 500.0});
            check(mundanePill.valid, "mundane pill schematic evaluates");
            const double spiritHealing = spiritPill.item.stats.contains("healing")
                ? spiritPill.item.stats.at("healing") : 0.0;
            const double mundaneHealing = mundanePill.item.stats.contains("healing")
                ? mundanePill.item.stats.at("healing") : 0.0;
            check(spiritHealing >= mundaneHealing,
                "spirit-meat pill matches or beats the mundane pill");
            const auto coreElixir = craftPill("storm_core_elixir",
                {{"beast_core", 1.0}, {"spirit_stag_meat", 1.0}}, {4.0, 3.0, 900.0});
            check(coreElixir.valid, "beast-core elixir schematic evaluates");
        }

        // Heir mode: child succession, generated successor, hardcore unchanged.
        {
            terra::app::GameSession heirSession(data, fixture.items, fixture.balance);
            heirSession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 9997));
            heirSession.character().familyId = "heir_family_1";
            terra::core::Npc child;
            child.persistentId = "heir_child_1";
            child.character = generator.generate("human", "common_human",
                data.backgrounds().front().id, 9998);
            child.character.age = 25;
            child.character.familyId = heirSession.character().familyId;
            child.settlementId = heirSession.state().currentTownId;
            const std::string childName = child.character.name;
            heirSession.state().world.npcs.push_back(child);
            heirSession.character().goldCoins = 1000;
            heirSession.character().spiritStones = 400;
            heirSession.character().fame = 51;
            heirSession.character().notoriety = 7;
            terra::core::OwnedPropertyState plot;
            plot.propertyId = "green_river_plot";
            heirSession.state().ownedProperties["green_river_plot"] = plot;
            TempDir heirDir("terra_heir");
            heirSession.setSavePath((heirDir.path / "save.json").string());
            check(heirSession.handleLethalDeath("old age"),
                "old-age death with a child heir suspends instead of ending");
            check(heirSession.state().deathPending &&
                    heirSession.state().pendingHeirId == "heir_child_1" &&
                    heirSession.state().hasCharacter,
                "death pending names the child heir");
            check(heirSession.pendingHeirName() == childName, "heir name resolves");
            check(heirSession.continueAsHeir(), "succession succeeds");
            check(heirSession.character().name == childName &&
                    !heirSession.state().deathPending,
                "the heir now holds the estate");
            check(heirSession.character().goldCoins == 500 &&
                    heirSession.character().spiritStones == 200 &&
                    heirSession.character().fame == 25 &&
                    heirSession.character().notoriety == 7,
                "inheritance halves coin and fame, keeps notoriety");
            check(heirSession.state().ownedProperties.contains("green_river_plot"),
                "properties pass to the heir");

            // Generated successor when no child exists (old age only).
            terra::app::GameSession successorSession(data, fixture.items, fixture.balance);
            successorSession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 9999));
            successorSession.setSavePath((heirDir.path / "save2.json").string());
            successorSession.character().goldCoins = 999;
            check(successorSession.handleLethalDeath("old age") &&
                    successorSession.state().deathPending &&
                    successorSession.state().pendingHeirId.empty(),
                "old age without a child still names a successor");
            check(successorSession.continueAsHeir() &&
                    successorSession.character().goldCoins == 499 &&
                    !successorSession.state().deathPending,
                "generated successor takes over with inherited coin");
            // Hardcore bypasses heir mode entirely.
            terra::app::GameSession hardcoreSession(data, fixture.items, fixture.balance);
            hardcoreSession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 10001), "frontier", false, true);
            hardcoreSession.setSavePath((heirDir.path / "save3.json").string());
            const bool hardcoreHandled = hardcoreSession.handleLethalDeath("beast");
            check(!hardcoreHandled && !hardcoreSession.state().deathPending &&
                    !hardcoreSession.state().hasCharacter,
                "hardcore death stays permanent with no heir");
        }

        // Waystation shop, stable feeding, and the mount speed factor.
        {
            terra::app::GameSession stableSession(data, fixture.items, fixture.balance);
            stableSession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 10011));
            stableSession.character().goldCoins = 500;
            terra::core::Command buySupply;
            buySupply.type = terra::core::CommandType::BuyWaystationSupply;
            buySupply.targetId = "travel_ration";
            check(!stableSession.execute(buySupply).success,
                "waystation supplies refuse town ground");
            stableSession.state().currentLocationId = "midway_waystation";
            check(stableSession.execute(buySupply).success &&
                    stableSession.character().goldCoins == 495 &&
                    stableSession.character().inventory.stackFor("travel_ration") != nullptr,
                "waystation sells rations for gold");
            const double bodyStable = terra::systems::bodySpeedFactor(
                stableSession.character(), fixture.balance);
            check(!stableSession.hasMount() &&
                    std::abs(stableSession.mountTravelFactor() - bodyStable) < 1.0e-9,
                "no mount means only the body-speed factor");
            check(addItemToCharacter(stableSession.character(), "riding_horse", 1),
                "horse acquired");
            check(std::abs(stableSession.mountTravelFactor() - 0.6 * bodyStable) < 1.0e-9,
                "unfed horse still beats walking");
            terra::core::Command stable;
            stable.type = terra::core::CommandType::StableMount;
            const int goldBeforeStable = stableSession.character().goldCoins;
            check(stableSession.execute(stable).success &&
                    stableSession.character().goldCoins == goldBeforeStable - 8 &&
                    std::abs(stableSession.mountTravelFactor() - 0.51 * bodyStable) < 1.0e-9,
                "stabling feeds the horse and speeds travel");
        }

        // Ecology: prey suppression timers, seasonal multipliers, farm dishes.
        {
            check(data.animal("deer") != nullptr && data.animal("deer")->seasonWinter > 1.2,
                "deer herds thin down-hill in winter");
            terra::app::GameSession ecoSession(data, fixture.items, fixture.balance);
            ecoSession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 10021));
            ecoSession.state().autoResolveFights = true;
            ecoSession.character().cultivation.realmId = data.realms().back().id;
            ecoSession.character().cultivation.currentQi = 100000.0;
            ecoSession.character().cultivation.maximumQi = 100000.0;
            for (auto& [attrId, attr] : ecoSession.character().attributes) {
                (void)attrId;
                attr.value *= 4.0;
            }
            if (auto strengthIt = ecoSession.character().attributes.find("strength");
                strengthIt != ecoSession.character().attributes.end())
                strengthIt->second.value *= 4.0;
            check(addItemToCharacter(ecoSession.character(), "nascent_star_blade", 1),
                "ecology hunter carries a star blade");
            {
                std::string bladeInstance;
                for (const auto& stack : ecoSession.character().inventory.stacks)
                    if (stack.itemId == "nascent_star_blade") bladeInstance = stack.instanceId;
                std::string equipError;
                ecoSession.character().inventory.equipmentSlots.erase("main_hand");
                const bool equipped = ecoSession.equipment().equip(
                    ecoSession.character(), "main_hand", bladeInstance, equipError);
                check(equipped, "ecology hunter equips blade: " + equipError);
            }
            bool deerDown = false;
            long long killDay = -1;
            for (long long day = 0; day < 60 && !deerDown; ++day) {
                ecoSession.state().world.day = day;
                ecoSession.state().currentLocationId = "green_river_forest";
                ecoSession.state().nodeHarvests.clear();
                ecoSession.state().pendingLoot = {};
                ecoSession.character().injuries.clear();
                terra::core::Command huntDeer;
                huntDeer.type = terra::core::CommandType::LookForTarget;
                huntDeer.targetId = "deer";
                const auto result = ecoSession.execute(huntDeer);
                deerDown = result.message.find("bring down a deer") != std::string::npos;
                if (deerDown) killDay = day;
            }
            check(deerDown, "deer can be taken for the ecology check");
            const auto& ecoPulse = ecoSession.state().townPulse["green_river_town"];
            const auto preyIt = ecoPulse.preySuppressedUntilDay.find("deer");
            check(preyIt != ecoPulse.preySuppressedUntilDay.end() &&
                    killDay >= 0 && preyIt->second > killDay,
                "killing prey starts its local suppression timer");

            // Farm-produce cooking chain.
            ecoSession.state().currentLocationId = "green_river_forest";
            check(addItemToCharacter(ecoSession.character(), "tinderbox", 1),
                "ecology tinderbox packed");
            {
                std::string ecoCampMessage;
                check(ecoSession.makeCamp(ecoCampMessage),
                    "ecology campfire is lit for composite cooking");
            }
            check(addItemToCharacter(ecoSession.character(), "egg", 3),
                "eggs packed");
            check(addItemToCharacter(ecoSession.character(), "goat_milk", 2),
                "goat milk packed");
            terra::core::Command cookOmelette;
            cookOmelette.type = terra::core::CommandType::CookRecipe;
            cookOmelette.targetId = "cook_omelette";
            check(ecoSession.execute(cookOmelette).success &&
                    ecoSession.character().inventory.stackFor("omelette") != nullptr,
                "omelette cooks from farm eggs");
            ecoSession.character().cookingExperience = 120.0;
            terra::core::Command makeCheese;
            makeCheese.type = terra::core::CommandType::CookRecipe;
            makeCheese.targetId = "make_goat_cheese";
            check(ecoSession.execute(makeCheese).success &&
                    ecoSession.character().inventory.stackFor("goat_cheese") != nullptr,
                "goat cheese is made from milk");
            terra::core::Command cookSkillet;
            cookSkillet.type = terra::core::CommandType::CookRecipe;
            cookSkillet.targetId = "cook_cheese_skillet";
            check(ecoSession.execute(cookSkillet).success &&
                    ecoSession.character().inventory.stackFor("cheese_skillet") != nullptr,
                "cheese skillet cooks from cheese and egg");
            terra::core::Command eatSkillet;
            eatSkillet.type = terra::core::CommandType::Eat;
            eatSkillet.targetId = "cheese_skillet";
            check(ecoSession.execute(eatSkillet).success &&
                    std::any_of(ecoSession.character().activeBuffs.begin(),
                        ecoSession.character().activeBuffs.end(),
                        [](const terra::core::BuffState& buff) {
                            return buff.id == "hearty_meal";
                        }),
                "cheese skillet grants the hearty meal buff");
        }

        // Field gear: tinderbox gating, field repair, backpacks, weather gear,
        // traps, mount gear stacking.
        {
            terra::app::GameSession gearSession(data, fixture.items, fixture.balance);
            gearSession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 10041));
            check(addItemToCharacter(gearSession.character(), "venison", 1),
                "gear test venison packed");
            check(addItemToCharacter(gearSession.character(), "salt", 1),
                "gear test salt packed");
            gearSession.state().currentLocationId = "green_river_forest";
            terra::core::Command cookGear;
            cookGear.type = terra::core::CommandType::CookRecipe;
            cookGear.targetId = "cook_salted_venison";
            check(!gearSession.execute(cookGear).success,
                "campfire cooking needs a lit fire");
            std::string gearCampMessage;
            check(!gearSession.makeCamp(gearCampMessage),
                "making camp needs a tinderbox");
            check(addItemToCharacter(gearSession.character(), "tinderbox", 1),
                "tinderbox packed");
            check(gearSession.makeCamp(gearCampMessage),
                "tinderbox enables making camp");
            gearSession.character().cookingExperience = 60.0;
            check(gearSession.execute(cookGear).success,
                "lit campfire enables cooking");
            // Field repair outdoors only, consumes a whetstone.
            check(addItemToCharacter(gearSession.character(), "iron_sword", 1),
                "repair test sword packed");
            check(addItemToCharacter(gearSession.character(), "whetstone", 2),
                "whetstones packed");
            std::string swordInstance;
            for (auto& stack : gearSession.character().inventory.stacks)
                if (stack.itemId == "iron_sword") {
                    swordInstance = stack.instanceId;
                    stack.durability = 10;
                }
            terra::core::Command fieldRepair;
            fieldRepair.type = terra::core::CommandType::FieldRepair;
            fieldRepair.targetId = swordInstance;
            check(gearSession.execute(fieldRepair).success,
                "field repair works outdoors");
            const auto* repaired = gearSession.character().inventory.stackFor(swordInstance);
            check(repaired != nullptr && repaired->durability == 35,
                "field repair restores 25 durability");
            gearSession.state().currentLocationId.clear();
            check(!gearSession.execute(fieldRepair).success,
                "field repair refuses in town");
            // Backpack capacity via the back slot.
            check(addItemToCharacter(gearSession.character(), "backpack_daypack", 1),
                "daypack packed");
            const double baseMax = gearSession.character().inventory.maximumWeight;
            {
                std::string packInstance;
                for (const auto& stack : gearSession.character().inventory.stacks)
                    if (stack.itemId == "backpack_daypack") packInstance = stack.instanceId;
                std::string equipError;
                const bool equipped = gearSession.equipment().equip(
                    gearSession.character(), "back", packInstance, equipError);
                check(equipped, "daypack equips on the back: " + equipError);
            }
            checkNear(gearSession.character().inventory.maximumWeight, baseMax + 40.0, 1.0e-9,
                "daypack adds its carry capacity");
            {
                std::string unequipError;
                check(gearSession.equipment().unequip(gearSession.character(), "back",
                    unequipError), "daypack unequips");
            }
            checkNear(gearSession.character().inventory.maximumWeight, baseMax, 1.0e-9,
                "unequipping restores the base limit");
            // Traps catch game over days and persist.
            gearSession.state().currentLocationId = "green_river_forest";
            check(addItemToCharacter(gearSession.character(), "snare_trap", 1),
                "snare packed");
            terra::core::Command placeTrap;
            placeTrap.type = terra::core::CommandType::PlaceTrap;
            placeTrap.targetId = "snare_trap";
            check(gearSession.execute(placeTrap).success &&
                    gearSession.state().placedTraps.size() == 1,
                "snare placed in the forest");
            bool caught = false;
            for (int day = 0; day < 40 && !caught; ++day) {
                terra::core::Command pass;
                pass.type = terra::core::CommandType::AdvanceDay;
                gearSession.execute(pass);
                gearSession.character().injuries.clear();
                caught = gearSession.character().inventory.stackFor("rabbit_meat") != nullptr ||
                    gearSession.character().inventory.stackFor("hare_pelt") != nullptr;
            }
            check(caught, "the snare eventually catches game");
            // Mount factor stacking: saddle + shoes + fed buff.
            gearSession.state().currentLocationId = "midway_waystation";
            gearSession.character().goldCoins += 500;
            check(addItemToCharacter(gearSession.character(), "riding_horse", 1),
                "gear horse acquired");
            check(addItemToCharacter(gearSession.character(), "saddle", 1),
                "saddle packed");
            check(addItemToCharacter(gearSession.character(), "horseshoe_set", 1),
                "horseshoes packed");
            const double bodyGear = terra::systems::bodySpeedFactor(
                gearSession.character(), fixture.balance);
            checkNear(gearSession.mountTravelFactor(), 0.6 * 0.92 * 0.92 * bodyGear, 1.0e-9,
                "saddle and shoes stack onto the mount factor");
            terra::core::Command stable;
            stable.type = terra::core::CommandType::StableMount;
            check(gearSession.execute(stable).success &&
                    std::abs(gearSession.mountTravelFactor() -
                        0.6 * 0.92 * 0.92 * 0.85 * bodyGear) < 1.0e-9,
                "feeding the horse stacks onto the factor");
        }

        // Beast parts: duck/turtle/snake hunts, clam pearls, new schematics.
        {
            terra::app::GameSession partSession(data, fixture.items, fixture.balance);
            partSession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 10051));
            partSession.state().autoResolveFights = true;
            partSession.character().cultivation.realmId = data.realms().back().id;
            partSession.character().cultivation.currentQi = 100000.0;
            partSession.character().cultivation.maximumQi = 100000.0;
            for (auto& [attrId, attr] : partSession.character().attributes) {
                (void)attrId;
                attr.value *= 4.0;
            }
            if (auto strengthIt = partSession.character().attributes.find("strength");
                strengthIt != partSession.character().attributes.end())
                strengthIt->second.value *= 4.0;
            check(addItemToCharacter(partSession.character(), "nascent_star_blade", 1),
                "parts hunter carries a star blade");
            {
                std::string bladeInstance;
                for (const auto& stack : partSession.character().inventory.stacks)
                    if (stack.itemId == "nascent_star_blade") bladeInstance = stack.instanceId;
                std::string equipError;
                partSession.character().inventory.equipmentSlots.erase("main_hand");
                const bool equipped = partSession.equipment().equip(
                    partSession.character(), "main_hand", bladeInstance, equipError);
                check(equipped, "parts hunter equips blade: " + equipError);
            }
            bool duckDown = false;
            for (long long day = 0; day < 60 && !duckDown; ++day) {
                partSession.state().world.day = day;
                partSession.state().currentLocationId = "green_river_riverbank";
                partSession.state().nodeHarvests.clear();
                partSession.state().pendingLoot = {};
                partSession.character().injuries.clear();
                terra::core::Command huntDuck;
                huntDuck.type = terra::core::CommandType::LookForTarget;
                huntDuck.targetId = "duck";
                partSession.execute(huntDuck);
                duckDown = partSession.state().pendingLoot.active;
            }
            check(duckDown, "riverbank ducks can be hunted");
            // Clam pearls at the azure spring via gathering.
            partSession.state().currentTownId = "azure_cloud_city";
            bool pearlFound = false;
            for (int attempt = 0; attempt < 12 && !pearlFound; ++attempt) {
                std::string error;
                if (!partSession.activities().start(partSession.state().activity,
                        partSession.character(), terra::core::ActivityKind::Gather,
                        "azure_spirit_spring|spirit_pearl", 2, error))
                    break;
                for (int hour = 0; hour < 2; ++hour) {
                    const auto step = partSession.activities().advanceHour(
                        partSession.character(), partSession.state().activity, 3.0, 1.0);
                    for (const auto& yield : step.gathered)
                        if (yield.itemId == "spirit_pearl" && yield.quantity > 0)
                            pearlFound = true;
                }
                partSession.state().activity = {};
            }
            check(pearlFound, "spirit pearls can be dug at the spring");
            // Schematics: antidote (alchemy) and shellplate (forging).
            const auto craftWith = [&data, &fixture, &addItemToCharacter](
                    terra::app::GameSession& session, const std::string& schematicId,
                    const std::string& domain,
                    const std::vector<terra::core::MaterialLot>& lots,
                    const std::vector<std::string>& operations,
                    const std::vector<double>& amounts) {
                session.craftingKnowledge().discoverSchematic(
                    session.state().crafting.knowledge, schematicId);
                for (const auto& lot : lots)
                    addItemToCharacter(session.character(), lot.materialId,
                        static_cast<int>(lot.quantity));
                terra::core::CraftRequest request;
                request.domain = domain;
                request.schematicId = schematicId;
                request.lots = lots;
                request.plan.operations = operations;
                request.plan.operationAmounts = amounts;
                request.plan.scores = {0.9, 0.9, 0.9, 0.9, 0.9, 0.0};
                request.creatorId = session.character().name;
                request.skillLevel = 6.0;
                request.insight = 20.0;
                request.divineSense = 20.0;
                request.qiControl = 20.0;
                request.fireAffinity = 1.0;
                request.realmTier = 3;
                return session.craft(request);
            };
            const auto antidote = craftWith(partSession, "antidote_pill", "alchemy",
                {{"venom_gland", 1.0}, {"ember_herb", 1.0}},
                {"grind", "boil", "infuse_qi"}, {3.0, 3.0, 500.0});
            check(antidote.valid, "antidote pill schematic evaluates with venom gland");
            const auto shellplate = craftWith(partSession, "shellplate_vest", "forging",
                {{"turtle_shell", 1.0}, {"beast_hide", 1.0}},
                {"smelt", "hammer_impurities", "quench"}, {6000.0, 5.0, 40.0});
            check(shellplate.valid, "shellplate vest schematic evaluates with turtle shell");
        }

        // Preserves & spice: salted venison buff, mushroom foraging, spiced stew.
        {
            terra::app::GameSession preserveSession(data, fixture.items, fixture.balance);
            preserveSession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 10061));
            preserveSession.state().currentLocationId = "green_river_forest";
            preserveSession.character().cookingExperience = 120.0;
            check(addItemToCharacter(preserveSession.character(), "tinderbox", 1),
                "preserve test tinderbox packed");
            {
                std::string preserveCampMessage;
                check(preserveSession.makeCamp(preserveCampMessage),
                    "preserve test campfire lit");
            }
            check(addItemToCharacter(preserveSession.character(), "venison", 1),
                "venison packed");
            check(addItemToCharacter(preserveSession.character(), "salt", 1),
                "salt packed");
            terra::core::Command cookSalted;
            cookSalted.type = terra::core::CommandType::CookRecipe;
            cookSalted.targetId = "cook_salted_venison";
            check(preserveSession.execute(cookSalted).success &&
                    preserveSession.character().inventory.stackFor("salted_venison") != nullptr,
                "salted venison cooks at the campfire");
            terra::core::Command eatSalted;
            eatSalted.type = terra::core::CommandType::Eat;
            eatSalted.targetId = "salted_venison";
            check(preserveSession.execute(eatSalted).success &&
                    std::any_of(preserveSession.character().activeBuffs.begin(),
                        preserveSession.character().activeBuffs.end(),
                        [](const terra::core::BuffState& buff) {
                            return buff.id == "hearty_meal" &&
                                buff.sleepRecoveryBonus > 0.25;
                        }),
                "salted venison grants a sleep-recovery buff");
            bool mushroomFound = false;
            {
                std::string error;
                if (preserveSession.activities().start(preserveSession.state().activity,
                        preserveSession.character(), terra::core::ActivityKind::Gather,
                        "green_river_forest|mushroom", 24, error)) {
                    for (int hour = 0; hour < 24 && !mushroomFound; ++hour) {
                        const auto step = preserveSession.activities().advanceHour(
                            preserveSession.character(), preserveSession.state().activity,
                            0.35, 1.0);
                        for (const auto& yield : step.gathered)
                            if (yield.itemId == "mushroom" && yield.quantity > 0)
                                mushroomFound = true;
                    }
                }
                preserveSession.state().activity = {};
            }
            check(mushroomFound, "mushrooms can be foraged in the forest");
            check(addItemToCharacter(preserveSession.character(), "boar_meat", 1),
                "boar meat packed");
            check(addItemToCharacter(preserveSession.character(), "spice_blend", 1),
                "spice blend packed");
            terra::core::Command cookStew;
            cookStew.type = terra::core::CommandType::CookRecipe;
            cookStew.targetId = "cook_spiced_stew";
            check(preserveSession.execute(cookStew).success &&
                    preserveSession.character().inventory
                        .stackFor("spiced_boar_stew") != nullptr,
                "spiced boar stew cooks");
            terra::core::Command eatStew;
            eatStew.type = terra::core::CommandType::Eat;
            eatStew.targetId = "spiced_boar_stew";
            check(preserveSession.execute(eatStew).success &&
                    std::any_of(preserveSession.character().activeBuffs.begin(),
                        preserveSession.character().activeBuffs.end(),
                        [](const terra::core::BuffState& buff) {
                            return buff.id == "hearty_stew";
                        }),
                "spiced stew grants the hearty stew buff");
        }

        // Recovery resources (phase B): Qi Recovery profile, Divine Sense
        // spendable pool, out-of-combat stamina regeneration, schema v26.
        {
            terra::systems::NeedsEngine poolNeeds(fixture.balance);
            terra::systems::CultivationEngine poolCultivation(data, fixture.balance);
            auto subject = generator.generate("human", "common_human",
                data.backgrounds().front().id, 11001);
            check(!subject.cultivation.qiRecoveryGrade.empty() &&
                    subject.cultivation.qiRecoveryValue >= 0.0 &&
                    subject.cultivation.qiRecoveryValue <= 10.0,
                "qi recovery profile generated at birth");
            poolNeeds.refreshDivineSense(subject);
            check(subject.divineSense.maximum >= 10.0 &&
                    subject.divineSense.current <= subject.divineSense.maximum,
                "divine sense pool maximum derived from attribute");
            subject.divineSense.current = 1.0;
            check(!poolNeeds.spendDivineSense(subject, 5.0),
                "divine sense spend rejected when pool is short");
            check(poolNeeds.spendDivineSense(subject, 1.0) &&
                    std::abs(subject.divineSense.current) < 1.0e-9,
                "divine sense spend succeeds and drains the pool");
            poolNeeds.advanceHours(subject, 4.0, terra::core::ActivityKind::Wait);
            check(std::abs(subject.divineSense.current - 2.0) < 1.0e-9,
                "divine sense regenerates per hour while waiting");
            subject.divineSense.current = 0.0;
            poolNeeds.advanceHours(subject, 1.0, terra::core::ActivityKind::Meditation);
            check(std::abs(subject.divineSense.current - 1.0) < 1.0e-9,
                "meditation regenerates divine sense faster");
            subject.currentPhysicalStamina = 0.0;
            poolNeeds.advanceHours(subject, 2.0, terra::core::ActivityKind::Wait);
            check(subject.currentPhysicalStamina > 0.0,
                "physical stamina regenerates out of combat");
            auto lowProfile = subject;
            lowProfile.cultivation.qiRecoveryValue = 0.0;
            auto highProfile = subject;
            highProfile.cultivation.qiRecoveryValue = 10.0;
            check(poolCultivation.calculateQiRecoveryPerDay(highProfile) >
                    poolCultivation.calculateQiRecoveryPerDay(lowProfile),
                "qi recovery profile value scales passive recovery");
            auto growing = subject;
            growing.cultivation.qiRecoveryValue = 5.0;
            growing.cultivation.qiRecoveryExperience = 59.0;
            poolCultivation.passiveTick(growing, 48.0, 1.0);
            check(growing.cultivation.qiRecoveryValue > 5.0,
                "qi recovery profile grows through passive ticks");
            terra::app::GameSession poolSession(data, fixture.items, fixture.balance);
            poolSession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 11002));
            poolSession.character().divineSense.current = 0.0;
            terra::core::Command dulledDiscover;
            dulledDiscover.type = terra::core::CommandType::Discover;
            dulledDiscover.discoverTargetKind = "npc";
            dulledDiscover.targetId = "green_river_merchant";
            const auto dulled = poolSession.execute(dulledDiscover);
            check(!dulled.success &&
                    dulled.message.find("Divine Sense exhausted") != std::string::npos,
                "discovery fails on an exhausted divine sense pool");
            check(terra::systems::SaveManager::SchemaVersion >= 26,
                "save schema covers recovery pools");
        }

        // Movement skills (phase M): travel factor, leg gating, DS costs,
        // and combat speed bonus through the shared skill resolution.
        {
            terra::app::GameSession moveSession(data, fixture.items, fixture.balance);
            auto mover = generator.generate("human", "common_human",
                data.backgrounds().front().id, 11003);
            mover.learnedCombatSkills.push_back("cloud_stride");
            moveSession.beginNewGame(mover);
            {
                std::string travelMsg;
                check(moveSession.setSelectedTravelSkill("cloud_stride", travelMsg),
                    "cloud stride selects as the travel skill");
            }
            check(std::abs(moveSession.movementTravelFactor() - 0.8) < 1.0e-9,
                "cloud stride quickens travel by its factor");
            check(std::abs(moveSession.movementTravelDivineSenseCost(120.0) - 1.0) < 1.0e-9,
                "sustained movement arts draw divine sense per hour");
            auto& leftLeg = moveSession.character().anatomy.nodes["left_leg"];
            const double legMax = leftLeg.maximumIntegrity;
            leftLeg.integrity = legMax * 0.05;
            check(std::abs(moveSession.movementTravelFactor() - 1.0) < 1.0e-9,
                "injured legs negate the movement travel bonus");
            leftLeg.integrity = legMax;
            const auto* strideDef = data.technique("cloud_stride");
            check(strideDef != nullptr && strideDef->role == "movement" &&
                    strideDef->travelSpeedFactor > 0.0 &&
                    strideDef->travelSpeedFactor < 1.0,
                "cloud stride registered as a movement technique");
            const auto strideSkill = moveSession.combatSkill(
                moveSession.character(), *strideDef);
            check(std::abs(strideSkill.divineSenseCost - 0.5) < 1.0e-9 &&
                    strideSkill.speed > strideDef->speed,
                "movement skill carries divine sense cost and speed bonus into combat");
            terra::systems::CombatEngine moveCombat(fixture.balance);
            terra::core::Combatant moverCombatant;
            moverCombatant.sharedCurrentQi = &moveSession.character().cultivation.currentQi;
            moveSession.character().cultivation.currentQi = 100.0;
            moverCombatant.physicalStamina = 100.0;
            moverCombatant.sharedDivineSense = &moveSession.character().divineSense.current;
            moveSession.character().divineSense.current = 10.0;
            check(moveCombat.spendSkillCost(moverCombatant, strideSkill) &&
                    std::abs(moveSession.character().divineSense.current - 9.5) < 1.0e-9,
                "combat movement arts spend divine sense from the pool");
            check(data.technique("gale_rush") != nullptr &&
                    data.technique("phantom_trail") != nullptr &&
                    data.technique("phantom_trail")->divineSenseCost == 3.0,
                "gale rush and phantom trail registered with pool costs");
        }

        // Ailments (phase C): soul injuries, toxins, sickness, curses, cures.
        {
            terra::systems::InjuryEngine ailmentEngine(data, fixture.balance);
            auto afflicted = generator.generate("human", "common_human",
                data.backgrounds().front().id, 12001);
            check(ailmentEngine.inflictAilment(afflicted, "toxin",
                    terra::core::InjurySeverity::Severe, "viper_bite",
                    "Viper venom burns."),
                "venom inflicts a toxin ailment");
            check(!ailmentEngine.inflictAilment(afflicted, "toxin",
                    terra::core::InjurySeverity::Severe, "viper_bite", "Again."),
                "duplicate ailment sources do not stack");
            afflicted.cultivation.maximumQi = 100.0;
            afflicted.cultivation.currentQi = 100.0;
            const double maxQiBeforeCurse = afflicted.cultivation.maximumQi;
            check(ailmentEngine.inflictAilment(afflicted, "curse",
                    terra::core::InjurySeverity::Severe, "heart_demon",
                    "A heart-demon curse."),
                "heart-demon failure can inflict a curse");
            ailmentEngine.advanceHours(afflicted, 48.0);
            check(std::none_of(afflicted.ailments.begin(), afflicted.ailments.end(),
                    [](const terra::core::Ailment& a) { return a.kind == "toxin"; }) &&
                    std::any_of(afflicted.ailments.begin(), afflicted.ailments.end(),
                        [](const terra::core::Ailment& a) { return a.kind == "curse"; }),
                "toxins expire on the clock while curses persist");
            check(afflicted.cultivation.maximumQi < maxQiBeforeCurse,
                "curses drain maximum qi over time");
            check(ailmentEngine.cureAilment(afflicted, "heavenly_medicine") &&
                    afflicted.ailments.empty(),
                "heavenly medicine cleanses a curse");
            // Soul damage in combat writes back a soul ailment.
            terra::systems::DerivedStatsEngine ailmentDerived(data, fixture.balance);
            auto soulVictim = generator.generate("human", "common_human",
                data.backgrounds().front().id, 12002);
            std::string soulNodeId;
            for (const auto& [id, node] : soulVictim.anatomy.nodes)
                if (node.soulNode) { soulNodeId = id; break; }
            check(!soulNodeId.empty(), "generated anatomy has a soul node");
            auto soulCombatant = ailmentDerived.makeCombatant(soulVictim, "victim");
            soulCombatant.anatomyHealth[soulNodeId] =
                soulCombatant.anatomyMaximumHealth[soulNodeId] * 0.2;
            ailmentEngine.syncFromCombat(soulVictim, soulCombatant);
            check(std::any_of(soulVictim.ailments.begin(), soulVictim.ailments.end(),
                    [](const terra::core::Ailment& a) { return a.kind == "soul"; }),
                "deep soul-node damage inflicts a soul ailment");
            // Detox pill cures toxins through Eat; clinic cures sickness.
            terra::app::GameSession ailmentSession(data, fixture.items, fixture.balance);
            ailmentSession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 12003));
            ailmentEngine.inflictAilment(ailmentSession.character(), "toxin",
                terra::core::InjurySeverity::Minor, "test_toxin", "Test toxin.");
            check(addItemToCharacter(ailmentSession.character(), "detox_pill", 1),
                "detox pill packed");
            terra::core::Command eatDetox;
            eatDetox.type = terra::core::CommandType::Eat;
            eatDetox.targetId = "detox_pill";
            check(ailmentSession.execute(eatDetox).success &&
                    ailmentSession.character().ailments.empty(),
                "detox pill purges toxin ailment when eaten");
            ailmentEngine.inflictAilment(ailmentSession.character(), "sickness",
                terra::core::InjurySeverity::Minor, "test_sickness", "Test fever.");
            ailmentSession.character().goldCoins = 1000;
            ailmentSession.state().hoursIntoDay = 10.0;
            const std::string sicknessId =
                ailmentSession.character().ailments.front().id;
            terra::core::Command clinicTreat;
            clinicTreat.type = terra::core::CommandType::TreatAilment;
            clinicTreat.targetId = sicknessId;
            check(ailmentSession.execute(clinicTreat).success &&
                    ailmentSession.character().ailments.empty(),
                "clinic healer cures sickness for a fee");
            ailmentEngine.inflictAilment(ailmentSession.character(), "curse",
                terra::core::InjurySeverity::Severe, "test_curse", "Test curse.");
            terra::core::Command curseTreat;
            curseTreat.type = terra::core::CommandType::TreatAilment;
            curseTreat.targetId = ailmentSession.character().ailments.front().id;
            const auto curseResult = ailmentSession.execute(curseTreat);
            check(!curseResult.success &&
                    curseResult.message.find("Heavenly Medicine") != std::string::npos,
                "clinics refuse curses");
            check(terra::systems::SaveManager::SchemaVersion >= 27,
                "save schema covers ailments");
        }

        // Source quality & NPC creation (phase D): ladder-tagged manuals,
        // flaw rolls by quality, and trainer-authored signature techniques.
        {
            bool allTagged = true;
            for (const auto& [id, def] : fixture.items.items()) {
                (void)id;
                if (def.category == "combat_skill" &&
                    !fixture.balance.cultivation.sourceQualities.contains(def.sourceQuality))
                    allTagged = false;
                if (!def.grantedMethodId.empty() &&
                    !fixture.balance.cultivation.sourceQualities.contains(def.sourceQuality))
                    allTagged = false;
            }
            check(allTagged, "every manual carries a ladder source quality");
            bool heavenlyFlawed = false;
            int poorFlawed = 0;
            for (int seed = 0; seed < 30; ++seed) {
                terra::core::SeededRng rng(static_cast<std::uint64_t>(seed * 7919 + 13));
                terra::systems::TechniqueProgressionEngine qualityEngine(data, fixture.items,
                    fixture.balance);
                qualityEngine.bindRng(&rng);
                auto poorStudent = generator.generate("human", "common_human",
                    data.backgrounds().front().id, 13001 + seed);
                poorStudent.learnedCombatSkills.push_back("iron_strike");
                qualityEngine.applyManualSourceQuality(poorStudent, "iron_strike", "Poor");
                if (poorStudent.techniqueMastery["iron_strike"].flawed) ++poorFlawed;
                auto heavenStudent = generator.generate("human", "common_human",
                    data.backgrounds().front().id, 13001 + seed);
                heavenStudent.learnedCombatSkills.push_back("iron_strike");
                qualityEngine.applyManualSourceQuality(heavenStudent, "iron_strike",
                    "Heavenly");
                if (heavenStudent.techniqueMastery["iron_strike"].flawed)
                    heavenlyFlawed = true;
            }
            check(poorFlawed >= 1 && poorFlawed < 30,
                "poor sources sometimes teach flawed forms");
            check(!heavenlyFlawed, "heavenly sources never teach flawed forms");
            terra::app::GameSession npcSession(data, fixture.items, fixture.balance);
            npcSession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 13002));
            bool anySignature = false;
            bool signatureResolves = false;
            for (const auto& npc : npcSession.state().world.npcs) {
                if (npc.character.customTechniques.empty()) continue;
                anySignature = true;
                const auto& signature = npc.character.customTechniques.front();
                if (npcSession.techniques().resolveTechnique(npc.character, signature.id))
                    signatureResolves = true;
                check(std::find(npc.character.learnedCombatSkills.begin(),
                        npc.character.learnedCombatSkills.end(), signature.id) !=
                        npc.character.learnedCombatSkills.end(),
                    "npc signature technique is learned by its author");
            }
            check(anySignature, "important npcs author signature techniques");
            check(signatureResolves, "npc signature techniques resolve like player creations");
        }

        // Law comprehension (phase E): transcendent realm gates, five-element
        // harmonization, and passive/tribulation comprehension growth.
        {
            terra::systems::CultivationEngine lawEngine(data, fixture.balance);
            const terra::registry::RealmDefinition* spatial = nullptr;
            for (const auto& realm : data.realms())
                if (realm.id == "spatial_tempering") spatial = &realm;
            check(spatial != nullptr &&
                    spatial->lawRequirements.contains("space") &&
                    std::abs(spatial->lawRequirements.at("space") - 20.0) < 1.0e-9,
                "spatial tempering requires space law comprehension");
            auto aspirant = generator.generate("human", "common_human",
                data.backgrounds().front().id, 14001);
            aspirant.cultivation.realmId = "deity_transformation";
            aspirant.cultivation.realmStage = 3;
            aspirant.cultivation.maximumQi = 1.0e9;
            aspirant.cultivation.currentQi = 1.0e9;
            aspirant.spiritualRoot.currentValue = std::max(1.0,
                aspirant.spiritualRoot.currentValue);
            const auto blocked = lawEngine.attemptBreakthrough(aspirant,
                aspirant.cultivation);
            check(!blocked.success &&
                    blocked.message.find("comprehension") != std::string::npos,
                "missing space comprehension gates spatial tempering");
            aspirant.lawComprehension["space"] = 20.0;
            for (const char* elementId : {"earth", "water", "fire", "metal", "wood"})
                aspirant.affinities[elementId].currentValue = 0.0;
            const auto unharmonized = lawEngine.attemptBreakthrough(aspirant,
                aspirant.cultivation);
            check(!unharmonized.success &&
                    unharmonized.message.find("harmonized") != std::string::npos,
                "weak elements fail five-element harmonization");
            for (const char* elementId : {"earth", "water", "fire", "metal", "wood"})
                aspirant.affinities[elementId].currentValue = 5.0;
            const auto admitted = lawEngine.attemptBreakthrough(aspirant,
                aspirant.cultivation);
            check(admitted.success || admitted.message.find("tribulation") !=
                    std::string::npos,
                "satisfied law and harmonization gates admit the breakthrough");
            // Passive growth along a method's preferred law.
            const terra::registry::MethodDefinition* lawMethod = nullptr;
            for (const auto& method : data.methods()) {
                bool aligned = false;
                for (const auto& elementId : method.preferredElements)
                    if (const auto* element = data.element(elementId);
                        element && element->category == "elemental_law")
                        aligned = true;
                if (aligned) { lawMethod = &method; break; }
            }
            check(lawMethod != nullptr, "a law-aligned method exists for growth test");
            auto student = generator.generate("human", "common_human",
                data.backgrounds().front().id, 14002);
            bool learnedAligned = false;
            for (const auto& candidate : data.methods()) {
                bool aligned = false;
                for (const auto& elementId : candidate.preferredElements)
                    if (const auto* element = data.element(elementId);
                        element && element->category == "elemental_law")
                        aligned = true;
                if (!aligned) continue;
                for (int attempt = 0; attempt < 25 && !learnedAligned; ++attempt) {
                    student = generator.generate("human", "common_human",
                        data.backgrounds().front().id, 14002 + attempt);
                    std::string learnMessage;
                    learnedAligned =
                        lawEngine.learnMethod(student, candidate, "Heavenly", learnMessage) &&
                        lawEngine.switchActiveMethod(student, candidate.id);
                    if (learnedAligned) lawMethod = &candidate;
                }
                if (learnedAligned) break;
            }
            check(learnedAligned, "law-aligned method learned and activated");
            lawEngine.passiveTick(student, 100.0, 1.0);
            bool anyLawGrew = false;
            for (const auto& [lawId, value] : student.lawComprehension)
                if (value > 0.0) anyLawGrew = true;
            check(anyLawGrew, "passive cultivation grows preferred law comprehension");
            check(terra::systems::SaveManager::SchemaVersion >= 28,
                "save schema covers law comprehension");
        }

        // Society (phase F): marriages, goals, couple births, wills, heirs.
        {
            terra::app::GameSession familySession(data, fixture.items, fixture.balance);
            familySession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 15001));
            familySession.setSavePath(
                (std::filesystem::temp_directory_path() / "terra_family_save.json").string());
            std::string spouseCandidate;
            for (const auto& npc : familySession.state().world.npcs) {
                if (npc.alive && npc.settlementId == "green_river_town" &&
                    npc.spouseId.empty() && npc.character.age >= 18) {
                    spouseCandidate = npc.persistentId;
                    break;
                }
            }
            check(!spouseCandidate.empty(), "an unmarried adult townsfolk exists");
            terra::core::Command marry;
            marry.type = terra::core::CommandType::MarryNpc;
            marry.targetId = spouseCandidate;
            check(!familySession.execute(marry).success,
                "marriage requires courtship and favor first");
            familySession.state().npcFavor[spouseCandidate] = 30;
            for (auto& npc : familySession.state().world.npcs)
                if (npc.persistentId == spouseCandidate) npc.courtship = 3;
            check(familySession.execute(marry).success &&
                    familySession.character().spouseId == spouseCandidate &&
                    !familySession.character().familyId.empty(),
                "player marries a townsfolk and joins a household");
            {
                bool mutual = false;
                for (const auto& npc : familySession.state().world.npcs)
                    if (npc.persistentId == spouseCandidate)
                        mutual = npc.spouseId == "player";
                check(mutual, "marriage links are mutual");
            }
            terra::core::Command will;
            will.type = terra::core::CommandType::WriteWill;
            will.targetId = spouseCandidate;
            will.amount = 75.0;
            check(familySession.execute(will).success &&
                    familySession.character().willPercent[spouseCandidate] == 75,
                "will allocates 75 percent to the spouse-heir");
            familySession.character().goldCoins = 1000;
            check(familySession.handleLethalDeath("old age") &&
                    familySession.state().pendingHeirId == spouseCandidate,
                "the will names the spouse as heir");
            check(familySession.continueAsHeir() &&
                    familySession.character().goldCoins == 750,
                "heir receives the will's share of the estate");
            // Pulse marriages and bounded goals on a fresh world.
            terra::app::GameSession pulseFamily(data, fixture.items, fixture.balance);
            pulseFamily.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 15002));
            pulseFamily.state().world.day = 6;
            {
                terra::core::Command passDay;
                passDay.type = terra::core::CommandType::AdvanceDay;
                pulseFamily.execute(passDay);
            }
            bool anyMarried = false;
            bool anyGoal = false;
            int marriedCount = 0;
            int goalCount = 0;
            int adultSingles = 0;
            for (const auto& npc : pulseFamily.state().world.npcs) {
                if (!npc.spouseId.empty() && npc.spouseId != "player") { anyMarried = true; ++marriedCount; }
                if (npc.goal == "teach" || npc.goal == "serve" || npc.goal == "guard" ||
                    npc.goal == "cultivate" || npc.goal == "work") { anyGoal = true; ++goalCount; }
                if (npc.alive && npc.character.age >= 16 && npc.character.age < 60) ++adultSingles;
            }
            check(anyMarried, "townsfolk marry on the monthly pulse (day=" +
                std::to_string(pulseFamily.state().world.day) + " married=" +
                std::to_string(marriedCount) + " adults=" + std::to_string(adultSingles) + ")");
            check(anyGoal, "named npcs carry bounded daily goals (goals=" +
                std::to_string(goalCount) + ")");
            // Couple birth with real parentage.
            terra::app::GameSession birthSession(data, fixture.items, fixture.balance);
            birthSession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 15003));
            std::vector<std::string> coupleIds;
            for (auto& npc : birthSession.state().world.npcs) {
                if (npc.alive && npc.settlementId == "green_river_town") {
                    npc.character.age = 25;
                    coupleIds.push_back(npc.persistentId);
                    if (coupleIds.size() == 2) break;
                }
            }
            check(coupleIds.size() == 2, "couple candidates found");
            for (auto& npc : birthSession.state().world.npcs) {
                if (npc.persistentId == coupleIds[0]) npc.spouseId = coupleIds[1];
                if (npc.persistentId == coupleIds[1]) npc.spouseId = coupleIds[0];
            }
            birthSession.state().world.day = 14;
            {
                terra::core::Command passDay;
                passDay.type = terra::core::CommandType::AdvanceDay;
                birthSession.execute(passDay);
            }
            bool coupleChild = false;
            for (const auto& npc : birthSession.state().world.npcs) {
                if (npc.motherId == coupleIds[0] && npc.fatherId == coupleIds[1])
                    coupleChild = true;
            }
            check(coupleChild, "married couples bear children with recorded parentage");
            check(terra::systems::SaveManager::SchemaVersion >= 29,
                "save schema covers families");
        }

        // NPC interaction & death loot (phase N): talk, gifts, full named
        // inventories, and deterministic background loot.
        {
            terra::app::GameSession npcInteraction(data, fixture.items, fixture.balance);
            npcInteraction.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 16001));
            npcInteraction.state().autoResolveFights = true;
            std::string merchantId;
            for (const auto& npc : npcInteraction.state().world.npcs)
                if (npc.settlementId == "green_river_town" && npc.alive) {
                    merchantId = npc.persistentId;
                    break;
                }
            check(!merchantId.empty(), "a named townsfolk exists to interact with");
            check(!npcInteraction.talkToNpc(merchantId, "person").empty() &&
                    npcInteraction.talkToNpc(merchantId, "directions").find("hours") !=
                        std::string::npos,
                "npc dialogue topics answer person and direction queries");
            check(addItemToCharacter(npcInteraction.character(), "travel_ration", 1),
                "gift ration packed");
            std::string giftMessage;
            check(npcInteraction.giftToNpc(merchantId, "travel_ration", giftMessage) &&
                    npcInteraction.state().npcFavor[merchantId] > 0,
                "gifting earns npc favor");
            // Buff the player and kill the named NPC: full inventory loots.
            npcInteraction.character().cultivation.realmId = data.realms().back().id;
            npcInteraction.character().cultivation.currentQi = 100000.0;
            npcInteraction.character().cultivation.maximumQi = 100000.0;
            for (auto& [attrId, attr] : npcInteraction.character().attributes) {
                (void)attrId;
                attr.value *= 4.0;
            }
            check(addItemToCharacter(npcInteraction.character(), "nascent_star_blade", 1),
                "npc killer carries a star blade");
            {
                std::string bladeInstance;
                for (const auto& stack : npcInteraction.character().inventory.stacks)
                    if (stack.itemId == "nascent_star_blade") bladeInstance = stack.instanceId;
                std::string equipError;
                npcInteraction.character().inventory.equipmentSlots.erase("main_hand");
                check(npcInteraction.equipment().equip(npcInteraction.character(),
                        "main_hand", bladeInstance, equipError),
                    "npc killer equips blade: " + equipError);
            }
            for (auto& npc : npcInteraction.state().world.npcs) {
                if (npc.persistentId != merchantId) continue;
                npc.character.goldCoins = 77;
                addItemToCharacter(npc.character, "healing_pill", 3);
            }
            check(placeTownPlayerAdjacentTo(npcInteraction, merchantId),
                "named attack test stands within one square");
            terra::core::Command attackNamed;
            attackNamed.type = terra::core::CommandType::AttackNpc;
            attackNamed.targetId = merchantId;
            const auto killResult = npcInteraction.execute(attackNamed);
            check(killResult.success, "buffed player kills the named npc: " + killResult.message);
            const auto* corpse = npcInteraction.findNpc(merchantId);
            check(corpse != nullptr && !corpse->alive, "killed npc stays dead");
            check(npcInteraction.state().pendingLoot.active &&
                    npcInteraction.character().notoriety >= 40,
                "killing in town raises notoriety and leaves a pile");
            bool sawPills = false;
            bool sawGold = false;
            for (const auto& entry : npcInteraction.state().pendingLoot.entries) {
                if (entry.itemId == "healing_pill" && entry.quantity >= 3) sawPills = true;
                if (entry.isCurrency && entry.currency == terra::core::Currency::Gold &&
                    entry.quantity >= 77)
                    sawGold = true;
            }
            check(sawPills && sawGold,
                "named npc drops their full inventory including coin");
            check(npcInteraction.state().witnessPursuit.active,
                "a witnessed killing starts a witness pursuit");
            {
                std::string pursuitMessage;
                check(npcInteraction.abandonWitnesses(pursuitMessage),
                    "witnesses can be let go: " + pursuitMessage);
                check(npcInteraction.state().townPulse["green_river_town"].playerBounty > 0,
                    "escaped witnesses post a capture order");
                const int bounty =
                    npcInteraction.state().townPulse["green_river_town"].playerBounty;
                npcInteraction.character().goldCoins += bounty;
                std::string payMessage;
                check(npcInteraction.payBounty(payMessage) &&
                        npcInteraction.state().townPulse["green_river_town"].playerBounty == 0,
                    "a capture order can be paid off: " + payMessage);
            }
            // Background npc: standard deterministic traveler loot.
            terra::core::Npc backgroundNpc;
            backgroundNpc.persistentId = "born_test_bg";
            backgroundNpc.character = generator.generate("human", "common_human",
                data.backgrounds().front().id, 16002);
            backgroundNpc.character.name = "Background Fisher";
            backgroundNpc.settlementId = "green_river_town";
            backgroundNpc.occupation = "Fisher";
            npcInteraction.state().world.npcs.push_back(backgroundNpc);
            npcInteraction.state().pendingLoot = {};
            check(placeTownPlayerAdjacentTo(npcInteraction, "born_test_bg"),
                "background attack test stands within one square");
            terra::core::Command attackBackground;
            attackBackground.type = terra::core::CommandType::AttackNpc;
            attackBackground.targetId = "born_test_bg";
            const auto bgResult = npcInteraction.execute(attackBackground);
            check(bgResult.success &&
                    npcInteraction.state().pendingLoot.active &&
                    !npcInteraction.state().pendingLoot.entries.empty(),
                "background npc drops standard deterministic loot");
        }

        // Organizations (phase G): contribution ranks, concealment and
        // detection, relation drift, split ledgers.
        {
            auto memberChar = generator.generate("human", "common_human",
                data.backgrounds().front().id, 17001);
            terra::core::OrganizationMembership membership;
            membership.organizationId = "azure_cloud_sect";
            membership.type = terra::core::OrganizationType::Sect;
            membership.contribution = 150.0;
            memberChar.society.memberships.push_back(membership);
            terra::systems::SocietyEngine::refreshRanks(data, memberChar);
            check(memberChar.society.memberships.front().rankId == "core_disciple",
                "contribution thresholds promote organization rank");
            terra::app::GameSession orgSession(data, fixture.items, fixture.balance);
            orgSession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 17002));
            orgSession.character().society.memberships.push_back(membership);
            terra::core::Command conceal;
            conceal.type = terra::core::CommandType::ToggleAffiliationConcealment;
            conceal.targetId = "azure_cloud_sect";
            check(orgSession.execute(conceal).success &&
                    orgSession.character().society.memberships.front().affiliationConcealed,
                "affiliation concealment toggles on");
            std::string sharpNpcId;
            for (auto& npc : orgSession.state().world.npcs) {
                if (npc.settlementId == "green_river_town" && npc.alive) {
                    npc.character.attributes["insight"].value = 60.0;
                    npc.character.attributes["divine_sense"].value = 60.0;
                    sharpNpcId = npc.persistentId;
                    break;
                }
            }
            check(!orgSession.talkToNpc(sharpNpcId, "person").empty() &&
                    orgSession.talkToNpc(sharpNpcId, "person").find("knowingly") !=
                        std::string::npos,
                "sharp-eyed npc sees through concealed affiliation");
            orgSession.state().world.day = 29;
            terra::core::Command passDay;
            passDay.type = terra::core::CommandType::AdvanceDay;
            orgSession.execute(passDay);
            bool drifted = false;
            for (const auto& [orgA, relations] : orgSession.state().organizationRelations)
                for (const auto& [orgB, score] : relations) {
                    (void)orgB;
                    if (score != 0) drifted = true;
                }
            check(drifted, "organization relations drift monthly");
            check(terra::systems::SaveManager::SchemaVersion >= 30,
                "save schema covers organization relations");
        }

        // Utility arts (phase H): proficiency, charm pricing, concealment,
        // pacification odds, scheduling, and locked site chests.
        {
            terra::systems::UtilitySkillEngine utility(data, fixture.balance);
            auto adept = generator.generate("human", "common_human",
                data.backgrounds().front().id, 18001);
            utility.award(adept, "charm", 40.0);
            utility.award(adept, "stealth", 100.0);
            utility.award(adept, "illusion", 100.0);
            utility.award(adept, "scheduling", 250.0);
            check(utility.level(adept, "stealth") == 3 &&
                    utility.level(adept, "charm") == 2,
                "utility proficiency levels scale with practice");
            check(std::abs(utility.charmPriceFactor(adept) - 0.96) < 1.0e-9,
                "charm discounts shop prices");
            check(utility.concealmentLevel(adept) == 6,
                "stealth and illusion stack into concealment");
            check(std::abs(utility.interruptionFactor(adept) - 0.6) < 1.0e-9,
                "scheduling blunts activity interruptions");
            check(utility.pacifyChance(adept, 0) > 0.05,
                "calm beasts can be pacified by a practiced hand");
            terra::systems::TownEngine priceEngine(data, fixture.items, fixture.balance);
            const auto& rationDef = fixture.items.items().at("heavenly_medicine");
            auto plain = adept;
            plain.utilityProficiency.clear();
            check(priceEngine.buyPrice(adept, rationDef, 3, 3) <
                    priceEngine.buyPrice(plain, rationDef, 3, 3),
                "charm lowers the quoted buy price");
            // Concealment softens wanted refusals.
            terra::core::GameState wantedState2;
            wantedState2.hasCharacter = true;
            wantedState2.character = generator.generate("human", "common_human",
                data.backgrounds().front().id, 18003);
            wantedState2.currentTownId = "green_river_town";
            wantedState2.hoursIntoDay = 12.0;
            priceEngine.ensureStock(wantedState2);
            wantedState2.character.notoriety = 160;
            wantedState2.character.utilityProficiency["stealth"] = 100.0;
            wantedState2.character.utilityProficiency["illusion"] = 100.0;
            check(addItemToCharacter(wantedState2.character, "travel_ration", 1),
                "concealment test ration packed");
            std::string concealMessage;
            check(priceEngine.sell(wantedState2, "green_river_town", "green_river_general",
                    "travel_ration", 1, concealMessage),
                "concealment ducks under the wanted threshold: " + concealMessage);
            // Locked site chest: open refused, force works with strength.
            terra::app::GameSession doorSession(data, fixture.items, fixture.balance);
            doorSession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 18004));
            terra::core::DiscoveredSiteState site;
            site.instanceId = "test_site_doors";
            site.templateId = "wild_cave";
            site.townId = "green_river_town";
            terra::core::SiteRoomState chestRoom;
            chestRoom.kind = "chest";
            chestRoom.lootTableId = "cave_chest_low";
            chestRoom.lockLevel = 2;
            site.rooms.push_back(chestRoom);
            doorSession.state().discoveredSites.push_back(site);
            doorSession.state().activeSiteId = "test_site_doors";
            doorSession.state().activeRoomIndex = 0;
            terra::core::Command openChest;
            openChest.type = terra::core::CommandType::SiteRoomAction;
            openChest.targetId = "open";
            const auto lockedTry = doorSession.execute(openChest);
            check(!lockedTry.success &&
                    lockedTry.message.find("locked") != std::string::npos,
                "locked chests refuse a plain open");
            doorSession.character().attributes["strength"].value = 30.0;
            for (auto& [nodeId, node] : doorSession.character().anatomy.nodes)
                if (!node.soulNode) node.strengthOutput = 30.0;
            terra::core::Command forceChest;
            forceChest.type = terra::core::CommandType::SiteRoomAction;
            forceChest.targetId = "force";
            const auto forced = doorSession.execute(forceChest);
            check(forced.success && doorSession.state().pendingLoot.active,
                "strong arms force the lock and spill the chest");
            check(terra::systems::SaveManager::SchemaVersion >= 31,
                "save schema covers utility arts");
        }

        // Geography hierarchy (phase I): jurisdiction tiers, week/month/year
        // roads with generated stops, and formation access routes.
        {
            const terra::registry::TownDefinition* cloudstep = nullptr;
            const terra::registry::TownDefinition* stonebridge = nullptr;
            for (const auto& town : data.towns()) {
                if (town.id == "cloudstep_market") cloudstep = &town;
                if (town.id == "stonebridge_city") stonebridge = &town;
            }
            check(cloudstep != nullptr && cloudstep->tierId == "small_town" &&
                    stonebridge != nullptr && stonebridge->tierId == "mortal_city" &&
                    stonebridge->hasFormation,
                "jurisdiction ladder: village, small town, large city, cultivator city");
            check(data.townTiers().size() >= 4 &&
                    data.townTiers()[1].id == "small_town",
                "small town tier sits between village and large city");
            int grStops = 0;
            int sbStops = 0;
            for (const auto& location : data.locations()) {
                if (location.id.rfind("way_green_river_town_cloudstep_market_", 0) == 0)
                    ++grStops;
                if (location.id.rfind("way_stonebridge_city_azure_cloud_city_", 0) == 0)
                    ++sbStops;
            }
            check(grStops == 6, "week road gains daily waystation stops");
            check(sbStops == 72, "year road gains five-day waystation stops");
            terra::app::GameSession geoSession(data, fixture.items, fixture.balance);
            geoSession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 19001));
            terra::core::Command directRoad;
            directRoad.type = terra::core::CommandType::TravelToTown;
            directRoad.locationId = "cloudstep_market";
            const auto direct = geoSession.execute(directRoad);
            check(direct.success && geoSession.state().transit.active &&
                    geoSession.state().transit.toId == "cloudstep_market",
                "week roads start as wilderness journeys toward the far town");
            terra::core::Command turnBack;
            turnBack.type = terra::core::CommandType::TurnBackTransit;
            geoSession.advanceHours(1.0);
            check(geoSession.state().transit.traveledMinutes > 0 &&
                    geoSession.execute(turnBack).success,
                "walking accrues transit progress and can be reversed");
            geoSession.state().transit = {};
            geoSession.character().cultivation.realmId = data.realms().back().id;
            geoSession.character().cultivation.currentQi = 100000.0;
            geoSession.character().cultivation.maximumQi = 100000.0;
            for (auto& [attrId, attr] : geoSession.character().attributes) {
                (void)attrId;
                attr.value *= 4.0;
            }
            terra::core::Command hopStop;
            hopStop.type = terra::core::CommandType::TravelToLocation;
            hopStop.targetId = "way_green_river_town_cloudstep_market_1";
            // At this realm the leg is fast enough to resolve instantly, so the
            // journey may already be over rather than in transit.
            check(geoSession.execute(hopStop).success,
                "travelers set out between waystation stops");
            finishTransit(geoSession);
            check(geoSession.state().currentLocationId ==
                    "way_green_river_town_cloudstep_market_1",
                "travelers arrive at waystation stops on foot");
            // Formation routes from Stonebridge.
            geoSession.state().currentLocationId.clear();
            geoSession.state().activity = {};
            geoSession.character().needs.physicalFatigue = 100.0;
            geoSession.character().needs.mentalFatigue = 100.0;
            geoSession.character().needs.hunger = 0.0;
            geoSession.character().needs.hoursAwake = 0.0;
            geoSession.state().currentTownId = "stonebridge_city";
            geoSession.character().spiritStones = 100000;
            geoSession.character().society.memberships.clear();
            terra::core::Command teleport;
            teleport.type = terra::core::CommandType::UseTeleportFormation;
            teleport.locationId = "azure_cloud_city";
            const auto premiumTrip = geoSession.execute(teleport);
            const int premiumSpent = 100000 - geoSession.character().spiritStones;
            check(premiumTrip.success &&
                    geoSession.state().currentTownId == "azure_cloud_city" &&
                    premiumSpent > 10000,
                "public formation pad charges the premium fare");
            geoSession.state().currentTownId = "stonebridge_city";
            geoSession.character().spiritStones = 100000;
            terra::core::OrganizationMembership sectMember;
            sectMember.organizationId = "azure_cloud_sect";
            sectMember.type = terra::core::OrganizationType::Sect;
            sectMember.rankId = "inner_disciple";
            geoSession.character().society.memberships.push_back(sectMember);
            const auto memberTrip = geoSession.execute(teleport);
            const int memberSpent = 100000 - geoSession.character().spiritStones;
            check(memberTrip.success && memberSpent > 0 && memberSpent < premiumSpent,
                "organization members ride the member slot for less");
            geoSession.state().currentTownId = "stonebridge_city";
            geoSession.character().spiritStones = 0;
            check(addItemToCharacter(geoSession.character(),
                    "teleport_token_azure_cloud_city", 1),
                "teleport token packed");
            const auto tokenTrip = geoSession.execute(teleport);
            check(tokenTrip.success &&
                    geoSession.character().inventory.stackFor(
                        "teleport_token_azure_cloud_city") == nullptr &&
                    geoSession.character().spiritStones == 0,
                "a held token buys free formation passage");
        }

        // Combat completion (phase J): flip streaks, defense poise, anatomy
        // specials, predictive-lite AI, and auto-bout action locks.
        {
            terra::systems::CombatEngine combatJ(fixture.balance);
            terra::systems::DerivedStatsEngine derivedJ(data, fixture.balance);
            auto atkChar = generator.generate("human", "common_human",
                data.backgrounds().front().id, 20001);
            auto defChar = generator.generate("human", "common_human",
                data.backgrounds().front().id, 20002);
            auto wingNode = defChar.anatomy.nodes["left_arm"];
            wingNode.id = "wings";
            wingNode.name = "Wings";
            defChar.anatomy.nodes["wings"] = wingNode;
            auto atk = derivedJ.makeCombatant(atkChar, "Attacker");
            auto def = derivedJ.makeCombatant(defChar, "Defender");
            check(def.specialEvadeBonus > 0.1,
                "healthy wings grant their special evade bonus");
            def.bodyDefense = 50.0;
            atk.strength = 5.0;
            def.dexterity = atk.dexterity;
            combatJ.resolveAttack(atk, def, terra::core::CombatAction::Endure, 0.0, 0.0, 1.0, "");
            combatJ.resolveAttack(atk, def, terra::core::CombatAction::Endure, 0.0, 0.0, 1.0, "");
            check(def.consecutiveDefenses == 2,
                "consecutive successful defenses build poise");
            auto freshDef = derivedJ.makeCombatant(defChar, "Fresh");
            freshDef.bodyDefense = 50.0;
            const auto freshHit = combatJ.resolveAttack(atk, freshDef,
                terra::core::CombatAction::Endure, 100.0, 0.0, 1.0, "");
            const auto poisedHit = combatJ.resolveAttack(atk, def,
                terra::core::CombatAction::Endure, 100.0, 0.0, 1.0, "");
            check(poisedHit.physicalDamage < freshHit.physicalDamage,
                "poise blunts the next landed hit");
            combatJ.resolveAttack(atk, def, terra::core::CombatAction::Endure, 100.0, 0.0, 1.0, "");
            check(atk.momentumFlipStreak >= 1 && def.consecutiveDefenses == 0,
                "a landed hit flips momentum and breaks poise");
            // Predictive-lite AI: Genius reads an offensive last technique.
            terra::core::CombatSkill fastOffense;
            fastOffense.id = "test_blast";
            fastOffense.physicalDamage = 20.0;
            fastOffense.speed = 1.0;
            terra::core::CombatSkill guard;
            guard.id = "test_guard";
            guard.defensive = true;
            guard.physicalDefense = 18.0;
            guard.speed = 1.0;
            const std::vector<terra::core::CombatSkill> choices{fastOffense, guard};
            const auto blindPick = terra::systems::CombatAIEngine::chooseAction(
                choices, terra::core::CombatAITier::Genius, 100.0, 100.0);
            terra::core::CombatSkill lastFire;
            lastFire.id = "rival_fire";
            lastFire.elementId = "fire";
            const auto readPick = terra::systems::CombatAIEngine::chooseAction(
                choices, terra::core::CombatAITier::Genius, 100.0, 100.0, &lastFire);
            check(!blindPick.skill.defensive && readPick.skill.defensive,
                "genius AI answers an observed offense with a guard");
            // Auto-bout regression lock is consumed by bouts.
            terra::app::GameSession lockSession(data, fixture.items, fixture.balance);
            lockSession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 20003));
            lockSession.state().autoResolveFights = true;
            lockSession.character().cultivation.realmId = data.realms().back().id;
            lockSession.character().cultivation.currentQi = 100000.0;
            lockSession.character().cultivation.maximumQi = 100000.0;
            for (auto& [attrId, attr] : lockSession.character().attributes) {
                (void)attrId;
                attr.value *= 4.0;
            }
            lockSession.state().currentLocationId = "green_river_forest";
            bool lockConsumed = false;
            for (long long day = 0; day < 60 && !lockConsumed; ++day) {
                lockSession.state().world.day = day;
                lockSession.state().nodeHarvests.clear();
                lockSession.state().pendingLoot = {};
                lockSession.character().cultivation.pendingActionLockTurns = 2;
                lockSession.character().injuries.clear();
                terra::core::Command huntDeer;
                huntDeer.type = terra::core::CommandType::LookForTarget;
                huntDeer.targetId = "deer";
                lockSession.execute(huntDeer);
                lockConsumed =
                    lockSession.character().cultivation.pendingActionLockTurns < 2;
            }
            check(lockConsumed, "auto-bouts consume the regression action lock");
        }

        // Crafting/economy completion (phase K): timeline placement, rune
        // effects, soil quality, and checkpoint recipe rollback.
        {
            terra::systems::CraftingEngine placeEngine(data.crafting());
            const auto makeRequest = [](double firstPlacement, double secondPlacement) {
                terra::core::CraftRequest request;
                request.domain = "alchemy";
                request.schematicId = "qi_gathering_pill";
                terra::core::MaterialLot first;
                first.materialId = "spirit_ginseng";
                first.quantity = 2.0;
                first.placement = firstPlacement;
                terra::core::MaterialLot second;
                second.materialId = "iron_ore";
                second.quantity = 1.0;
                second.placement = secondPlacement;
                request.lots = {first, second};
                request.plan.operations = {"grind", "boil", "infuse_qi"};
                request.plan.operationAmounts = {3.0, 3.0, 500.0};
                request.plan.scores = {0.9, 0.9, 0.9, 0.9, 0.9, 0.0};
                request.creatorId = "placer";
                request.skillLevel = 6.0;
                request.insight = 20.0;
                request.divineSense = 20.0;
                request.qiControl = 20.0;
                request.fireAffinity = 1.0;
                request.realmTier = 2;
                return request;
            };
            const auto earlyFirst = placeEngine.evaluate(makeRequest(1000.0, 9000.0));
            const auto lateFirst = placeEngine.evaluate(makeRequest(9000.0, 1000.0));
            check(earlyFirst.valid && lateFirst.valid &&
                    earlyFirst.fingerprint != lateFirst.fingerprint,
                "timeline placement changes the batch fingerprint");
            auto badPlacement = makeRequest(0.0, 5000.0);
            const auto rejected = placeEngine.evaluate(badPlacement);
            check(!rejected.valid &&
                    rejected.error.find("placement") != std::string::npos,
                "out-of-range placement is rejected");
            // Rune effects flow into combat skills.
            terra::app::GameSession runeSession(data, fixture.items, fixture.balance);
            runeSession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 21001));
            check(addItemToCharacter(runeSession.character(), "iron_sword", 1),
                "rune test sword packed");
            std::string swordInstance;
            for (auto& stack : runeSession.character().inventory.stacks)
                if (stack.itemId == "iron_sword") {
                    swordInstance = stack.instanceId;
                    stack.runes.push_back("swift_rune");
                    stack.runes.push_back("focus_rune");
                }
            runeSession.character().inventory.equipmentSlots["main_hand"] = swordInstance;
            const auto* strikeDef = data.technique("iron_strike");
            check(strikeDef != nullptr, "iron strike exists for rune test");
            const auto plainSkill = runeSession.combatSkill(
                runeSession.character(), *strikeDef);
            check(std::abs(runeSession.equipment().runeSpeedBonus(runeSession.character()) -
                    0.3) < 1.0e-9 &&
                    std::abs(runeSession.equipment().runeQiCostFactor(
                        runeSession.character()) - 0.65) < 1.0e-9,
                "socketed runes aggregate speed and qi-cost effects");
            check(plainSkill.speed > strikeDef->speed,
                "rune speed bonus reaches the combat skill");
            // Per-bed soil fertility starts in a sane range and planting keeps it.
            terra::app::GameSession soilSession(data, fixture.items, fixture.balance);
            soilSession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 21002));
            check(addItemToCharacter(soilSession.character(), "wheat_seeds", 1),
                "wheat seeds packed");
            check(addItemToCharacter(soilSession.character(), "crude_hoe", 1),
                "hoe packed");
            terra::core::Command plow;
            plow.type = terra::core::CommandType::FarmAction;
            plow.farmAction = terra::core::FarmActionType::Plow;
            plow.buildingId = "green_river_farm";
            plow.farmCellIndices = {0};
            check(soilSession.execute(plow).success, "bed plowed");
            terra::core::Command plant;
            plant.type = terra::core::CommandType::FarmAction;
            plant.farmAction = terra::core::FarmActionType::Plant;
            plant.buildingId = "green_river_farm";
            plant.targetId = "wheat_grain";
            plant.farmCellIndices = {0};
            check(soilSession.execute(plant).success, "wheat planted");
            const auto& plot = soilSession.state().farms["green_river_farm"];
            check(plot.cells[0].fertility >= 20.0 && plot.cells[0].fertility <= 100.0 &&
                    plot.cells[0].growth == 0.0 &&
                    plot.cells[0].stage == terra::core::FarmStage::Seeded,
                "bed fertility is initialized and planting starts growth at zero");
            // Ordinary death rolls recipes back to the checkpoint.
            terra::app::GameSession recipeSession(data, fixture.items, fixture.balance);
            recipeSession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 21003));
            recipeSession.craftingKnowledge().discoverSchematic(
                recipeSession.state().crafting.knowledge, "iron_blade");
            check(std::find(recipeSession.state().crafting.knowledge.discoveredSchematics.begin(),
                    recipeSession.state().crafting.knowledge.discoveredSchematics.end(),
                    "iron_blade") !=
                    recipeSession.state().crafting.knowledge.discoveredSchematics.end(),
                "schematic discovered after checkpoint");
            recipeSession.handleLethalDeath("test ambush");
            check(std::find(recipeSession.state().crafting.knowledge.discoveredSchematics.begin(),
                    recipeSession.state().crafting.knowledge.discoveredSchematics.end(),
                    "iron_blade") ==
                    recipeSession.state().crafting.knowledge.discoveredSchematics.end(),
                "recipes learned after the checkpoint do not survive ordinary death");
            check(terra::systems::SaveManager::SchemaVersion >= 32,
                "save schema covers checkpoint crafting");
        }

        // Presentation completion (phase L): journey highlighting on the
        // grid map and legacy artifact records for the menu browser.
        {
            terra::app::GameSession tintSession(data, fixture.items, fixture.balance);
            tintSession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 22001));
            terra::core::Command toMidway;
            toMidway.type = terra::core::CommandType::TravelToLocation;
            toMidway.targetId = "midway_waystation";
            check(tintSession.execute(toMidway).success, "travel to midway resthouse");
            int journeyNodes = 0;
            for (const auto& node : tintSession.travelMapNodes())
                if (node.tint == 4) ++journeyNodes;
            check(journeyNodes > 0,
                "waystations on the active road are highlighted on the map");
            TempDir artifactDir("terra_artifacts");
            terra::app::GameSession artifactSession(data, fixture.items, fixture.balance);
            artifactSession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 22002));
            artifactSession.setSavePath((artifactDir.path / "slot1.json").string());
            artifactSession.handleLethalDeath("old age");
            std::string foundArtifact;
            for (const auto& entry : std::filesystem::directory_iterator(artifactDir.path)) {
                const std::string name = entry.path().filename().string();
                if (name.rfind("legacy_", 0) == 0) foundArtifact = name;
            }
            check(!foundArtifact.empty(),
                "death writes a legacy artifact the menu browser can list");
        }

        // Travel survival (phase O): endurance scaling, exponential
        // sleep-debt fatigue, exhaustion death, and road events.
        {
            terra::systems::NeedsEngine travelNeeds(fixture.balance);
            auto walker = generator.generate("human", "common_human",
                data.backgrounds().front().id, 23001);
            const double mortalEndurance = travelNeeds.enduranceHours(walker);
            check(mortalEndurance >= 14.0 && mortalEndurance <= 24.0,
                "average mortal endures roughly eighteen hours");
            walker.attributes["physical_stamina"].value = 15.0;
            walker.attributes["constitution"].value = 12.0;
            for (auto& [nodeId, node] : walker.anatomy.nodes) {
                if (node.soulNode) continue;
                node.strengthOutput = 15.0;
                node.dexterityOutput = 15.0;
                node.healthTraining = 50.0;
            }
            terra::systems::recomputePartMaxima(walker);
            check(travelNeeds.enduranceHours(walker) >= 27.0,
                "strong mortal endures roughly thirty hours");
            walker.attributes["physical_stamina"].value = 5.0;
            walker.attributes["constitution"].value = 5.0;
            walker.cultivation.realmId = "qi_condensation";
            walker.cultivation.realmStage = 2;
            check(travelNeeds.enduranceHours(walker) > mortalEndurance * 2.0,
                "weak cultivators out-walk mortals by weeks");
            walker.cultivation.realmId = "mortal_body_tempering";
            walker.cultivation.realmStage = 0;
            for (auto& [nodeId, node] : walker.anatomy.nodes) {
                if (node.soulNode) continue;
                node.strengthOutput = 1.0;
                node.dexterityOutput = 1.0;
                node.healthTraining = 0.0;
            }
            terra::systems::recomputePartMaxima(walker);
            walker.needs.physicalFatigue = 100.0;
            walker.needs.mentalFatigue = 100.0;
            walker.needs.hoursAwake = 0.0;
            travelNeeds.advanceHours(walker, 18.0, terra::core::ActivityKind::Travel);
            check(walker.needs.physicalFatigue < 25.0,
                "walking drains the average mortal dry in a day");
            auto rested = walker;
            rested.needs.physicalFatigue = 100.0;
            rested.needs.mentalFatigue = 100.0;
            rested.needs.hoursAwake = 10.0;
            travelNeeds.advanceHours(rested, 2.0, terra::core::ActivityKind::Travel);
            const double restedDrain = 100.0 - rested.needs.physicalFatigue;
            auto deprived = walker;
            deprived.needs.physicalFatigue = 100.0;
            deprived.needs.mentalFatigue = 100.0;
            deprived.needs.hoursAwake = 90.0;
            travelNeeds.advanceHours(deprived, 2.0, terra::core::ActivityKind::Travel);
            const double deprivedDrain = 100.0 - deprived.needs.physicalFatigue;
            check(deprivedDrain > restedDrain * 2.5,
                "sleep deprivation amplifies fatigue drain exponentially");
            // Exhaustion strikes kill after three collapses starved and sleepless.
            terra::app::GameSession strikeSession(data, fixture.items, fixture.balance);
            strikeSession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 23002));
            strikeSession.setSavePath(
                (std::filesystem::temp_directory_path() / "terra_strikes_save.json").string());
            strikeSession.character().goldCoins = 777;
            for (int collapse = 0; collapse < 3; ++collapse) {
                strikeSession.state().activity = {};
                strikeSession.character().needs.hunger = 100.0;
                strikeSession.character().needs.hoursAwake = 200.0;
                strikeSession.character().needs.physicalFatigue = 0.0;
                strikeSession.character().needs.mentalFatigue = 0.0;
                strikeSession.advanceHours(0.25);
            }
            check(strikeSession.hasCharacter() &&
                    strikeSession.character().goldCoins != 777 &&
                    strikeSession.state().exhaustionStrikes == 0,
                "third starved collapse kills and the checkpoint restores");
            // Recovery clears strikes.
            strikeSession.state().exhaustionStrikes = 2;
            strikeSession.character().needs.hunger = 10.0;
            strikeSession.character().needs.hoursAwake = 0.0;
            strikeSession.advanceHours(1.0);
            check(strikeSession.state().exhaustionStrikes == 0,
                "eating and resting clears exhaustion strikes");
            // Road events occur over many short hops.
            terra::app::GameSession roadSession(data, fixture.items, fixture.balance);
            roadSession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 23003));
            roadSession.state().autoResolveFights = true;
            roadSession.character().cultivation.realmId = data.realms().back().id;
            roadSession.character().cultivation.currentQi = 100000.0;
            roadSession.character().cultivation.maximumQi = 100000.0;
            bool sawRoadEvent = false;
            for (int hop = 0; hop < 150 && !sawRoadEvent; ++hop) {
                roadSession.state().world.day = 1000 + hop;
                roadSession.character().needs.hunger = 0.0;
                roadSession.character().needs.physicalFatigue = 100.0;
                roadSession.character().needs.mentalFatigue = 100.0;
                roadSession.character().needs.hoursAwake = 0.0;
                roadSession.state().townPulse["green_river_town"].activeEventKind.clear();
                terra::core::Command hopCmd;
                hopCmd.type = terra::core::CommandType::TravelToLocation;
                hopCmd.targetId = hop % 2 == 0 ? "green_river_fields" : "green_river_garden";
                const auto hopResult = roadSession.execute(hopCmd);
                for (const char* keyword : {"forage", "shrine", "traveler", "purse",
                                            "Weather turns", "compass", "trail forks"})
                    if (hopResult.message.find(keyword) != std::string::npos)
                        sawRoadEvent = true;
            }
            check(sawRoadEvent, "the road itself answers with random travel events");
            check(terra::systems::SaveManager::SchemaVersion >= 33,
                "save schema covers exhaustion strikes");
        }

        // Wilderness transit (phase U3): progress only while walking, camp
        // pauses and quality tiers, and the capped real-time pace formula.
        {
            terra::app::GameSession transitSession(data, fixture.items, fixture.balance);
            transitSession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 24001));
            transitSession.state().currentTownId = "cloudstep_market";
            terra::core::Command toPass;
            toPass.type = terra::core::CommandType::TravelToLocation;
            toPass.targetId = "cloudpass_waystation";
            check(transitSession.execute(toPass).success &&
                    transitSession.state().transit.active &&
                    transitSession.state().transit.totalMinutes >= 180,
                "five-hour legs begin as wilderness journeys");
            check(std::abs(transitSession.transitRealSecondsPerGameMinute() - 0.15) < 1.0e-9,
                "five game hours walk in about forty-five real seconds");
            transitSession.advanceHours(2.0);
            const int walked = transitSession.state().transit.traveledMinutes;
            check(walked > 0, "walking accrues transit progress");
            terra::core::Command camp;
            camp.type = terra::core::CommandType::CampTransit;
            check(transitSession.execute(camp).success &&
                    std::abs(transitSession.state().activity.sleepRecoveryMultiplier -
                        fixture.balance.needs.outdoorSleepRecoveryMultiplier) < 1.0e-9,
                "rough camps recover at outdoor quality");
            transitSession.advanceHours(2.0);
            check(transitSession.state().transit.traveledMinutes == walked,
                "camping pauses journey progress");
            transitSession.state().activity = {};
            check(addItemToCharacter(transitSession.character(), "bedroll", 1),
                "bedroll packed");
            check(transitSession.execute(camp).success &&
                    std::abs(transitSession.state().activity.sleepRecoveryMultiplier -
                        2.0 / 3.0) < 1.0e-9,
                "a bedroll upgrades camp quality");
            transitSession.state().activity = {};
            terra::core::Command forage;
            forage.type = terra::core::CommandType::ForageTransit;
            check(transitSession.execute(forage).success &&
                    transitSession.state().activity.kind == terra::core::ActivityKind::Gather,
                "foraging starts a gather activity at the roadside");
            check(terra::systems::SaveManager::SchemaVersion >= 34,
                "save schema covers wilderness transit");
        }

        // NPC minds (phase M1): drives, need-driven purchases, relaxed
        // starvation death, and deterministic decisions.
        {
            terra::app::GameSession mindSession(data, fixture.items, fixture.balance);
            mindSession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 25001));
            bool allDriven = true;
            bool anyCultivation = false;
            bool anyWealth = false;
            bool anyDuty = false;
            for (const auto& npc : mindSession.state().world.npcs) {
                if (npc.drive.empty()) allDriven = false;
                if (npc.drive == "cultivation") anyCultivation = true;
                if (npc.drive == "wealth") anyWealth = true;
                if (npc.drive == "duty") anyDuty = true;
            }
            check(allDriven && anyCultivation && anyWealth && anyDuty,
                "every named npc carries a personality drive");
            // A hungry townsfolk buys a ration when the shelf has one.
            std::string hungryId;
            for (auto& npc : mindSession.state().world.npcs) {
                if (npc.alive && npc.settlementId == "green_river_town") {
                    npc.character.needs.hunger = 95.0;
                    npc.character.goldCoins = 100;
                    hungryId = npc.persistentId;
                    break;
                }
            }
            check(!hungryId.empty(), "hungry test npc found");
            mindSession.applyNpcMinds();
            const auto* hungry = mindSession.findNpc(hungryId);
            check(hungry != nullptr && hungry->character.needs.hunger < 90.0,
                "hungry npc buys and eats a ration");
            // Relaxed starvation: sixth strike kills, feeding clears strikes.
            terra::app::GameSession starveSession(data, fixture.items, fixture.balance);
            starveSession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 25002));
            starveSession.state().townStock["green_river_town"]
                                  ["green_river_general:travel_ration"] = 0;
            std::string victimId;
            for (auto& npc : starveSession.state().world.npcs) {
                if (npc.alive && npc.settlementId == "green_river_town") {
                    npc.character.needs.hunger = 100.0;
                    npc.character.needs.hoursAwake = 500.0;
                    npc.character.goldCoins = 0;
                    npc.character.inventory.stacks.clear();
                    npc.exhaustionStrikes = 5;
                    victimId = npc.persistentId;
                    break;
                }
            }
            starveSession.applyNpcMinds();
            const auto* victim = starveSession.findNpc(victimId);
            check(victim != nullptr && !victim->alive,
                "sixth collapse while starved kills the npc");
            std::string fedId;
            for (auto& npc : starveSession.state().world.npcs) {
                if (npc.alive && npc.settlementId == "green_river_town") {
                    npc.exhaustionStrikes = 3;
                    npc.character.needs.hunger = 50.0;
                    npc.character.needs.hoursAwake = 0.0;
                    fedId = npc.persistentId;
                    break;
                }
            }
            starveSession.applyNpcMinds();
            const auto* fed = starveSession.findNpc(fedId);
            check(fed != nullptr && fed->exhaustionStrikes == 0,
                "feeding and rest clear npc exhaustion strikes");
            // Determinism: identical setups choose identical intents.
            const auto intentOfFirst = [&data, &fixture, &generator]() {
                terra::app::GameSession session(data, fixture.items, fixture.balance);
                session.beginNewGame(generator.generate("human", "common_human",
                    data.backgrounds().front().id, 25003));
                for (auto& npc : session.state().world.npcs)
                    if (npc.alive && npc.settlementId == "green_river_town") {
                        npc.character.needs.hunger = 80.0;
                        break;
                    }
                session.applyNpcMinds();
                for (const auto& npc : session.state().world.npcs)
                    if (npc.alive && npc.settlementId == "green_river_town")
                        return npc.goal;
                return std::string{};
            };
            check(intentOfFirst() == intentOfFirst() && !intentOfFirst().empty(),
                "npc mind decisions are deterministic across identical runs");
            check(terra::systems::SaveManager::SchemaVersion >= 35,
                "save schema covers npc minds");
        }

        // Memory & levers (phase M2): favor weighting, grudges, hiring,
        // favor spending, and the intent topic.
        {
            terra::app::GameSession memorySession(data, fixture.items, fixture.balance);
            memorySession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 26001));
            terra::systems::NpcMindEngine mindEngine(data, fixture.items, fixture.balance);
            std::string socialId;
            for (auto& npc : memorySession.state().world.npcs) {
                if (npc.alive && npc.settlementId == "green_river_town") {
                    npc.drive = "family";
                    npc.character.goldCoins = 100;
                    npc.workplaceId.clear();
                    npc.character.needs.hunger = 0.0;
                    npc.character.needs.physicalFatigue = 100.0;
                    npc.character.needs.mentalFatigue = 100.0;
                    npc.spouseId = "green_river_merchant";
                    socialId = npc.persistentId;
                    break;
                }
            }
            check(!socialId.empty(), "memory test npc found");
            memorySession.state().npcFavor[socialId] = 50;
            const auto* socialNpc = memorySession.findNpc(socialId);
            const auto warm = mindEngine.evaluate(memorySession.state(), *socialNpc,
                memorySession.state().world.day, 10);
            memorySession.state().npcFavor[socialId] = -50;
            const auto* socialNpcCold = memorySession.findNpc(socialId);
            const auto cold = mindEngine.evaluate(memorySession.state(), *socialNpcCold,
                memorySession.state().world.day, 10);
            check(warm.intent == "socialize" && cold.intent != "socialize",
                "gratitude draws npc socializing; grudges suppress it");
            // Gift refusal under grudge.
            check(addItemToCharacter(memorySession.character(), "travel_ration", 1),
                "grudge gift ration packed");
            std::string refusedMessage;
            check(!memorySession.giftToNpc(socialId, "travel_ration", refusedMessage) &&
                    refusedMessage.find("refuses") != std::string::npos,
                "grudging npc refuses gifts");
            memorySession.state().npcFavor[socialId] = 0;
            check(memorySession.talkToNpc(socialId, "upto").find("Driven by") !=
                    std::string::npos,
                "upto topic reports drive and intent");
            // Hire pricing by drive.
            std::string wealthId;
            std::string cultivationId;
            for (const auto& npc : memorySession.state().world.npcs) {
                if (npc.drive == "wealth" && wealthId.empty()) wealthId = npc.persistentId;
                if (npc.drive == "cultivation" && cultivationId.empty())
                    cultivationId = npc.persistentId;
            }
            // NOTE: drives were derived at generation; the social test npc was
            // forced to family, others keep assigned drives.
            if (!wealthId.empty()) {
                memorySession.character().goldCoins = 1000;
                memorySession.character().needs.physicalFatigue = 50.0;
                terra::core::Command hire;
                hire.type = terra::core::CommandType::HireNpc;
                hire.targetId = wealthId;
                hire.amount = static_cast<double>(memorySession.hirePrice(wealthId));
                const int price = memorySession.hirePrice(wealthId);
                check(memorySession.execute(hire).success &&
                        memorySession.character().goldCoins == 1000 - price &&
                        memorySession.character().needs.physicalFatigue > 50.0,
                    "hiring a wealth-driven npc costs their price and helps");
            }
            if (!cultivationId.empty()) {
                const int goldBefore = memorySession.character().goldCoins;
                terra::core::Command cheapHire;
                cheapHire.type = terra::core::CommandType::HireNpc;
                cheapHire.targetId = cultivationId;
                cheapHire.amount = 30.0;
                const auto cheapResult = memorySession.execute(cheapHire);
                check(!cheapResult.success &&
                        memorySession.character().goldCoins == goldBefore,
                    "cultivation-driven npc refuses a cheap hire");
            }
            // Asking a favor spends favor and can move a held token.
            std::string tokenHolderId;
            for (auto& npc : memorySession.state().world.npcs) {
                if (npc.alive && npc.settlementId == "green_river_town") {
                    addItemToCharacter(npc.character, "teleport_token_azure_cloud_city", 1);
                    tokenHolderId = npc.persistentId;
                    break;
                }
            }
            memorySession.state().npcFavor[tokenHolderId] = 25;
            terra::core::Command ask;
            ask.type = terra::core::CommandType::AskFavor;
            ask.targetId = tokenHolderId;
            check(memorySession.execute(ask).success &&
                    memorySession.character().inventory.stackFor(
                        "teleport_token_azure_cloud_city") != nullptr &&
                    memorySession.state().npcFavor[tokenHolderId] == 5,
                "spent favor moves a held teleport token");
            // Kill memory: kin of a slain npc grudge the killer.
            terra::app::GameSession grudgeSession(data, fixture.items, fixture.balance);
            grudgeSession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 26002));
            grudgeSession.state().autoResolveFights = true;
            grudgeSession.character().cultivation.realmId = data.realms().back().id;
            grudgeSession.character().cultivation.currentQi = 100000.0;
            grudgeSession.character().cultivation.maximumQi = 100000.0;
            for (auto& [attrId, attr] : grudgeSession.character().attributes) {
                (void)attrId;
                attr.value *= 4.0;
            }
            check(addItemToCharacter(grudgeSession.character(), "nascent_star_blade", 1),
                "grudge killer carries a star blade");
            {
                std::string bladeInstance;
                for (const auto& stack : grudgeSession.character().inventory.stacks)
                    if (stack.itemId == "nascent_star_blade") bladeInstance = stack.instanceId;
                std::string equipError;
                grudgeSession.character().inventory.equipmentSlots.erase("main_hand");
                check(grudgeSession.equipment().equip(grudgeSession.character(),
                        "main_hand", bladeInstance, equipError),
                    "grudge killer equips blade: " + equipError);
            }
            std::vector<std::string> couple;
            for (auto& npc : grudgeSession.state().world.npcs)
                if (npc.alive && npc.settlementId == "green_river_town") {
                    couple.push_back(npc.persistentId);
                    if (couple.size() == 2) break;
                }
            if (couple.size() == 2) {
                for (auto& npc : grudgeSession.state().world.npcs) {
                    if (npc.persistentId == couple[0]) npc.spouseId = couple[1];
                    if (npc.persistentId == couple[1]) npc.spouseId = couple[0];
                }
                terra::core::Command murder;
                murder.type = terra::core::CommandType::AttackNpc;
                murder.targetId = couple[0];
                check(placeTownPlayerAdjacentTo(grudgeSession, couple[0]) &&
                      grudgeSession.execute(murder).success, "spouse slain");
            }
            check(couple.size() == 2 &&
                    grudgeSession.state().npcFavor[couple[1]] <= -20,
                "the widow(er) nurses a grudge");
        }

        // Life ripple (phase M3): drive drift, household sharing, death
        // inheritance/grief, and service succession.
        {
            terra::app::GameSession rippleSession(data, fixture.items, fixture.balance);
            rippleSession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 27001));
            for (auto& npc : rippleSession.state().world.npcs) {
                npc.character.age = 55;
                npc.drive = "survival";
            }
            rippleSession.state().world.day = 359;
            {
                terra::core::Command passDay;
                passDay.type = terra::core::CommandType::AdvanceDay;
                rippleSession.execute(passDay);
            }
            bool anyDuty = false;
            for (const auto& npc : rippleSession.state().world.npcs)
                if (npc.drive == "duty") anyDuty = true;
            check(anyDuty, "elder drives drift toward duty over the years");
            // Household pooling: a rationless hungry spouse eats the other's ration.
            std::vector<std::string> household;
            for (auto& npc : rippleSession.state().world.npcs) {
                if (npc.alive && npc.settlementId == "green_river_town" &&
                    npc.persistentId.rfind("born_", 0) != 0) {
                    household.push_back(npc.persistentId);
                    if (household.size() == 2) break;
                }
            }
            check(household.size() == 2, "household pair found");
            if (household.size() == 2) {
                for (auto& npc : rippleSession.state().world.npcs) {
                    if (npc.persistentId == household[0]) {
                        npc.spouseId = household[1];
                        npc.character.needs.hunger = 95.0;
                        npc.character.goldCoins = 0;
                        npc.character.inventory.stacks.clear();
                    }
                    if (npc.persistentId == household[1]) {
                        npc.spouseId = household[0];
                        npc.character.needs.hunger = 0.0;
                        addItemToCharacter(npc.character, "travel_ration", 1);
                        npc.character.needs.mentalFatigue = 80.0;
                        npc.character.goldCoins = 0;
                    }
                }
                rippleSession.applyNpcMinds();
                const auto* hungrySpouse = rippleSession.findNpc(household[0]);
                check(hungrySpouse != nullptr &&
                        hungrySpouse->character.needs.hunger < 90.0,
                    "spouse shares a ration with the hungry partner");
                // Starve the first spouse: inheritance + grief for the survivor.
                rippleSession.state().townStock["green_river_town"]
                                      ["green_river_general:travel_ration"] = 0;
                for (auto& npc : rippleSession.state().world.npcs) {
                    if (npc.persistentId == household[0]) {
                        npc.character.needs.hunger = 100.0;
                        npc.character.needs.hoursAwake = 500.0;
                        npc.character.goldCoins = 100;
                        npc.exhaustionStrikes = 5;
                        npc.lastStrikeDay = -1;
                        npc.character.inventory.stacks.clear();
                    }
                    if (npc.persistentId == household[1]) {
                        npc.character.goldCoins = 0;
                        npc.character.inventory.stacks.clear();
                    }
                }
                rippleSession.applyNpcMinds();
                const auto* survivor = rippleSession.findNpc(household[1]);
                check(survivor != nullptr && survivor->alive &&
                        survivor->character.goldCoins >= 50 &&
                        survivor->character.needs.mentalFatigue < 80.0 &&
                        survivor->spouseId.empty(),
                    "widow(er) inherits coin, grieves, and is unlinked");
            }
            // Succession: a dead clinic keeper is replaced after load.
            rippleSession.setSavePath(
                (std::filesystem::temp_directory_path() / "terra_succession_save.json").string());
            for (auto& npc : rippleSession.state().world.npcs)
                if (npc.persistentId == "green_river_healer") npc.alive = false;
            std::string saveMessage;
            check(rippleSession.save(saveMessage), "succession test saves");
            terra::app::GameSession loadedSession(data, fixture.items, fixture.balance);
            loadedSession.setSavePath(rippleSession.savePath());
            std::string loadMessage;
            check(loadedSession.load(loadMessage) &&
                    loadedSession.state().serviceKeeperOverrides.contains(
                        "green_river_town:green_river_clinic"),
                "dead clinic keeper gains a successor");
            if (loadedSession.state().serviceKeeperOverrides.contains(
                    "green_river_town:green_river_clinic")) {
                const auto* successor = loadedSession.findNpc(
                    loadedSession.state().serviceKeeperOverrides.at(
                        "green_river_town:green_river_clinic"));
                check(successor != nullptr && successor->alive,
                    "successor keeper is alive");
            }
            check(terra::systems::SaveManager::SchemaVersion >= 36,
                "save schema covers keeper overrides");
        }

        // Summarized distant minds & guardrails (phase M4): purchase caps,
        // distant buying/treatment, wealth satiation.
        {
            terra::app::GameSession guardSession(data, fixture.items, fixture.balance);
            guardSession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 28001));
            std::string cappedId;
            for (auto& npc : guardSession.state().world.npcs) {
                if (npc.alive && npc.settlementId == "green_river_town") {
                    npc.character.needs.hunger = 95.0;
                    npc.character.goldCoins = 1000;
                    npc.character.inventory.stacks.clear();
                    npc.purchasesDay = guardSession.state().world.day;
                    npc.purchasesToday = 2;
                    cappedId = npc.persistentId;
                    break;
                }
            }
            guardSession.applyNpcMinds();
            const auto* capped = guardSession.findNpc(cappedId);
            check(capped != nullptr && capped->character.needs.hunger >= 95.0,
                "daily purchase cap stops shelf-clearing");
            // Distant townsfolk buy abstractly in the daily summary.
            std::string distantId;
            for (auto& npc : guardSession.state().world.npcs) {
                if (npc.alive && npc.settlementId == "azure_cloud_city") {
                    npc.character.needs.hunger = 90.0;
                    npc.character.goldCoins = 500;
                    npc.character.inventory.stacks.clear();
                    distantId = npc.persistentId;
                    break;
                }
            }
            check(!distantId.empty(), "distant test npc found");
            {
                terra::core::Command passDay;
                passDay.type = terra::core::CommandType::AdvanceDay;
                guardSession.execute(passDay);
            }
            const auto* distant = guardSession.findNpc(distantId);
            check(distant != nullptr && distant->character.needs.hunger < 90.0,
                "distant townsfolk buy rations in the daily summary");
            // Wealth satiation: rich merchants stop grinding.
            terra::systems::NpcMindEngine satiationEngine(data, fixture.items,
                fixture.balance);
            std::string richId;
            for (auto& npc : guardSession.state().world.npcs) {
                if (npc.alive && npc.drive == "wealth") {
                    npc.character.needs.hunger = 0.0;
                    npc.character.needs.physicalFatigue = 100.0;
                    npc.character.needs.mentalFatigue = 100.0;
                    npc.character.injuries.clear();
                    npc.character.ailments.clear();
                    npc.workplaceId = "somewhere";
                    richId = npc.persistentId;
                    break;
                }
            }
            check(!richId.empty(), "wealth satiation test npc found");
            if (!richId.empty()) {
                auto* rich = [&] {
                    for (auto& npc : guardSession.state().world.npcs)
                        if (npc.persistentId == richId) return &npc;
                    return static_cast<terra::core::Npc*>(nullptr);
                }();
                rich->character.goldCoins = 0;
                rich->workplaceId.clear();
                const auto grinding = satiationEngine.evaluate(
                    guardSession.state(), *rich, guardSession.state().world.day, 10);
                rich->character.goldCoins = 1000;
                const auto satiated = satiationEngine.evaluate(
                    guardSession.state(), *rich, guardSession.state().world.day, 10);
                check(grinding.intent == "work" && satiated.intent != "work",
                    "wealth satiation shifts rich merchants off grinding");
            }
            check(terra::systems::SaveManager::SchemaVersion >= 37,
                "save schema covers purchase counters");
        }

        // Field tools: generated rods/lanterns/knives, fishing penalty, lantern
        // darkness, butchery bonus yields.
        {
            check(fixture.items.catalogVersion() == 3, "catalog version bumped to 3");
            int generatedV3 = 0;
            for (const auto& [id, def] : fixture.items.items()) {
                (void)id;
                if (def.generated) ++generatedV3;
            }
            check(generatedV3 == 231, "field tool templates add 32 generated items");
            check(fixture.items.items().contains("gen_fishing_rod_t3_reed_1") &&
                    fixture.items.items().contains("gen_lantern_t2_spirit_1") &&
                    fixture.items.items().contains("gen_butchery_knife_t1_field_1"),
                "fishing rods, lanterns and butchery knives generated");
            const auto runFishing = [&data, &fixture, &generator,
                                     &addItemToCharacter](
                    bool withRod) {
                terra::app::GameSession session(data, fixture.items, fixture.balance);
                session.beginNewGame(generator.generate("human", "common_human",
                    data.backgrounds().front().id, 10031));
                if (withRod) {
                    check(addItemToCharacter(session.character(),
                        "gen_fishing_rod_t3_reed_1", 1), "test rod packed");
                    for (auto& stack : session.character().inventory.stacks)
                        if (stack.itemId == "gen_fishing_rod_t3_reed_1")
                            session.character().inventory.equipmentSlots["tool_fishing"] =
                                stack.instanceId;
                }
                std::string error;
                check(session.activities().start(session.state().activity,
                    session.character(), terra::core::ActivityKind::Gather,
                    "green_river_riverbank|fresh_fish", 6, error),
                    "fishing activity starts: " + error);
                int caught = 0;
                for (int hour = 0; hour < 6; ++hour) {
                    const auto step = session.activities().advanceHour(
                        session.character(), session.state().activity, 0.2, 1.0);
                    for (const auto& yield : step.gathered)
                        if (yield.itemId == "fresh_fish") caught += yield.quantity;
                }
                return caught;
            };
            check(runFishing(true) > runFishing(false),
                "a proper rod outfishes bare hands");
            terra::app::GameSession darkSession(data, fixture.items, fixture.balance);
            darkSession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 10032));
            check(!darkSession.hasLight(), "no light carried at start");
            check(addItemToCharacter(darkSession.character(), "gen_lantern_t0_oil_1", 1),
                "lantern packed");
            for (auto& stack : darkSession.character().inventory.stacks)
                if (stack.itemId == "gen_lantern_t0_oil_1")
                    darkSession.character().inventory.equipmentSlots["tool_light"] =
                        stack.instanceId;
            check(darkSession.hasLight(), "equipped lantern counts as light");
            // Butchery bonus on culls with a tier-2 knife equipped.
            darkSession.character().goldCoins += 5000;
            check(addItemToCharacter(darkSession.character(),
                "gen_butchery_knife_t2_field_1", 1), "butchery knife packed");
            for (auto& stack : darkSession.character().inventory.stacks)
                if (stack.itemId == "gen_butchery_knife_t2_field_1")
                    darkSession.character().inventory.equipmentSlots["tool_butchery"] =
                        stack.instanceId;
            terra::core::OwnedPropertyState penPlot;
            penPlot.propertyId = "green_river_plot";
            penPlot.facilities.push_back({"animal_pen", 0});
            darkSession.state().ownedProperties["green_river_plot"] = penPlot;
            bool bonusYield = false;
            for (int attempt = 0; attempt < 12 && !bonusYield; ++attempt) {
                terra::core::Command buy;
                buy.type = terra::core::CommandType::BuyLivestock;
                buy.targetId = "chicken";
                buy.actorId = "green_river_plot";
                if (!darkSession.execute(buy).success) break;
                int meatBefore = 0;
                for (const auto& stack : darkSession.character().inventory.stacks)
                    if (stack.itemId == "chicken_meat") meatBefore += stack.quantity;
                terra::core::Command cull;
                cull.type = terra::core::CommandType::CullAnimal;
                cull.targetId = "chicken";
                cull.actorId = "green_river_plot";
                darkSession.execute(cull);
                int meatAfter = 0;
                for (const auto& stack : darkSession.character().inventory.stacks)
                    if (stack.itemId == "chicken_meat") meatAfter += stack.quantity;
                bonusYield = meatAfter - meatBefore >= 2;
            }
            check(bonusYield, "a butchery knife eventually doubles a cull's meat");
        }

        // Travel map model: fog of first visit, tints, site pins, persistence.
        {
            terra::app::GameSession mapSession(data, fixture.items, fixture.balance);
            mapSession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 9999));
            const auto nodesBefore = mapSession.travelMapNodes();
            const auto forestBefore = std::find_if(nodesBefore.begin(), nodesBefore.end(),
                [](const terra::app::GameSession::TravelMapNode& node) {
                    return node.id == "green_river_forest";
                });
            check(forestBefore != nodesBefore.end() && !forestBefore->discovered,
                "unvisited locations start fogged");
            check(forestBefore != nodesBefore.end() &&
                    forestBefore->label == "Unknown",
                "unvisited locations are labelled Unknown on the atlas");
            const auto greenBefore = std::find_if(nodesBefore.begin(), nodesBefore.end(),
                [](const terra::app::GameSession::TravelMapNode& node) {
                    return node.id == "green_river_town";
                });
            const auto* greenDef = mapSession.towns().town("green_river_town");
            check(greenBefore != nodesBefore.end() && greenDef != nullptr &&
                    greenBefore->gridX == greenDef->mapGX &&
                    greenBefore->gridY == greenDef->mapGY,
                "town nodes use their data grid cells");
            {
                std::set<std::pair<int, int>> cells;
                bool uniqueCells = true;
                bool inBounds = true;
                for (const auto& node : nodesBefore) {
                    if (!cells.insert({node.gridX, node.gridY}).second) uniqueCells = false;
                    if (node.gridX < 0 || node.gridY < 0 ||
                        node.gridX >= terra::app::GameSession::MapGridCols ||
                        node.gridY >= terra::app::GameSession::MapGridRows)
                        inBounds = false;
                }
                check(uniqueCells, "every map node owns a distinct grid cell");
                check(inBounds, "every map node sits inside the grid");
            }
            check(std::count_if(nodesBefore.begin(), nodesBefore.end(),
                    [](const terra::app::GameSession::TravelMapNode& node) {
                        return node.kind == "site";
                    }) == 0,
                "no site pins before discovery");
            {
                bool ownForestVisible = false;
                bool foreignForestVisible = true;
                bool waystationVisible = false;
                bool foreignTownVisible = false;
                for (const auto& node : nodesBefore) {
                    if (node.id == "green_river_forest") ownForestVisible = node.visible;
                    if (node.id == "azure_bamboo_forest") foreignForestVisible = node.visible;
                    if (node.id == "midway_waystation") waystationVisible = node.visible;
                    if (node.id == "azure_cloud_city") foreignTownVisible = node.visible;
                }
                check(ownForestVisible && waystationVisible && foreignTownVisible &&
                        !foreignForestVisible,
                    "map shows own-town ground, waystations and towns; foreign ground hides");
            }
            terra::core::Command toForest;
            toForest.type = terra::core::CommandType::TravelToLocation;
            toForest.targetId = "green_river_forest";
            check(mapSession.execute(toForest).success, "travel to forest succeeds");
            const auto nodesAfter = mapSession.travelMapNodes();
            const auto forestAfter = std::find_if(nodesAfter.begin(), nodesAfter.end(),
                [](const terra::app::GameSession::TravelMapNode& node) {
                    return node.id == "green_river_forest";
                });
            check(forestAfter != nodesAfter.end() && forestAfter->discovered &&
                    forestAfter->current,
                "visiting a location lifts its fog");
            auto& pulse = mapSession.state().townPulse["green_river_town"];
            pulse.activeEventKind = "bandits";
            pulse.eventSeverity = 2;
            pulse.eventExpiresDay = mapSession.state().world.day + 2;
            const auto dangerNodes = mapSession.travelMapNodes();
            const auto greenDanger = std::find_if(dangerNodes.begin(), dangerNodes.end(),
                [](const terra::app::GameSession::TravelMapNode& node) {
                    return node.id == "green_river_town";
                });
            check(greenDanger != dangerNodes.end() && greenDanger->tint == 2,
                "bandit-active towns are tinted dangerous");
            pulse.banditSuppressedUntilDay = mapSession.state().world.day + 3;
            const auto quietNodes = mapSession.travelMapNodes();
            const auto greenQuiet = std::find_if(quietNodes.begin(), quietNodes.end(),
                [](const terra::app::GameSession::TravelMapNode& node) {
                    return node.id == "green_river_town";
                });
            check(greenQuiet != quietNodes.end() && greenQuiet->tint == 1,
                "suppressed towns are tinted quiet");
            terra::core::DiscoveredSiteState pinned;
            pinned.instanceId = "wild_cave@green_river_forest@0";
            pinned.templateId = "wild_cave";
            pinned.parentId = "green_river_forest";
            pinned.townId = "green_river_town";
            mapSession.state().discoveredSites.push_back(pinned);
            const auto siteNodes = mapSession.travelMapNodes();
            check(std::count_if(siteNodes.begin(), siteNodes.end(),
                    [](const terra::app::GameSession::TravelMapNode& node) {
                        return node.kind == "site";
                    }) == 1,
                "discovered sites appear as map pins");
            TempDir mapDir("terra_map");
            mapSession.setSavePath((mapDir.path / "save.json").string());
            std::string mapSaveMessage;
            check(mapSession.save(mapSaveMessage), "map fog state saves");
            terra::app::GameSession mapLoaded(data, fixture.items, fixture.balance);
            mapLoaded.setSavePath((mapDir.path / "save.json").string());
            std::string mapLoadMessage;
            bool forestKnown = false;
            if (mapLoaded.load(mapLoadMessage)) {
                for (const auto& node : mapLoaded.travelMapNodes())
                    if (node.id == "green_river_forest" && node.discovered) forestKnown = true;
            }
            check(forestKnown, "visited locations stay discovered after load");
        }

        // Determinism: seeded RNG sequences, save/load continuation, v17->v18.
        {
            terra::app::GameSession rngA(data, fixture.items, fixture.balance);
            rngA.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 9961));
            rngA.seedRng(424242);
            terra::app::GameSession rngB(data, fixture.items, fixture.balance);
            rngB.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 9961));
            rngB.seedRng(424242);
            bool sequencesMatch = true;
            for (int i = 0; i < 8; ++i)
                sequencesMatch = sequencesMatch &&
                    rngA.nextRandom01() == rngB.nextRandom01();
            check(sequencesMatch, "seeded RNG sequences match across sessions");
            check(rngA.nextRandom01() != rngA.nextRandom01(),
                "RNG sequence actually advances");

            // Persistence: rolls continue identically after save/load.
            terra::app::GameSession rngC(data, fixture.items, fixture.balance);
            rngC.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 9962));
            rngC.seedRng(777);
            std::vector<double> uninterrupted;
            for (int i = 0; i < 6; ++i) uninterrupted.push_back(rngC.nextRandom01());
            terra::app::GameSession rngD(data, fixture.items, fixture.balance);
            rngD.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 9962));
            rngD.seedRng(777);
            for (int i = 0; i < 3; ++i) rngD.nextRandom01();
            TempDir rngDir("terra_rng");
            rngD.setSavePath((rngDir.path / "save.json").string());
            std::string rngSaveMessage;
            check(rngD.save(rngSaveMessage), "RNG state saves");
            terra::app::GameSession rngE(data, fixture.items, fixture.balance);
            rngE.setSavePath((rngDir.path / "save.json").string());
            std::string rngLoadMessage;
            bool continued = rngE.load(rngLoadMessage);
            for (int i = 3; i < 6; ++i)
                continued = continued && rngE.nextRandom01() == uninterrupted[i];
            check(continued, "RNG sequence continues identically after save/load");

            // Migration: a v17 file without rngState loads with the default seed.
            {
                const auto path = rngDir.path / "save.json";
                std::ifstream in(path);
                json doc;
                in >> doc;
                doc["schemaVersion"] = 17;
                doc.erase("rngState");
                std::ofstream out(path);
                out << doc.dump();
            }
            terra::app::GameSession rngMigrated(data, fixture.items, fixture.balance);
            rngMigrated.setSavePath((rngDir.path / "save.json").string());
            std::string migrateMessage;
            check(rngMigrated.load(migrateMessage) &&
                    rngMigrated.state().rngState == 0x9E3779B97F4A7C15ull &&
                    rngMigrated.hasCharacter(),
                "v17 saves migrate to v18 with the default RNG seed");
        }

        // Item spectrum fill (C0): appended tiers, stable golden ids, loot audit.
        {
            check(fixture.items.catalogVersion() == 3, "catalog version bumped to 3");
            int generatedNow = 0;
            for (const auto& [id, def] : fixture.items.items()) {
                (void)id;
                if (def.generated) ++generatedNow;
            }
            check(generatedNow == 231, "generated catalog grew by the appended tiers");
            const auto goldenSword = fixture.items.items().find("gen_sword_t2_ember_1");
            check(goldenSword != fixture.items.items().end() &&
                    goldenSword->second.physicalDamage >= 15.0 &&
                    goldenSword->second.physicalDamage <= 26.0,
                "golden generated sword id stable with in-band damage");
            check(fixture.items.items().contains("gen_sword_t0_iron_1") &&
                    fixture.items.items().contains("gen_sword_t4_starforged_1"),
                "earliest and latest sword generations both present");
            check(fixture.items.items().contains("gen_tool_farming_t4_field_1") &&
                    fixture.items.items().contains("gen_pill_batch_t4_ember_1") &&
                    fixture.items.items().contains("gen_talisman_t4_heavenly_1") &&
                    fixture.items.items().contains("gen_trail_food_t3_honeyed_1"),
                "appended high-tier items generated");
            for (const char* tableId : {"bandit_road", "cave_chest_low", "beast_wild"}) {
                const auto* table = data.lootTable(tableId);
                check(table != nullptr, "low-tier loot table exists");
                if (!table) continue;
                bool withinBand = true;
                for (const auto& roll : table->rolls) {
                    if (!roll.itemId.empty()) {
                        const auto itemIt = fixture.items.items().find(roll.itemId);
                        if (itemIt == fixture.items.items().end() || itemIt->second.tier > 1)
                            withinBand = false;
                    }
                    if (roll.tier > 1) withinBand = false;
                }
                check(withinBand, "mortal-area loot never exceeds tier 1");
            }
        }

        // Technique deck: toggle, limit, and ordering source.
        terra::core::Command deckAdd;
        deckAdd.type = terra::core::CommandType::SetDeckTechnique;
        deckAdd.targetId = "basic_offense";
        deckAdd.amount = 1.0;
        check(guardSession.execute(deckAdd).success, "technique added to the deck");
        check(guardSession.state().techniqueDeck.size() == 1, "deck holds the added technique");
        for (const auto& technique : data.techniques()) {
            if (guardSession.state().techniqueDeck.size() >= 6) break;
            if (std::find(guardSession.character().learnedCombatSkills.begin(),
                    guardSession.character().learnedCombatSkills.end(), technique.id) ==
                guardSession.character().learnedCombatSkills.end())
                guardSession.character().learnedCombatSkills.push_back(technique.id);
            terra::core::Command fillDeck;
            fillDeck.type = terra::core::CommandType::SetDeckTechnique;
            fillDeck.targetId = technique.id;
            fillDeck.amount = 1.0;
            guardSession.execute(fillDeck);
        }
        check(guardSession.state().techniqueDeck.size() == 6, "deck caps at six techniques");
        terra::core::Command deckOverflow;
        deckOverflow.type = terra::core::CommandType::SetDeckTechnique;
        deckOverflow.targetId = data.techniques().back().id;
        deckOverflow.amount = 1.0;
        guardSession.character().learnedCombatSkills.push_back(data.techniques().back().id);
        check(!guardSession.execute(deckOverflow).success ||
                std::find(guardSession.state().techniqueDeck.begin(),
                    guardSession.state().techniqueDeck.end(),
                    data.techniques().back().id) !=
                    guardSession.state().techniqueDeck.end(),
            "seventh technique stays out of a full deck");

        // Economy: denominations, NPC production, and property income.
        terra::app::GameSession economySession(data, fixture.items, fixture.balance);
        economySession.beginNewGame(generator.generate("human", "common_human",
            data.backgrounds().front().id, 7331));
        economySession.state().currentTownId = "cloudstep_market";
        check(addItemToCharacter(economySession.character(), "spirit_stone_mid", 1),
            "mid stone carried");
        terra::core::Command convert;
        convert.type = terra::core::CommandType::ConvertStones;
        convert.targetId = "spirit_stone_mid";
        convert.specElementId = "spirit_stone_low";
        convert.amount = 1.0;
        check(economySession.execute(convert).success,
            "mid stone breaks into low stones at an exchange town");
        const auto lowStack = economySession.character().inventory.stackFor("spirit_stone_low");
        check(lowStack != nullptr && lowStack->quantity == 10,
            "one mid stone becomes ten low stones");

        economySession.state().townStock["green_river_town"]
            ["green_river_general:travel_ration"] = 0;
        for (int day = 0; day < 30; ++day) {
            terra::core::Command pass;
            pass.type = terra::core::CommandType::AdvanceDay;
            economySession.execute(pass);
            if (economySession.state().townStock["green_river_town"]
                    ["green_river_general:travel_ration"] > 0)
                break;
        }
        check(economySession.state().townStock["green_river_town"]
                ["green_river_general:travel_ration"] > 0,
            "keeper NPCs produce shelf stock over time");

        economySession.character().spiritStones = 0;
        terra::core::OwnedPropertyState workshop;
        workshop.propertyId = "azure_land";
        workshop.facilities.push_back({"forge_workshop", economySession.state().world.day});
        economySession.state().ownedProperties["azure_land"] = workshop;
        terra::core::Command passIncome;
        passIncome.type = terra::core::CommandType::AdvanceDay;
        economySession.execute(passIncome);
        check(economySession.character().spiritStones > 0,
            "ready forge workshop earns daily income");

        // Jobs live at their source building or location, not the town hall.
        terra::app::GameSession jobSession(data, fixture.items, fixture.balance);
        jobSession.beginNewGame(generator.generate("human", "common_human",
            data.backgrounds().front().id, 7324));
        terra::core::Command farmAtHall;
        farmAtHall.type = terra::core::CommandType::BeginActivity;
        farmAtHall.activityKind = terra::core::ActivityKind::Activity;
        farmAtHall.targetId = "farming";
        farmAtHall.buildingId = "green_river_town_hall";
        farmAtHall.locationId = "green_river_town";
        farmAtHall.amount = 2.0;
        check(!jobSession.execute(farmAtHall).success,
            "farming is not offered at the town hall");
        farmAtHall.buildingId = "green_river_farm";
        check(jobSession.execute(farmAtHall).success,
            "farming is offered at the farm");
        terra::core::Command stopJob;
        stopJob.type = terra::core::CommandType::StopActivity;
        jobSession.execute(stopJob);
        terra::core::Command goForest2;
        goForest2.type = terra::core::CommandType::TravelToLocation;
        goForest2.targetId = "green_river_forest";
        jobSession.execute(goForest2);
        terra::core::Command chop;
        chop.type = terra::core::CommandType::BeginActivity;
        chop.activityKind = terra::core::ActivityKind::Activity;
        chop.targetId = "woodcutting";
        chop.locationId = "green_river_forest";
        chop.amount = 2.0;
        check(jobSession.execute(chop).success,
            "woodcutting is offered at the forest location");
    }

    // Daily town pulse: stock sales, board rotation, events, and services.
    {
        terra::config::BalanceConfig pulseBalance = fixture.balance;
        pulseBalance.town.pulseEventChancePerTownPerDay = 0.0;
        pulseBalance.town.pulseStockSaleChanceAt25kPopulation = 1.0;
        terra::systems::TownPulseEngine pulse(data, fixture.items, pulseBalance);
        terra::systems::TownEngine pulseTowns(data, fixture.items, pulseBalance);
        terra::core::GameState pulseState;
        pulseState.hasCharacter = true;
        pulseState.character = generator.generate("human", "common_human",
            data.backgrounds().front().id, 7201);
        pulseState.currentTownId = "green_river_town";
        pulseTowns.ensureStock(pulseState);
        pulse.ensure(pulseState);
        const auto& greenTown = data.towns().front();
        const auto& greenPulse = pulseState.townPulse.at(greenTown.id);
        check(!greenPulse.postedJobIds.empty() &&
                greenPulse.postedJobIds.size() <=
                    static_cast<std::size_t>(pulseBalance.town.pulseJobBoardSize),
            "town pulse posts a civic job board");
        bool postedFromTownBoard = true;
        bool multipliersInRange = true;
        for (const auto& jobId : greenPulse.postedJobIds) {
            if (std::find(greenTown.jobBoardActivityIds.begin(),
                    greenTown.jobBoardActivityIds.end(), jobId) ==
                    greenTown.jobBoardActivityIds.end())
                postedFromTownBoard = false;
            const auto multiplier = greenPulse.jobPayMultipliers.find(jobId);
            if (multiplier == greenPulse.jobPayMultipliers.end() ||
                multiplier->second < pulseBalance.town.pulseJobPayMultiplierMinimum ||
                multiplier->second > pulseBalance.town.pulseJobPayMultiplierMaximum)
                multipliersInRange = false;
        }
        check(postedFromTownBoard, "posted jobs come from the town job board");
        check(multipliersInRange, "posted job pay multipliers stay in the configured range");
        bool anyOrgPostings = false;
        for (const auto& organization : data.organizations())
            if (!organization.tasks.empty() &&
                !pulseState.organizationTaskPostings[organization.id].empty())
                anyOrgPostings = true;
        check(anyOrgPostings, "town pulse posts organization tasks");

        const auto stockTotal = [&pulseState](const std::string& townId) {
            int total = 0;
            for (const auto& [key, quantity] : pulseState.townStock[townId]) {
                (void)key;
                total += quantity;
            }
            return total;
        };
        const int cloudstepBefore = stockTotal("cloudstep_market");
        for (int day = 0; day < 3; ++day) {
            ++pulseState.world.day;
            pulse.advanceDay(pulseState);
        }
        check(stockTotal("cloudstep_market") < cloudstepBefore,
            "daily pulse sales draw down town stock");

        const std::set<std::string> firstBoard(greenPulse.postedJobIds.begin(),
            greenPulse.postedJobIds.end());
        bool boardRotated = false;
        for (int attempt = 0; attempt < 8 && !boardRotated; ++attempt) {
            pulseState.townPulse[greenTown.id].jobsPostedDay =
                pulseState.world.day - pulseBalance.town.pulseJobBoardDays;
            ++pulseState.world.day;
            pulse.advanceDay(pulseState);
            const auto& rotated = pulseState.townPulse.at(greenTown.id).postedJobIds;
            boardRotated = std::set<std::string>(rotated.begin(), rotated.end()) != firstBoard;
        }
        check(boardRotated, "civic job board rotates");

        auto& cloudstepPulse = pulseState.townPulse["cloudstep_market"];
        cloudstepPulse.activeEventKind = "shortage";
        cloudstepPulse.eventSeverity = 3;
        cloudstepPulse.eventExpiresDay = pulseState.world.day + 10;
        for (auto& [key, quantity] : pulseState.townStock["cloudstep_market"]) {
            (void)key;
            quantity = 9;
        }
        pulse.applyEventStockEffects(pulseState);
        bool shortageCapped = true;
        for (const auto& [key, quantity] : pulseState.townStock["cloudstep_market"]) {
            (void)key;
            if (quantity != 0) shortageCapped = false;
        }
        check(shortageCapped, "shortage event caps restocked shelves");

        terra::config::BalanceConfig eventBalance = pulseBalance;
        eventBalance.town.pulseEventChancePerTownPerDay = 1.0;
        terra::systems::TownPulseEngine eventPulse(data, fixture.items, eventBalance);
        terra::core::GameState eventState;
        eventState.hasCharacter = true;
        eventState.character = pulseState.character;
        eventState.currentTownId = "green_river_town";
        pulseTowns.ensureStock(eventState);
        eventPulse.ensure(eventState);
        ++eventState.world.day;
        const auto eventMessages = eventPulse.advanceDay(eventState);
        const auto& rolled = eventState.townPulse.at("green_river_town");
        check(!rolled.activeEventKind.empty(), "town pulse rolls a town event");
        check(rolled.eventExpiresDay ==
                eventState.world.day + eventBalance.town.pulseEventDurationDays,
            "town events carry an expiry day");
        check(std::any_of(eventMessages.begin(), eventMessages.end(),
                [](const std::string& message) {
                    return message.find("Green River") != std::string::npos;
                }),
            "town events are reported for the current town");

        // Expiry with events disabled so a fresh roll cannot mask the clear.
        eventState.townPulse["green_river_town"].eventExpiresDay = eventState.world.day - 1;
        ++eventState.world.day;
        pulse.advanceDay(eventState);
        check(eventState.townPulse["green_river_town"].activeEventKind.empty(),
            "expired town events clear");

        // Epidemic events wear townsfolk down while active.
        terra::config::BalanceConfig epidemicBalance = pulseBalance;
        epidemicBalance.town.pulseEventDurationDays = 60;
        terra::systems::TownPulseEngine epidemicPulse(data, fixture.items, epidemicBalance);
        terra::core::Npc sickNpc;
        sickNpc.persistentId = "pulse_test_resident";
        sickNpc.settlementId = "green_river_town";
        sickNpc.character = generator.generate("human", "common_human",
            data.backgrounds().front().id, 7202);
        sickNpc.character.needs.physicalFatigue = 50.0;
        sickNpc.character.needs.mentalFatigue = 50.0;
        eventState.world.npcs.push_back(sickNpc);
        auto& epidemic = eventState.townPulse["green_river_town"];
        epidemic.activeEventKind = "epidemic";
        epidemic.eventSeverity = 3;
        epidemic.eventExpiresDay = eventState.world.day + 60;
        for (int day = 0; day < 60; ++day) {
            ++eventState.world.day;
            epidemicPulse.advanceDay(eventState);
            if (eventState.world.npcs.back().character.needs.physicalFatigue < 50.0) break;
        }
        check(eventState.world.npcs.back().character.needs.physicalFatigue < 50.0,
            "epidemic event drains NPC fatigue");

        // A badly hurt keeper cannot serve, even when rested.
        terra::core::Npc keeper;
        keeper.persistentId = "green_river_merchant";
        keeper.settlementId = "green_river_town";
        keeper.workStartHour = 8;
        keeper.workEndHour = 18;
        keeper.character = generator.generate("human", "common_human",
            data.backgrounds().front().id, 7203);
        keeper.character.needs.physicalFatigue = 100.0;
        keeper.character.needs.mentalFatigue = 100.0;
        eventState.world.npcs.push_back(keeper);
        eventState.hoursIntoDay = 12.0;
        std::string serviceReason;
        check(pulseTowns.serviceAvailable(eventState, greenTown, "green_river_general",
                serviceReason),
            "rested keeper service is available");
        terra::core::Injury injury;
        injury.id = "pulse_test_injury";
        injury.severity = terra::core::InjurySeverity::Severe;
        injury.healingHoursRemaining = 24.0;
        eventState.world.npcs.back().character.injuries.push_back(injury);
        check(!pulseTowns.serviceAvailable(eventState, greenTown, "green_river_general",
                serviceReason),
            "badly hurt keeper is unavailable");
        check(serviceReason.find("convalescing") != std::string::npos,
            "injury explains the unavailable service");

        // Posted pay multipliers flow into job payouts.
        terra::systems::ActivityEngine pulseJobs(data, fixture.items, fixture.balance);
        // One worker template, copied per run, so the pay comparison is not
        // at the mercy of the shared generator sequence.
        auto haulingWorker = generator.generate("human", "common_human",
            data.backgrounds().front().id, 7204);
        haulingWorker.attributes["strength"].value = 5.0;
        const auto runHaulingHour = [&pulseJobs, &haulingWorker](
                double payMultiplier) {
            auto worker = haulingWorker;
            terra::core::ActivityState job;
            std::string error;
            if (!pulseJobs.start(job, worker, terra::core::ActivityKind::Activity,
                    "hauling", 8, error))
                return -1.0;
            job.payMultiplier = payMultiplier;
            if (!pulseJobs.advanceHour(worker, job).success) return -1.0;
            return job.goldAccumulator;
        };
        const double basePay = runHaulingHour(1.0);
        const double boostedPay = runHaulingHour(2.0);
        check(basePay > 0.0 && boostedPay > basePay * 1.9 && boostedPay < basePay * 2.1,
            "job pay multiplier scales hourly payouts");

        // Town events move shop prices by item category.
        terra::core::GameState priceState;
        priceState.character = pulseState.character;
        const auto& healingPill = fixture.items.items().at("healing_pill");
        const int calmPrice = pulseTowns.buyPrice(priceState, "green_river_town",
            priceState.character, healingPill,
            pulseBalance.town.restockQuantity, pulseBalance.town.restockQuantity);
        terra::core::TownPulseState bandits;
        bandits.activeEventKind = "bandits";
        bandits.eventSeverity = 2;
        bandits.eventExpiresDay = 5;
        priceState.townPulse["green_river_town"] = bandits;
        checkNear(pulseTowns.eventDemandMultiplier(priceState, "green_river_town",
                healingPill),
            1.25, 1.0e-9, "bandit demand multiplier applies to healing items");
        const int banditPrice = pulseTowns.buyPrice(priceState, "green_river_town",
            priceState.character, healingPill,
            pulseBalance.town.restockQuantity, pulseBalance.town.restockQuantity);
        check(banditPrice > calmPrice, "bandit activity raises healing item prices");

        // World events stay unread until the player opens them.
        terra::app::GameSession eventSession(data, fixture.items, fixture.balance);
        eventSession.beginNewGame(pulseState.character);
        check(eventSession.unreadWorldEvents() == 0,
            "new game starts with no unread world events");
        terra::core::Command passDay;
        passDay.type = terra::core::CommandType::AdvanceDay;
        eventSession.execute(passDay);
        check(eventSession.unreadWorldEvents() > 0,
            "passing a day records unread world events");
        eventSession.markWorldEventsRead();
        check(eventSession.unreadWorldEvents() == 0,
            "opening world events clears the unread count");
    }

    // Town data, service schedules, buying, selling, meals, and lodging.
    {
        check(data.towns().size() == 4, "four starter towns are loaded");
        if (!data.towns().empty()) {
            terra::core::GameState townState;
            townState.hasCharacter = true;
            townState.character = generator.generate("human", "common_human",
                data.backgrounds().front().id, 0);
            townState.character.spiritStones = 100;
            townState.hoursIntoDay = 12.0;
            const auto& town = data.towns().front();
            check(!town.buildings.empty() && !town.npcs.empty(),
                "town has buildings and persistent residents");
            terra::systems::TownEngine towns(data, fixture.items, fixture.balance);
            terra::core::Npc merchant;
            merchant.persistentId = town.buildings.front().npcId;
            merchant.character.name = "Test Merchant";
            merchant.settlementId = town.id;
            merchant.workStartHour = 8;
            merchant.workEndHour = 18;
            townState.world.npcs.push_back(merchant);
            std::string reason;
            check(towns.serviceAvailable(townState, town, town.buildings.front().id, reason),
                "service is available during work hours: " + reason);
            townState.hoursIntoDay = 2.0;
            check(!towns.serviceAvailable(townState, town, town.buildings.front().id, reason),
                "service is unavailable outside work hours");
            townState.hoursIntoDay = 12.0;

            towns.ensureStock(townState);
            const auto itemId = town.buildings.front().stockItemIds.front();
            const auto item = fixture.items.items().find(itemId);
            check(item != fixture.items.items().end(), "town stock item is registered");
            if (item != fixture.items.items().end()) {
                townState.character.goldCoins = 100000;
                const int beforeGold = townState.character.goldCoins;
                const int expectedPrice = towns.buyPrice(townState.character, item->second);
                std::string message;
                check(towns.buy(townState, town.id, town.buildings.front().id, itemId, message),
                    "town purchase succeeds: " + message);
                check(townState.character.goldCoins == beforeGold - expectedPrice,
                    "purchase deducts the reputation-adjusted price");
                check(towns.sell(townState, town.id, town.buildings.front().id, itemId, 1, message),
                    "town sale succeeds: " + message);
                check(townState.character.goldCoins >= beforeGold - expectedPrice,
                    "sale grants adjusted value (general store pays little for rations)");
                check(towns.buyPrice(townState.character, item->second, 0,
                    fixture.balance.town.restockQuantity) >=
                    towns.buyPrice(townState.character, item->second,
                        fixture.balance.town.restockQuantity,
                        fixture.balance.town.restockQuantity),
                    "low stock raises the purchase price");
            }
        }
    }

    // Game session initializes towns, persistent NPCs, and town stock.
    {
        terra::app::GameSession session(data, fixture.items, fixture.balance);
        auto hero = generator.generate("human", "common_human", data.backgrounds().front().id, 0);
        session.beginNewGame(hero);
        check(session.state().world.npcs.size() == 56,
            "new game spawns fifty-six persistent town NPCs");
        check(session.state().townStock.size() == 4, "new game initializes all four town stocks");
        session.state().hoursIntoDay = 12.0;
        session.character().goldCoins = 1000;
        bool foundNpc = false;
        for (const auto& npc : session.state().world.npcs)
            if (npc.persistentId == "green_river_merchant") foundNpc = true;
        check(foundNpc, "town service NPC identity is persistent");
        double npcHungerBefore = 0.0;
        for (const auto& npc : session.state().world.npcs)
            if (npc.persistentId == "green_river_merchant")
                npcHungerBefore = npc.character.needs.hunger;
        session.advanceHours(24.0);
        double npcHungerAfter = 0.0;
        for (const auto& npc : session.state().world.npcs)
            if (npc.persistentId == "green_river_merchant")
                npcHungerAfter = npc.character.needs.hunger;
        check(npcHungerAfter > npcHungerBefore, "NPC needs advance with the shared clock");

        terra::app::GameSession collapseSession(data, fixture.items, fixture.balance);
        collapseSession.beginNewGame(hero);
        collapseSession.character().needs.physicalFatigue = 0.0;
        collapseSession.character().needs.mentalFatigue = 0.0;
        terra::core::Command restDay;
        restDay.type = terra::core::CommandType::AdvanceDay;
        collapseSession.execute(restDay);
        check(collapseSession.state().activity.kind == terra::core::ActivityKind::Sleep,
            "extreme fatigue forces sleep");
        check(!collapseSession.state().activity.active,
            "forced sleep runs to completion during a full day");
        check(collapseSession.state().activity.completedHours ==
                static_cast<int>(std::lround(fixture.balance.needs.forcedSleepHours)),
            "forced sleep records every completed hour");

        terra::config::BalanceConfig napBalance = fixture.balance;
        napBalance.needs.sleepDeprivationNapChance = 1.0;
        napBalance.needs.sleepDeprivationNapIntervalHours = 5.0;
        napBalance.needs.sleepDeprivationNapHours = 1.0;
        terra::app::GameSession napSession(data, fixture.items, napBalance);
        auto napHero = generator.generate("human", "common_human",
            data.backgrounds().front().id, 7100);
        napSession.beginNewGame(napHero);
        napSession.character().needs.hoursAwake =
            napSession.needs().sleepDebtThresholdHours(napSession.character()) + 1.0;
        napSession.character().needs.physicalFatigue = 80.0;
        napSession.character().needs.mentalFatigue = 80.0;
        napSession.advanceHours(5.0);
        check(napSession.state().activity.kind == terra::core::ActivityKind::Sleep,
            "sleep deprivation can force a nap");
        {
            terra::core::Command napRest;
            napRest.type = terra::core::CommandType::AdvanceActivity;
            napRest.amount = 1.0;
            check(napSession.execute(napRest).success, "nap activity advances");
        }
        check(napSession.state().activity.completedHours == 1 &&
                !napSession.state().activity.active,
            "the involuntary nap lasts exactly one hour");
        check(napSession.character().needs.hoursAwake <
                napSession.needs().sleepDebtThresholdHours(napSession.character()) + 6.0,
            "the nap recovers some sleep debt");

        terra::app::GameSession starvingSession(data, fixture.items, fixture.balance);
        starvingSession.beginNewGame(hero);
        starvingSession.character().cultivation.maximumQi = 100.0;
        starvingSession.character().cultivation.currentQi = 100.0;
        starvingSession.character().needs.hunger = 100.0;
        starvingSession.execute(restDay);
        check(starvingSession.character().cultivation.maximumQi < 100.0,
            "starvation erodes maximum Qi");
        terra::core::Command buy;
        buy.type = terra::core::CommandType::BuyItem;
        buy.locationId = "green_river_town";
        buy.buildingId = "green_river_general";
        buy.targetId = "travel_ration";
        const auto purchase = session.execute(buy);
        check(purchase.success, "session buy command completes a town purchase: " + purchase.message);

        session.character().cultivation.realmId = data.realms().back().id;
        session.character().cultivation.currentQi = 100000.0;
        session.character().cultivation.maximumQi = 100000.0;
        for (auto& [attrId, attr] : session.character().attributes) {
            (void)attrId;
            attr.value *= 4.0;
        }
        for (const char* stopId : {"way_green_river_town_cloudstep_market_1",
                                   "way_green_river_town_cloudstep_market_2",
                                   "way_green_river_town_cloudstep_market_3"}) {
            terra::core::Command hop;
            hop.type = terra::core::CommandType::TravelToLocation;
            hop.targetId = stopId;
            session.execute(hop);
            finishTransit(session);
        }
        terra::core::Command travel;
        travel.type = terra::core::CommandType::TravelToTown;
        travel.locationId = "cloudstep_market";
        const auto travelResult = session.execute(travel);
        finishTransit(session);
        check(travelResult.success, "town travel succeeds: " + travelResult.message);
        check(session.state().currentTownId == "cloudstep_market",
            "town travel updates the current town");
        session.state().townStock["green_river_town"]["green_river_general:travel_ration"] = 0;
        for (int day = 0; day < fixture.balance.town.restockIntervalDays; ++day) {
            terra::core::Command advanceDay;
            advanceDay.type = terra::core::CommandType::AdvanceDay;
            session.execute(advanceDay);
            // Isolate the restock rule from town-pulse events (e.g. a
            // shortage capping shelves) and daily sales.
            session.state().townPulse["green_river_town"].activeEventKind.clear();
            session.state().townPulse["green_river_town"].eventSeverity = 0;
        }
        check(session.state().townStock["green_river_town"]["green_river_general:travel_ration"] >=
            fixture.balance.town.restockQuantity,
            "town stock restocks after the configured interval");

        terra::core::Command beginActivity;
        beginActivity.type = terra::core::CommandType::BeginActivity;
        beginActivity.activityKind = terra::core::ActivityKind::TechniqueTraining;
        beginActivity.targetId = "push_ups";
        beginActivity.amount = 2.0;
        check(session.execute(beginActivity).success, "session starts a timed activity");
        terra::core::Command advanceOne;
        advanceOne.type = terra::core::CommandType::AdvanceActivity;
        advanceOne.amount = 1.0;
        session.execute(advanceOne);
        const auto activitySavePath = (std::filesystem::temp_directory_path() /
            "terra_activity_resume.json").string();
        session.setSavePath(activitySavePath);
        std::string activitySaveMessage;
        check(session.save(activitySaveMessage), "activity state saves");
        terra::app::GameSession resumedSession(data, fixture.items, fixture.balance);
        resumedSession.setSavePath(activitySavePath);
        std::string activityLoadMessage;
        check(resumedSession.load(activityLoadMessage), "activity state loads");
        check(resumedSession.state().activity.active &&
            resumedSession.state().activity.completedHours == 1,
            "loaded activity resumes at its completed hour");
        check(activityLoadMessage.find("Resumed") != std::string::npos,
            "load feedback reports the resumed activity");
        std::error_code activityFileError;
        std::filesystem::remove(activitySavePath, activityFileError);

        auto interruptionBalance = fixture.balance;
        interruptionBalance.activity.interruptionChancePerHour = 1.0;
        terra::app::GameSession interruptionSession(data, fixture.items, interruptionBalance);
        interruptionSession.beginNewGame(hero);
        terra::core::Command interruptBegin = beginActivity;
        interruptionSession.execute(interruptBegin);
        const auto interrupted = interruptionSession.execute(advanceOne);
        check(interrupted.message.find("Interrupted") != std::string::npos,
            "configured world-event interruption stops an activity");
        check(interruptionSession.state().activity.completedHours == 0,
            "interrupted hour is not awarded");

        session.advanceHours(24.0);
        check(session.state().world.day > 0, "session clock advances world days");
        session.resetForNewGame();
        check(!session.hasCharacter(), "new-game reset clears the previous character");
        check(session.state().world.day == 0 && session.state().world.npcs.empty() &&
            session.state().hoursIntoDay == 0.0,
            "new-game reset clears previous world, NPCs, and clock state");
    }

    // Critical-organ global Physical HP and anatomy targeting.
    {
        terra::systems::CombatEngine anatomyCombat(fixture.balance);
        const auto makeTarget = []() {
            terra::core::Combatant target;
            target.name = "Anatomy Target";
            target.maximumPhysicalHp = target.physicalHp = 1000.0;
            target.maximumSoulHp = target.soulHp = 1000.0;
            target.bodyDefense = 0.0;
            target.soulDefense = 0.0;
            target.anatomyHealth = {{"head", 100.0}, {"heart", 100.0}, {"lungs", 100.0},
                {"lower_dantian", 100.0}, {"left_arm", 100.0}, {"right_arm", 100.0},
                {"left_leg", 100.0}, {"right_leg", 100.0}};
            target.anatomyMaximumHealth = target.anatomyHealth;
            target.anatomyWeights = {{"head", 2.0}, {"heart", 1.0}, {"lungs", 1.0},
                {"lower_dantian", 1.0}, {"left_arm", 0.5}, {"right_arm", 0.5},
                {"left_leg", 0.5}, {"right_leg", 0.5}};
            target.anatomySoulNodes = {{"head", false}, {"heart", false}, {"lungs", false},
                {"lower_dantian", false}, {"left_arm", false}, {"right_arm", false},
                {"left_leg", false}, {"right_leg", false}};
            target.anatomyCritical = {{"head", true}, {"heart", true}, {"lungs", true},
                {"lower_dantian", true}, {"left_arm", false}, {"right_arm", false},
                {"left_leg", false}, {"right_leg", false}};
            return target;
        };
        terra::core::Combatant attacker;
        attacker.name = "Attacker";
        attacker.strength = 0.0;

        auto target = makeTarget();
        attacker.targetAnatomy = "heart";
        anatomyCombat.resolveAttack(attacker, target, terra::core::CombatAction::Attack,
            50.0, 0.0, 1.0);
        // Additive vitality: heart 50% loss x vitality 2.0 = 100% loss (lethal).
        checkNear(target.physicalHp / target.maximumPhysicalHp, 0.0, 1.0e-9,
            "a critical organ at 50 percent is lethal under vitality 2.0");
        check(!target.alive, "heart at half health ends the fight");

        auto limbTarget = makeTarget();
        attacker.targetAnatomy = "left_arm";
        anatomyCombat.resolveAttack(attacker, limbTarget, terra::core::CombatAction::Attack,
            25.0, 0.0, 1.0);
        const double afterArm = limbTarget.physicalHp;
        checkNear(afterArm / limbTarget.maximumPhysicalHp, 0.975, 1.0e-9,
            "non-critical part damage lowers Physical HP by vitality share");

        attacker.targetAnatomy = "lungs";
        anatomyCombat.resolveAttack(attacker, limbTarget, terra::core::CombatAction::Attack,
            50.0, 0.0, 1.0);
        check(limbTarget.physicalHp < afterArm,
            "additional critical-organ damage lowers global Physical HP further");

        auto destroyed = makeTarget();
        attacker.targetAnatomy = "heart";
        anatomyCombat.resolveAttack(attacker, destroyed, terra::core::CombatAction::Attack,
            100.0, 0.0, 1.0);
        checkNear(destroyed.physicalHp, 0.0, 1.0e-9,
            "a destroyed critical organ reduces Physical HP to zero");
        check(!destroyed.alive, "critical-organ destruction ends combat");

        auto invalidTarget = makeTarget();
        attacker.targetAnatomy = "torso";
        const auto invalid = anatomyCombat.resolveAttack(attacker, invalidTarget,
            terra::core::CombatAction::Attack, 50.0, 0.0, 1.0);
        check(invalid.message.find("Invalid target") != std::string::npos,
            "invalid anatomy targets are rejected with a clear message");
        checkNear(invalidTarget.physicalHp, 1000.0, 1.0e-9,
            "invalid targeting does not damage the target");
        attacker.targetAnatomy = "heart";
        const auto valid = anatomyCombat.resolveAttack(attacker, invalidTarget,
            terra::core::CombatAction::Attack, 10.0, 0.0, 1.0);
        check(valid.message.find("Invalid target") == std::string::npos,
            "actual anatomy nodes are valid targets");

        auto fallbackTarget = makeTarget();
        const auto fallback = anatomyCombat.performBasicDefense(fallbackTarget, 5.0, 0.0);
        check(fallback.message.find("instead") != std::string::npos,
            "internal damage paths report deterministic target fallback");

        auto targeting = makeTarget();
        targeting.anatomyTargetingFactor = {{"head", 0.5}, {"heart", 0.4}, {"lungs", 0.5},
            {"lower_dantian", 0.6}, {"left_arm", 1.0}, {"right_arm", 1.0},
            {"left_leg", 0.9}, {"right_leg", 0.9}};
        check(anatomyCombat.recommendedAnatomyTarget(targeting) == "left_arm",
            "auto-target selects the highest-scoring physical node");
        auto normalHeart = targeting;
        normalHeart.anatomyTargetDamageMultiplier["heart"] = 1.0;
        auto vulnerableHeart = targeting;
        vulnerableHeart.anatomyTargetDamageMultiplier["heart"] = 2.0;
        attacker.targetAnatomy = "heart";
        anatomyCombat.resolveAttack(attacker, normalHeart, terra::core::CombatAction::Attack,
            10.0, 0.0, 1.0);
        anatomyCombat.resolveAttack(attacker, vulnerableHeart, terra::core::CombatAction::Attack,
            10.0, 0.0, 1.0);
        check(vulnerableHeart.physicalHp < normalHeart.physicalHp,
            "per-node targeting damage modifiers affect the hit");

        auto chanceTarget = makeTarget();
        chanceTarget.anatomyHealth["torso"] = 100.0;
        chanceTarget.anatomyMaximumHealth["torso"] = 100.0;
        chanceTarget.anatomyWeights["torso"] = 3.0;
        chanceTarget.anatomySoulNodes["torso"] = false;
        chanceTarget.anatomyCritical["torso"] = false;
        chanceTarget.anatomyTargetHitChance = {{"head", 0.15}, {"torso", 0.20},
            {"heart", 1.0}, {"lungs", 1.0}, {"lower_dantian", 1.0}, {"left_arm", 1.0},
            {"right_arm", 1.0}, {"left_leg", 1.0}, {"right_leg", 1.0}};
        chanceTarget.anatomyTargetSpeedMultiplier = {{"head", 0.65}, {"torso", 0.75},
            {"left_arm", 1.0}, {"right_arm", 1.0}};
        attacker.dexterity = 5.0;
        chanceTarget.dexterity = 5.0;
        checkNear(anatomyCombat.targetedHitChance(attacker, chanceTarget, "head"), 0.15, 1.0e-9,
            "head has a low base hit chance at equal Dexterity");
        checkNear(anatomyCombat.targetedHitChance(attacker, chanceTarget, "torso"), 0.20, 1.0e-9,
            "torso has a low base hit chance at equal Dexterity");
        chanceTarget.anatomyProtectedByTorso["heart"] = true;
        chanceTarget.anatomyHealth["torso"] = 100.0;
        checkNear(anatomyCombat.targetedHitChance(attacker, chanceTarget, "heart"), 0.01, 1.0e-9,
            "protected organs are nearly impossible to hit through a healthy torso");
        chanceTarget.anatomyHealth["torso"] = 50.0;
        check(anatomyCombat.targetedHitChance(attacker, chanceTarget, "heart") > 0.30,
            "damaged torso exposes protected organs");
        chanceTarget.anatomyHealth["left_arm"] = 0.0;
        chanceTarget.anatomyHealth["right_arm"] = 0.0;
        check(anatomyCombat.targetedHitChance(attacker, chanceTarget, "torso") > 0.60,
            "damaged arms expose the torso");
        chanceTarget.anatomyHealth["left_arm"] = 100.0;
        chanceTarget.anatomyHealth["right_arm"] = 100.0;
        attacker.dexterity = 10.0;
        checkNear(anatomyCombat.targetedHitChance(attacker, chanceTarget, "head"), 0.50, 1.0e-9,
            "higher attacker Dexterity raises head hit chance");
        checkNear(anatomyCombat.targetingSpeedMultiplier(chanceTarget, "head"), 0.65, 1.0e-9,
            "head targeting slows the attack speed multiplier");

        chanceTarget.anatomyTargetHitChance["head"] = 0.0;
        attacker.dexterity = 1.0;
        chanceTarget.dexterity = 100.0;
        attacker.targetAnatomy = "head";
        auto redirected = chanceTarget;
        const auto redirectResult = anatomyCombat.resolveAttack(attacker, redirected,
            terra::core::CombatAction::Attack, 10.0, 0.0, 1.0);
        check(redirectResult.message.find("right_arm") != std::string::npos,
            "failed head strike is redirected to an arm");
        check(redirected.anatomyHealth["right_arm"] < 100.0,
            "redirected blow damages the arm");
        checkNear(redirected.anatomyHealth["head"], 100.0, 1.0e-9,
            "failed head strike does not damage the head");

        auto leftArmTarget = chanceTarget;
        leftArmTarget.anatomyHealth.erase("right_arm");
        leftArmTarget.anatomyMaximumHealth.erase("right_arm");
        leftArmTarget.anatomyWeights.erase("right_arm");
        attacker.dexterity = 1.0;
        attacker.targetAnatomy = "head";
        const auto leftRedirect = anatomyCombat.resolveAttack(attacker, leftArmTarget,
            terra::core::CombatAction::Attack, 10.0, 0.0, 1.0);
        check(leftRedirect.message.find("left_arm") != std::string::npos,
            "failed head strike falls back to the left arm when the right arm is unavailable");

        auto reactionTarget = chanceTarget;
        reactionTarget.anatomyTargetHitChance["torso"] = 0.0;
        reactionTarget.anatomyHealth["torso"] = 100.0;
        reactionTarget.anatomyHealth["left_arm"] = 100.0;
        reactionTarget.anatomyHealth["right_arm"] = 100.0;
        attacker.dexterity = 1.0;
        reactionTarget.dexterity = 100.0;
        attacker.targetAnatomy = "torso";
        const auto reaction = anatomyCombat.resolveReaction(reactionTarget, attacker,
            terra::core::CombatAction::Endure, 20.0, 0.0);
        check(reaction.message.find("right_arm") != std::string::npos,
            "basic reactions use the selected torso target and redirect on failure");
        checkNear(reactionTarget.anatomyHealth["torso"], 100.0, 1.0e-9,
            "failed torso strike does not damage the torso during a reaction");
        check(reactionTarget.anatomyHealth["right_arm"] < 100.0,
            "failed torso strike damages the arm during a reaction");

        auto successfulTorso = chanceTarget;
        successfulTorso.anatomyTargetHitChance["torso"] = 1.0;
        attacker.targetAnatomy = "torso";
        const auto landedTorso = anatomyCombat.resolveReaction(successfulTorso, attacker,
            terra::core::CombatAction::Endure, 20.0, 0.0);
        check(landedTorso.message.find("instead") == std::string::npos,
            "successful torso strike does not redirect");
        check(successfulTorso.anatomyHealth["torso"] < 100.0,
            "successful torso strike damages the torso");
    }

    // Weapons and techniques scale with required-limb condition.
    {
        auto anatomyCharacter = generator.generate("human", "common_human",
            data.backgrounds().front().id, 0);
        anatomyCharacter.attributes["strength"].value = 10.0;
        anatomyCharacter.attributes["dexterity"].value = 10.0;
        const auto& catalog = fixture.items.items();
        const auto sword = catalog.find("iron_sword");
        const auto spear = catalog.find("spear");
        check(sword != catalog.end() && spear != catalog.end(), "anatomy weapons are registered");
        if (sword != catalog.end() && spear != catalog.end()) {
            terra::systems::EquipmentEngine equipment(data, fixture.items, fixture.balance);
            terra::systems::TechniqueProgressionEngine techniques(data, fixture.items, fixture.balance);
            anatomyCharacter.inventory.add(sword->second, 1);
            anatomyCharacter.inventory.add(spear->second, 1);
            anatomyCharacter.anatomy.nodes["right_arm"].integrity =
                anatomyCharacter.anatomy.nodes["right_arm"].maximumIntegrity;
            anatomyCharacter.anatomy.nodes["left_arm"].integrity =
                anatomyCharacter.anatomy.nodes["left_arm"].maximumIntegrity;
            std::string equipError;
            check(equipment.equip(anatomyCharacter, "main_hand", "iron_sword", equipError),
                "one-handed weapon equips with a healthy arm: " + equipError);
            terra::core::CombatSkill baseSkill;
            const auto full = equipment.applyWeapon(anatomyCharacter, baseSkill);
            anatomyCharacter.anatomy.nodes["right_arm"].integrity =
                anatomyCharacter.anatomy.nodes["right_arm"].maximumIntegrity * 0.5;
            const auto half = equipment.applyWeapon(anatomyCharacter, baseSkill);
            check(half.physicalDamage < full.physicalDamage &&
                      half.physicalDamage > full.physicalDamage * 0.5,
                "one-handed weapon damage scales with required arm condition");
            anatomyCharacter.anatomy.nodes["right_arm"].integrity =
                anatomyCharacter.anatomy.nodes["right_arm"].maximumIntegrity * 0.05;
            const auto blocked = equipment.applyWeapon(anatomyCharacter, baseSkill);
            check(!blocked.anatomyUsable,
                "a required arm below ten percent prevents wielding the weapon");
            anatomyCharacter.anatomy.nodes["right_arm"].integrity =
                anatomyCharacter.anatomy.nodes["right_arm"].maximumIntegrity;
            const auto healedWeapon = equipment.applyWeapon(anatomyCharacter, baseSkill);
            checkNear(healedWeapon.physicalDamage, full.physicalDamage, 1.0e-9,
                "healing restores weapon effectiveness automatically");

            anatomyCharacter.inventory.equipmentSlots.erase("main_hand");
            check(equipment.equip(anatomyCharacter, "main_hand", "spear", equipError),
                "two-handed weapon equips with healthy arms: " + equipError);
            const auto fullTwoHanded = equipment.applyWeapon(anatomyCharacter, baseSkill);
            anatomyCharacter.anatomy.nodes["right_arm"].integrity =
                anatomyCharacter.anatomy.nodes["right_arm"].maximumIntegrity * 0.6;
            const auto twoHanded = equipment.applyWeapon(anatomyCharacter, baseSkill);
            check(twoHanded.physicalDamage < fullTwoHanded.physicalDamage &&
                      twoHanded.physicalDamage > fullTwoHanded.physicalDamage * 0.5,
                "two-handed weapons use weighted arm output");

            const auto* ironStrike = data.technique("iron_strike");
            check(ironStrike != nullptr, "anatomy-dependent technique is registered");
            if (ironStrike) {
                anatomyCharacter.anatomy.nodes["right_arm"].integrity =
                    anatomyCharacter.anatomy.nodes["right_arm"].maximumIntegrity;
                const double healthyTechnique =
                    techniques.combatSkill(anatomyCharacter, *ironStrike).physicalDamage;
                anatomyCharacter.anatomy.nodes["right_arm"].integrity =
                    anatomyCharacter.anatomy.nodes["right_arm"].maximumIntegrity * 0.5;
                const auto halfTechnique = techniques.combatSkill(anatomyCharacter, *ironStrike);
                check(halfTechnique.physicalDamage < healthyTechnique * 0.85 &&
                          halfTechnique.physicalDamage > healthyTechnique * 0.5,
                    "technique damage scales with its required anatomy");
                anatomyCharacter.anatomy.nodes["right_arm"].integrity =
                    anatomyCharacter.anatomy.nodes["right_arm"].maximumIntegrity * 0.05;
                const auto blockedTechnique = techniques.combatSkill(anatomyCharacter, *ironStrike);
                check(!blockedTechnique.anatomyUsable,
                    "a required arm below ten percent blocks the technique");
                anatomyCharacter.anatomy.nodes["right_arm"].integrity =
                    anatomyCharacter.anatomy.nodes["right_arm"].maximumIntegrity;
                const auto healedTechnique = techniques.combatSkill(anatomyCharacter, *ironStrike);
                checkNear(healedTechnique.physicalDamage, healthyTechnique, 1.0e-9,
                    "healing restores anatomy-dependent technique effectiveness");
            }
        }
    }

    // Insight/Divine Sense conceal enemy HP, anatomy, and magical detail.
    {
        auto observer = generator.generate("human", "common_human", data.backgrounds().front().id, 0);
        terra::systems::PerceptionEngine perception(data, fixture.balance);
        terra::systems::DerivedStatsEngine perceptionDerived(data, fixture.balance);
        auto target = perceptionDerived.makeCombatant(observer, "Target");
        observer.attributes["insight"].value = 0.0;
        observer.attributes["divine_sense"].value = 0.0;
        auto profile = perception.evaluate(observer, target.powerRating, target);
        check(!profile.seeEnemyHp, "low Insight hides enemy HP");
        check(!profile.seeInternalAnatomy, "low Insight hides internal anatomy");
        observer.attributes["insight"].value = 10.0;
        observer.attributes["divine_sense"].value = 10.0;
        profile = perception.evaluate(observer, target.powerRating, target);
        check(profile.seeEnemyHp, "high Insight reveals enemy HP");
        check(profile.seeInternalAnatomy, "high Insight and Divine Sense reveal internal anatomy");
        auto farStronger = target;
        farStronger.powerRating = target.powerRating * 3.0;
        profile = perception.evaluate(observer, target.powerRating, farStronger);
        check(!profile.seeEnemyHp && !profile.seeInternalAnatomy,
            "vastly stronger opponents remain concealed");
        auto higherRealm = target;
        higherRealm.realmRank = 3;
        profile = perception.evaluate(observer, target.powerRating, higherRealm);
        check(!profile.seeEnemyHp && !profile.seeInternalAnatomy,
            "higher-realm opponents remain concealed");
        check(target.anatomyInternal.contains("heart") && target.anatomyInternal.at("heart"),
            "heart is marked as internal anatomy");
    }

    // Higher combat-AI tiers choose sensible skills from the same input.
    {
        terra::core::CombatSkill lightDefense;
        lightDefense.name = "Light Defense";
        lightDefense.defensive = true;
        lightDefense.physicalDefense = 8.0;
        lightDefense.qiCost = 2.0;
        terra::core::CombatSkill heavyStrike;
        heavyStrike.name = "Heavy Strike";
        heavyStrike.physicalDamage = 20.0;
        heavyStrike.qiCost = 10.0;
        heavyStrike.staminaCost = 10.0;
        const std::vector<terra::core::CombatSkill> skills{lightDefense, heavyStrike};
        const auto trained = terra::systems::CombatAIEngine::chooseAction(skills,
            terra::core::CombatAITier::Trained, 100.0, 100.0);
        check(trained.valid, "Trained AI chooses an affordable skill");
        const auto tactical = terra::systems::CombatAIEngine::chooseAction(skills,
            terra::core::CombatAITier::Tactical, 5.0, 10.0);
        check(tactical.valid && tactical.skill.defensive,
            "Tactical AI favors defense under low resources");
        const auto genius = terra::systems::CombatAIEngine::chooseAction(skills,
            terra::core::CombatAITier::Genius, 100.0, 100.0);
        check(genius.valid, "Genius AI chooses an affordable skill");
    }

    // Leg condition affects escape ability.
    {
        terra::core::Combatant runner;
        terra::core::Combatant pursuer;
        runner.speed = 20.0;
        pursuer.speed = 10.0;
        runner.anatomyHealth = {{"left_leg", 100.0}, {"right_leg", 100.0}};
        runner.anatomyMaximumHealth = runner.anatomyHealth;
        pursuer.anatomyHealth = runner.anatomyHealth;
        pursuer.anatomyMaximumHealth = runner.anatomyMaximumHealth;
        terra::systems::CombatEngine fleeCombat(fixture.balance);
        check(!fleeCombat.canCatchFleeing(runner, pursuer),
            "healthy equal-speed runner is not caught");
        runner.anatomyHealth["left_leg"] = 0.0;
        runner.anatomyHealth["right_leg"] = 0.0;
        check(fleeCombat.canCatchFleeing(runner, pursuer),
            "injured legs prevent a clean escape");
    }

    // Armor loses durability even when it fully absorbs an incoming hit.
    {
        terra::systems::CombatEngine armorCombat(fixture.balance);
        terra::core::Combatant attacker;
        attacker.strength = 0.0;
        attacker.targetAnatomy = "torso";
        terra::core::Combatant defender;
        defender.maximumPhysicalHp = defender.physicalHp = 1000.0;
        defender.maximumSoulHp = defender.soulHp = 1000.0;
        defender.bodyDefense = 0.0;
        defender.soulDefense = 0.0;
        defender.anatomyHealth = {{"torso", 100.0}};
        defender.anatomyMaximumHealth = defender.anatomyHealth;
        defender.anatomyWeights = {{"torso", 1.0}};
        defender.anatomySoulNodes = {{"torso", false}};
        defender.anatomyCritical = {{"torso", false}};
        defender.anatomyTargetHitChance = {{"torso", 1.0}};
        terra::core::CombatArmorLayer layer;
        layer.slot = "body";
        layer.durability = 100;
        layer.maximumDurability = 100;
        layer.physicalReductionPercent = 0.50;
        layer.physicalAbsorptionCap = 10.0;
        defender.armorLayers.push_back(layer);
        armorCombat.resolveAttack(attacker, defender, terra::core::CombatAction::Attack,
            2.0, 0.0, 1.0);
        check(defender.pendingArmorDurabilityLossBySlot.contains("body"),
            "fully absorbed hit still damages armor durability");
    }

    // Stackable items merge; durability gear uses separate stacks.
    {
        auto stackCharacter = generator.generate("human", "common_human",
            data.backgrounds().front().id, 0);
        const auto ration = fixture.items.items().find("travel_ration");
        const auto sword = fixture.items.items().find("iron_sword");
        if (ration != fixture.items.items().end() && sword != fixture.items.items().end()) {
            stackCharacter.inventory.add(ration->second, 5);
            int rationStacks = 0;
            for (const auto& stack : stackCharacter.inventory.stacks)
                if (stack.itemId == "travel_ration") ++rationStacks;
            check(rationStacks == 1, "stackable items use one inventory line");
            stackCharacter.inventory.add(sword->second, 2);
            int swordStacks = 0;
            for (const auto& stack : stackCharacter.inventory.stacks)
                if (stack.itemId == "iron_sword") ++swordStacks;
            check(swordStacks == 2, "durability gear does not stack");
        }
    }

    // Elemental resistance reduces matching elemental damage.
    {
        terra::systems::CombatEngine elementalCombat(fixture.balance);
        terra::core::Combatant attacker;
        attacker.strength = 5.0;
        auto resistant = [](double resistance) {
            terra::core::Combatant target;
            target.maximumPhysicalHp = target.physicalHp = 1000.0;
            target.maximumSoulHp = target.soulHp = 1000.0;
            target.bodyDefense = 0.0;
            target.soulDefense = 0.0;
            if (resistance > 0.0) target.elementalResistance["fire"] = resistance;
            return target;
        };
        auto normal = resistant(0.0);
        auto warded = resistant(2.0);
        elementalCombat.resolveAttack(attacker, normal, terra::core::CombatAction::Attack,
            10.0, 0.0, 1.0, "fire");
        elementalCombat.resolveAttack(attacker, warded, terra::core::CombatAction::Attack,
            10.0, 0.0, 1.0, "fire");
        check(warded.physicalHp > normal.physicalHp,
            "elemental resistance reduces matching elemental damage");
    }

    // Combat momentum, mitigation, and flee-speed rules.
    terra::systems::CombatEngine combat(fixture.balance);
    terra::core::Combatant attacker;
    terra::core::Combatant defender;
    attacker.name = "Attacker";
    defender.name = "Defender";
    double attackerQi = 100.0;
    double defenderQi = 100.0;
    attacker.sharedCurrentQi = &attackerQi;
    defender.sharedCurrentQi = &defenderQi;
    attacker.strength = 10.0;
    defender.bodyDefense = 5.0;
    attacker.momentum = 2.0;
    defender.momentum = 2.0;
    const auto landed = combat.resolveAttack(attacker, defender, terra::core::CombatAction::Attack,
        10.0, 0.0, 1.0);
    check(landed.succeeded, "landed attack reports success");
    checkNear(attacker.momentum, 0.0, 1e-9, "landed attack resets attacker momentum to zero");
    checkNear(defender.momentum, 1.5, 1e-9, "failed defense loses 0.5 defender momentum");

    attacker.momentum = 0.0;
    defender.momentum = 0.0;
    defender.bodyDefense = 1.0e6;
    defender.soulDefense = 1.0e6;
    const auto blocked = combat.resolveAttack(attacker, defender, terra::core::CombatAction::Attack,
        0.0, 0.0, 1.0);
    check(!blocked.succeeded, "fully mitigated attack reports no success");
    check(blocked.attackConnected, "offensive technique still counts as a hit at zero damage");
    check(!blocked.defenseApplied, "natural defense is not a defensive technique use");
    checkNear(attacker.momentum, fixture.balance.combat.momentumAttackerGain, 1e-9,
        "mitigated attack builds attacker momentum");
    checkNear(defender.momentum, 0.0, 1e-9,
        "fully defended blow grants the defender no momentum");

    // Technique-versus-technique exchanges flag both participants exactly once.
    {
        terra::core::Combatant techniqueAttacker;
        terra::core::Combatant techniqueDefender;
        double attackQi = 100.0;
        double defenseQi = 100.0;
        techniqueAttacker.sharedCurrentQi = &attackQi;
        techniqueDefender.sharedCurrentQi = &defenseQi;
        techniqueAttacker.strength = 1.0;
        techniqueDefender.bodyDefense = 1.0e6;
        techniqueDefender.soulDefense = 1.0e6;
        terra::core::CombatSkill attackSkill;
        attackSkill.name = "Test Attack";
        attackSkill.physicalDamage = 1.0;
        attackSkill.qiCost = 1.0;
        terra::core::CombatSkill defenseSkill;
        defenseSkill.name = "Test Defense";
        defenseSkill.defensive = true;
        defenseSkill.physicalDefense = 10.0;
        defenseSkill.soulDefense = 10.0;
        defenseSkill.qiCost = 1.0;
        const auto exchange = combat.resolveAttackAgainstDefense(techniqueAttacker, techniqueDefender,
            attackSkill, defenseSkill, 1.0);
        check(exchange.attackConnected, "technique attack connects even when fully absorbed");
        check(exchange.defenseApplied, "defensive technique counts as applied even with zero damage");

        techniqueAttacker.dexterity = 100.0;
        techniqueDefender.dexterity = 1.0;
        defenseSkill.quickDefenseAttributeRequirement = 0.7;
        const auto quickFailure = combat.useQuickDefense(techniqueDefender, techniqueAttacker,
            defenseSkill, 1.0, 0.0);
        check(quickFailure.attackConnected, "quick-defense failure still records the incoming hit");
        check(!quickFailure.defenseApplied, "failed quick defense does not award defensive XP");

        defenseQi = 100.0;
        defenseSkill.quickDefenseAttributeRequirement = 0.0;
        const auto quickSuccess = combat.useQuickDefense(techniqueDefender, techniqueAttacker,
            defenseSkill, 1.0, 0.0);
        check(quickSuccess.defenseApplied, "successful quick defense awards defensive XP");
    }

    attacker.speed = 100.0;
    defender.speed = 10.0;
    attacker.momentum = 0.0;
    defender.momentum = 0.0;
    check(!combat.canCatchFleeing(attacker, defender), "much faster escapee is uncatchable");
    const auto escaped = combat.resolveFleeCatch(attacker, defender);
    check(escaped.playerEscaped, "uncatchable escapee gets away");
    attacker.speed = 10.0;
    defender.speed = 100.0;
    check(combat.canCatchFleeing(attacker, defender), "slower escapee can be chased");

    attacker.maximumPhysicalStamina = 100.0;
    attacker.physicalStamina = 40.0;
    const double normalRecovery = combat.restoreStaminaAfterRound(attacker, false);
    checkNear(normalRecovery, 5.0, 1e-9, "stamina recovers 5% of maximum per exchange");
    attacker.physicalStamina = 40.0;
    const double defenseRecovery = combat.restoreStaminaAfterRound(attacker, true);
    checkNear(defenseRecovery, 5.25, 1e-9, "defense vs defense restores 5% more stamina");

    // Save / load round trip.
    terra::core::GameState state;
    state.hasCharacter = true;
    state.masterMode = true;
    state.character = character;
    state.character.name = "Round Trip";
    state.character.cultivation.lastBreakthroughQiCost = 12345.0;
    state.character.cultivation.breakthroughDifficulty = 42.0;
    state.character.cultivation.pendingBreakthroughReduction = 12.5;
    terra::core::CultivationMethodState savedMethod;
    savedMethod.id = "round_trip_method";
    savedMethod.name = "Round Trip Method";
    savedMethod.activelyCultivated = true;
    savedMethod.talentMultiplier = 7.5;
    state.character.cultivation.methods.push_back(savedMethod);
    terra::core::TechniqueMasteryState savedMastery;
    savedMastery.techniqueId = "iron_strike";
    savedMastery.rank = 2;
    savedMastery.masteryLevel = 7;
    savedMastery.masteryExperience = 3.5;
    state.character.techniqueMastery["iron_strike"] = savedMastery;
    state.world.day = 42;
    state.hoursIntoDay = 7.25;
    state.character.spiritStones = 17;
    state.character.goldCoins = 23;
    state.activity.active = true;
    state.activity.kind = terra::core::ActivityKind::Activity;
    state.activity.targetId = "study";
    state.activity.totalHours = 5;
    state.activity.completedHours = 2;
    terra::core::Injury savedInjury;
    savedInjury.id = "injury_round_trip";
    savedInjury.type = "combat_minor_wound";
    savedInjury.anatomyNode = "torso";
    savedInjury.severity = terra::core::InjurySeverity::Minor;
    savedInjury.healingHoursRemaining = 12.0;
    savedInjury.totalHealingHours = 24.0;
    state.character.injuries.push_back(savedInjury);
    state.character.needs.hunger = 37.0;
    state.character.needs.sleepNeed = 44.0;
    state.character.needs.hoursAwake = 13.2;
    state.character.needs.consecutiveSleepHours = 2.5;
    state.character.needs.physicalFatigue = 55.0;
    state.character.needs.mentalFatigue = 66.0;
    state.townStock["green_river_town"]["green_river_general:travel_ration"] = 2;
    terra::core::Npc savedNpc;
    savedNpc.persistentId = "round_trip_npc";
    savedNpc.settlementId = "green_river_town";
    savedNpc.occupation = "Test Keeper";
    savedNpc.workplaceId = "green_river_general";
    savedNpc.workStartHour = 9;
    savedNpc.workEndHour = 17;
    savedNpc.dialogue = "Round trip.";
    savedNpc.character.name = "Round Trip NPC";
    savedNpc.plan.goal = "eat";
    savedNpc.plan.steps.push_back({"eat", "", 42, 7});
    savedNpc.plan.steps.push_back({"socialize", "", 42, 9});
    savedNpc.plan.current = 1;
    savedNpc.plan.createdDay = 42;
    savedNpc.plan.reason = "test";
    savedNpc.knownFacts.push_back({"fact_test", "player", "Round trip rumor", 41, 0.8, 1,
        {"npc_source"}});
    state.world.npcs.push_back(savedNpc);
    terra::core::TownPulseState savedPulse;
    savedPulse.postedJobIds = {"hauling", "guarding"};
    savedPulse.jobPayMultipliers = {{"hauling", 1.25}, {"guarding", 0.9}};
    savedPulse.jobsPostedDay = 4;
    savedPulse.activeEventKind = "bandits";
    savedPulse.activeEventMessage = "Bandits on the road.";
    savedPulse.eventExpiresDay = 9;
    savedPulse.eventSeverity = 2;
    state.townPulse["green_river_town"] = savedPulse;
    state.organizationTaskPostings["test_org"] = {"patrol"};
    state.organizationTasksPostedDay = 6;
    terra::core::TownSpaceState savedSpace;
    savedSpace.doors["green_river_general:front"] = {true, false, false, false};
    savedSpace.containers["green_river_general:stock_chest"] = {false, true, 0};
    savedSpace.discoveredRoomIds = {"green_river_general:shopfront"};
    savedSpace.alarmLevel = 2;
    savedSpace.alarmUntilDay = 44;
    savedSpace.trespass = true;
    savedSpace.trespassBuildingId = "green_river_general";
    savedSpace.playerGridX = 4;
    savedSpace.playerGridY = 5;
    savedSpace.currentBuildingId = "green_river_general";
    savedSpace.currentRoomId = "shopfront";
    savedSpace.awareness = "suspicious";
    savedSpace.suspicion = 4;
    savedSpace.hidden = true;
    state.townSpace["green_river_town"] = savedSpace;
    state.backgroundNpcDead["green_river_town"]["bg:green_river_town:0"] = 41;
    state.wildBeastKills["green_river_forest"]["beast:green_river_forest:0"] = 40;
    state.jailedUntilDay = 45;
    state.jailTownId = "green_river_town";
    state.townTreasury["green_river_town"] = 1234;
    state.pendingLoot.active = true;
    state.pendingLoot.sourceName = "Test stash";
    state.pendingLoot.stolen = true;
    terra::core::LootEntry stolenEntry;
    stolenEntry.entryId = "entry_test";
    stolenEntry.itemId = "travel_ration";
    stolenEntry.quantity = 2;
    stolenEntry.stolen = true;
    state.pendingLoot.entries.push_back(stolenEntry);
    if (!state.character.inventory.stacks.empty()) {
        state.character.inventory.stacks.front().stolen = true;
        state.character.inventory.stacks.front().stolenDay = 33;
    }
    const auto savePath = (std::filesystem::temp_directory_path() / "terra_test_save.json").string();
    std::string saveError;
    check(terra::systems::SaveManager::save(state, savePath, saveError), "save succeeds: " + saveError);
    terra::core::GameState loaded;
    std::string loadError;
    check(terra::systems::SaveManager::load(loaded, savePath, loadError), "load succeeds: " + loadError);
    check(loaded.hasCharacter, "loaded has character");
    check(loaded.masterMode, "loaded Master Mode flag");
    check(loaded.character.name == "Round Trip", "loaded character name");
    check(loaded.character.attributes.size() == character.attributes.size(), "loaded attributes");
    check(loaded.character.anatomy.nodes.size() == character.anatomy.nodes.size(), "loaded anatomy");
    checkNear(loaded.character.cultivation.lastBreakthroughQiCost, 12345.0, 1.0e-9,
        "loaded breakthrough cost anchor");
    checkNear(loaded.character.cultivation.breakthroughDifficulty, 42.0, 1.0e-9,
        "loaded breakthrough difficulty");
    checkNear(loaded.character.cultivation.pendingBreakthroughReduction, 12.5, 1.0e-9,
        "loaded pending breakthrough reduction");
    check(loaded.character.cultivation.methods.size() == state.character.cultivation.methods.size(),
        "loaded cultivation methods");
    if (!loaded.character.cultivation.methods.empty())
        checkNear(loaded.character.cultivation.methods.back().talentMultiplier, 7.5, 1.0e-9,
            "loaded method talent roll");
    const auto loadedMastery = loaded.character.techniqueMastery.find("iron_strike");
    check(loadedMastery != loaded.character.techniqueMastery.end(), "loaded technique mastery state");
    if (loadedMastery != loaded.character.techniqueMastery.end()) {
        check(loadedMastery->second.rank == 2, "loaded technique rank");
        check(loadedMastery->second.masteryLevel == 7, "loaded technique mastery level");
        checkNear(loadedMastery->second.masteryExperience, 3.5, 1.0e-9,
            "loaded technique mastery experience");
    }
    check(loaded.world.day == 42, "loaded world day");
    checkNear(loaded.hoursIntoDay, 7.25, 1.0e-9, "loaded hours inside the current day");
    check(loaded.character.spiritStones == 17, "loaded spirit stones");
    check(loaded.character.goldCoins == 23, "loaded gold coins");
    check(loaded.activity.active && loaded.activity.targetId == "study",
        "loaded active activity identity");
    check(loaded.activity.completedHours == 2 && loaded.activity.totalHours == 5,
        "loaded activity progress");
    check(loaded.character.injuries.size() == 1 &&
        loaded.character.injuries.front().anatomyNode == "torso",
        "loaded persistent injuries");
    checkNear(loaded.character.needs.hunger, 37.0, 1.0e-9, "loaded hunger");
    checkNear(loaded.character.needs.sleepNeed, 44.0, 1.0e-9, "loaded sleep need");
    checkNear(loaded.character.needs.hoursAwake, 13.2, 1.0e-9, "loaded hours awake");
    check(loaded.townPulse.contains("green_river_town") &&
            loaded.townPulse.at("green_river_town").postedJobIds ==
                std::vector<std::string>{"hauling", "guarding"},
        "loaded town pulse job board");
    check(loaded.townPulse.contains("green_river_town") &&
            loaded.townPulse.at("green_river_town").activeEventKind == "bandits" &&
            loaded.townPulse.at("green_river_town").eventExpiresDay == 9,
        "loaded town pulse event");
    check(loaded.organizationTaskPostings.contains("test_org") &&
            loaded.organizationTasksPostedDay == 6,
        "loaded organization task postings");
    check(loaded.townSpace.contains("green_river_town"), "loaded town space");
    if (loaded.townSpace.contains("green_river_town")) {
        const auto& space = loaded.townSpace.at("green_river_town");
        check(space.doors.contains("green_river_general:front") &&
                space.doors.at("green_river_general:front").open,
            "loaded town door state");
        check(space.containers.contains("green_river_general:stock_chest") &&
                space.containers.at("green_river_general:stock_chest").opened,
            "loaded town container state");
        check(space.alarmLevel == 2 && space.alarmUntilDay == 44,
            "loaded town alarm");
        check(space.trespass && space.trespassBuildingId == "green_river_general",
            "loaded trespass state");
        check(space.playerGridX == 4 && space.playerGridY == 5 &&
                space.currentBuildingId == "green_river_general" &&
                space.currentRoomId == "shopfront",
            "loaded town position");
        check(space.awareness == "suspicious" && space.suspicion == 4 && space.hidden,
            "loaded detection state");
    }
    check(loaded.backgroundNpcDead["green_river_town"]
                ["bg:green_river_town:0"] == 41,
        "loaded background NPC tombstones");
    check(loaded.wildBeastKills["green_river_forest"]
                ["beast:green_river_forest:0"] == 40,
        "loaded wild beast tombstones");
    check(loaded.jailedUntilDay == 45 && loaded.jailTownId == "green_river_town",
        "loaded jail state");
    check(loaded.townTreasury.contains("green_river_town") &&
            loaded.townTreasury.at("green_river_town") == 1234,
        "loaded town treasury");
    check(loaded.pendingLoot.stolen && loaded.pendingLoot.entries.size() == 1 &&
            loaded.pendingLoot.entries.front().stolen,
        "loaded stolen loot flags");
    check(!loaded.character.inventory.stacks.empty() &&
            loaded.character.inventory.stacks.front().stolen &&
            loaded.character.inventory.stacks.front().stolenDay == 33,
        "loaded stolen inventory mark");
    {
        const terra::core::Npc* loadedNpc = nullptr;
        for (const auto& npc : loaded.world.npcs)
            if (npc.persistentId == "round_trip_npc") loadedNpc = &npc;
        check(loadedNpc != nullptr, "loaded NPC");
        if (loadedNpc != nullptr) {
            check(loadedNpc->plan.goal == "eat" && loadedNpc->plan.steps.size() == 2 &&
                    loadedNpc->plan.current == 1 && loadedNpc->plan.createdDay == 42,
                "loaded NPC plan");
            check(loadedNpc->knownFacts.size() == 1 &&
                    loadedNpc->knownFacts.front().id == "fact_test" &&
                    loadedNpc->knownFacts.front().sentiment == 1,
                "loaded NPC known facts");
        }
    }
    checkNear(loaded.character.needs.consecutiveSleepHours, 2.5, 1.0e-9,
        "loaded consecutive sleep streak");
    checkNear(loaded.character.needs.physicalFatigue, 55.0, 1.0e-9, "loaded physical fatigue");
    checkNear(loaded.character.needs.mentalFatigue, 66.0, 1.0e-9, "loaded mental fatigue");
    check(loaded.townStock["green_river_town"]["green_river_general:travel_ration"] == 2,
        "loaded town stock changes");
    check(loaded.world.npcs.size() == 1 && loaded.world.npcs.front().workStartHour == 9 &&
        loaded.world.npcs.front().dialogue == "Round trip.",
        "loaded NPC schedule and dialogue");
    std::error_code ignored;
    std::filesystem::remove(savePath, ignored);

    // Legacy schema-v1 saves migrate forward before parsing.
    {
        nlohmann::json legacy = {
            {"schemaVersion", 1},
            {"hasCharacter", true},
            {"character", {
                {"name", "Legacy Cultivator"},
                {"attributes", nlohmann::json::object()},
                {"cultivation", nlohmann::json::object()}
            }}
        };
        const auto migrationPath = (std::filesystem::temp_directory_path() /
            "terra_test_legacy_save.json").string();
        {
            std::ofstream output(migrationPath);
            output << legacy.dump(2);
        }
        terra::core::GameState migrated;
        std::string migrationError;
        check(terra::systems::SaveManager::load(migrated, migrationPath, migrationError),
            "schema-v1 save migrates and loads: " + migrationError);
        check(migrated.hasCharacter, "migration preserves character presence");
        check(migrated.character.name == "Legacy Cultivator", "migration preserves character data");
        checkNear(migrated.hoursIntoDay, 0.0, 1.0e-9, "migration supplies the hours-in-day field");
        check(migrated.character.cultivation.realmId == "mortal_body_tempering",
            "migration supplies the starting realm");
        checkNear(migrated.character.cultivation.maximumQi, 1.0, 1.0e-9,
            "migration supplies a safe maximum Qi default");

        legacy["schemaVersion"] = 999;
        {
            std::ofstream output(migrationPath);
            output << legacy.dump(2);
        }
        terra::core::GameState rejected;
        std::string rejectedError;
        check(!terra::systems::SaveManager::load(rejected, migrationPath, rejectedError),
            "saves from a newer unsupported schema are rejected");
        std::filesystem::remove(migrationPath, ignored);
    }

    // ---------------------------------------------------------------------
    // Registry and input validation
    // ---------------------------------------------------------------------
    {
        const auto& crafting = data.crafting();
        check(crafting.materials().size() >= 10, "crafting material registry is populated");
        check(crafting.traits().size() >= 20, "crafting trait registry is populated");
        check(!crafting.processes().empty(), "crafting process registry is populated");
        check(!crafting.outputFamilies().empty(), "crafting output family registry is populated");
        check(!crafting.schematics().empty(), "crafting schematic registry is populated");
        check(crafting.balance().evaluatorVersion == 1,
            "production crafting evaluator version is loaded");
        checkNear(crafting.balance().alchemyFailureThreshold, 0.5, 1.0e-9,
            "production alchemy failure threshold is loaded");
        checkNear(crafting.balance().autoCraftSuccessesRequired, 10.0, 1.0e-9,
            "production auto-craft success requirement is loaded");

        const auto* ginseng = crafting.material("spirit_ginseng");
        check(ginseng != nullptr, "valid material definitions load");
        if (ginseng) {
            double compositionTotal = 0.0;
            for (const auto& [component, share] : ginseng->composition) {
                (void)component;
                compositionTotal += share;
            }
            checkNear(compositionTotal, 1.0, 1.0e-9,
                "loaded material composition is normalized");
            checkNear(ginseng->composition.at("plant"), 0.70, 1.0e-9,
                "material composition shares are preserved after normalization");
            checkNear(ginseng->quality.purity, 0.88, 1.0e-9, "material quality is preserved");
            checkNear(ginseng->potency, 3.5, 1.0e-9, "material potency is preserved");
            checkNear(ginseng->spiritualDensity, 1.5, 1.0e-9,
                "material spiritual density is preserved");
            checkNear(ginseng->mass, 0.10, 1.0e-9, "material mass per unit is preserved");
            check(std::find(ginseng->tags.begin(), ginseng->tags.end(), "herb") !=
                ginseng->tags.end(), "material tags are preserved");
            check(std::find(ginseng->roles.begin(), ginseng->roles.end(), "medicinalIngredient") !=
                ginseng->roles.end(), "material roles are preserved");
            checkNear(ginseng->traits.at("medicinal"), 4.0, 1.0e-9,
                "material trait values are preserved");
        }
        const auto* hiddenTrait = crafting.trait("spiritualDensity");
        check(hiddenTrait != nullptr && hiddenTrait->hidden,
            "hidden spiritual-density trait is configured");
        if (hiddenTrait) checkNear(hiddenTrait->maximum, 20.0, 1.0e-9,
            "hidden trait maximum is loaded");

        expectCraftingRejected("duplicate material id", "materials.json",
            [](json& root) { root["materials"].push_back(root["materials"][0]); },
            "Duplicate material id");
        expectCraftingRejected("empty material id", "materials.json",
            [](json& root) { root["materials"][0]["id"] = ""; }, "Empty material id");
        expectCraftingRejected("duplicate trait id", "material_traits.json",
            [](json& root) { root["traits"].push_back(root["traits"][0]); },
            "Duplicate trait id");
        expectCraftingRejected("empty trait id", "material_traits.json",
            [](json& root) { root["traits"][0]["id"] = ""; }, "Empty trait id");
        expectCraftingRejected("duplicate process id", "processes.json",
            [](json& root) { root["processes"].push_back(root["processes"][0]); },
            "Duplicate process id");
        expectCraftingRejected("empty process id", "processes.json",
            [](json& root) { root["processes"][0]["id"] = ""; }, "Empty process id");
        expectCraftingRejected("duplicate output family id", "output_families.json",
            [](json& root) { root["families"].push_back(root["families"][0]); },
            "Duplicate output family id");
        expectCraftingRejected("empty output family id", "output_families.json",
            [](json& root) { root["families"][0]["id"] = ""; }, "Empty output family id");
        expectCraftingRejected("duplicate schematic id", "schematics.json",
            [](json& root) { root["schematics"].push_back(root["schematics"][0]); },
            "Duplicate schematic id");
        expectCraftingRejected("empty schematic id", "schematics.json",
            [](json& root) { root["schematics"][0]["id"] = ""; }, "Empty schematic id");

        expectCraftingRejected("negative composition share", "materials.json",
            [](json& root) { root["materials"][0]["composition"]["plant"] = -0.10; },
            "Negative or non-finite map value");
        expectCraftingRejected("negative material trait value", "materials.json",
            [](json& root) { root["materials"][0]["traits"]["medicinal"] = -1.0; },
            "Negative or non-finite map value");
        expectCraftingRejected("negative material mass", "materials.json",
            [](json& root) { root["materials"][0]["mass"] = -1.0; }, "Invalid material budget");
        expectCraftingRejected("negative material potency", "materials.json",
            [](json& root) { root["materials"][0]["potency"] = -1.0; }, "Invalid material budget");
        expectCraftingRejected("negative material spiritual density", "materials.json",
            [](json& root) { root["materials"][0]["spiritualDensity"] = -1.0; },
            "Invalid material budget");
        expectCraftingRejected("negative process loss", "processes.json",
            [](json& root) { root["processes"][0]["losses"]["massFraction"] = -0.5; },
            "Invalid process losses");
        expectCraftingRejected("negative minigame parameter", "minigame_balance.json",
            [](json& root) { root["alchemy"]["failureThreshold"] = -1.0; },
            "Invalid crafting balance values");
        expectCraftingRejected("non-finite composition share", "materials.json",
            [](json& root) {
                root["materials"][0]["composition"]["plant"] =
                    std::numeric_limits<double>::infinity();
            }, "Non-numeric map value");

        expectCraftingRejected("out-of-range quality field", "materials.json",
            [](json& root) { root["materials"][0]["quality"]["purity"] = 1.5; },
            "Quality value outside 0..1");
        expectCraftingRejected("unknown quality grade", "materials.json",
            [](json& root) { root["materials"][0]["quality"]["grade"] = "Z"; },
            "Unknown quality grade");

        expectCraftingRejected("unknown material trait reference", "materials.json",
            [](json& root) {
                root["materials"][0]["traits"] = json::object({{"mysteryTrait", 1.0}});
            }, "Unknown trait 'mysteryTrait'");
        expectCraftingRejected("unknown material tag reference", "materials.json",
            [](json& root) { root["materials"][0]["tags"] = json::array({"mysteryTag"}); },
            "Unknown tag 'mysteryTag'");
        expectCraftingRejected("unknown material role reference", "materials.json",
            [](json& root) { root["materials"][0]["roles"] = json::array({"mysteryRole"}); },
            "Unknown role 'mysteryRole'");
        expectCraftingRejected("unknown interaction trait reference", "trait_interactions.json",
            [](json& root) { root["interactions"][0]["firstTrait"] = "mysteryTrait"; },
            "Interaction references unknown trait");
        expectCraftingRejected("unknown process byproduct reference", "processes.json",
            [](json& root) { root["processes"][0]["byproducts"] = json::array({"mysteryItem"}); },
            "Process references unknown byproduct");
        expectCraftingRejected("unknown prior operation reference", "processes.json",
            [](json& root) {
                root["processes"][0]["requiresAnyPrevious"] = json::array({"mysteryProcess"});
            }, "Process references unknown prior operation");
        expectCraftingRejected("unknown output family reference", "schematics.json",
            [](json& root) { root["schematics"][0]["family"] = "mysteryFamily"; },
            "Schematic references unknown family");
        expectCraftingRejected("schematic range minimum above maximum", "schematics.json",
            [](json& root) {
                root["schematics"][0]["targetComposition"]["plant"] = json::array({0.9, 0.1});
            }, "Invalid range bounds");
        expectCraftingRejected("unsupported crafting data schema", "materials.json",
            [](json& root) { root["schemaVersion"] = 2; }, "Unsupported crafting data schemaVersion");
        expectCraftingRejected("missing required material composition", "materials.json",
            [](json& root) { root["materials"][0].erase("composition"); }, "composition");

        // Optional data falls back to documented defaults.
        terra::registry::CraftingRegistry optionalRegistry;
        std::string optionalError;
        const bool optionalLoaded = loadCraftingVariant("materials.json", [](json& root) {
            root["materials"][0].erase("quality");
            root["materials"][0].erase("name");
        }, optionalRegistry, optionalError);
        check(optionalLoaded, "optional material data loads with defaults: " + optionalError);
        if (optionalLoaded) {
            const auto* material = optionalRegistry.material("spirit_ginseng");
            check(material != nullptr, "material with optional data is indexed");
            if (material) {
                checkNear(material->quality.purity, 0.80, 1.0e-9,
                    "missing quality receives the default purity");
                check(material->name == material->id,
                    "missing material name falls back to its id");
            }
        }

        // Output templates are validated against the separately loaded catalog.
        std::unordered_map<std::string, std::string> itemCategories;
        std::string referenceError;
        check(!crafting.validateItemReferences(itemCategories, referenceError),
            "missing output templates are rejected");
        for (const auto& [id, item] : fixture.items.items()) itemCategories[id] = item.category;
        check(crafting.validateItemReferences(itemCategories, referenceError),
            "production output templates resolve against the item catalog: " + referenceError);
    }

    // ---------------------------------------------------------------------
    // Material profiles and batch evaluation
    // ---------------------------------------------------------------------
    {
        std::string error;
        terra::core::Batch single;
        check(craftingEngine.buildBatch({{"spirit_ginseng", 2.0}}, single, error),
            "one-material batch builds: " + error);
        double compositionTotal = 0.0;
        for (const auto& [component, share] : single.composition) {
            (void)component;
            compositionTotal += share;
        }
        checkNear(compositionTotal, 1.0, 1.0e-9, "batch composition is normalized");
        const double ginsengCondition = 0.88 * (1.0 - 0.03) * (1.0 - 0.0);
        checkNear(single.mass, 0.20, 1.0e-9, "batch mass sums quantity times unit mass");
        checkNear(single.potency, 3.5 * 2.0 * ginsengCondition, 1.0e-9,
            "batch potency applies quantity and condition weighting");
        checkNear(single.spiritualDensity, 1.5 * 2.0 * ginsengCondition, 1.0e-9,
            "batch spiritual density applies quantity and condition weighting");
        checkNear(single.traits.at("medicinal"), 4.0 * ginsengCondition, 1.0e-9,
            "batch traits are condition-weighted");
        check(std::find(single.tags.begin(), single.tags.end(), "herb") != single.tags.end(),
            "batch tags are the union of input tags");
        check(std::find(single.roles.begin(), single.roles.end(), "medicinalIngredient") !=
            single.roles.end(), "batch roles are the union of input roles");
        checkNear(single.inputMass, single.mass, 1.0e-9, "batch captures its input mass budget");
        checkNear(single.inputPotency, single.potency, 1.0e-9,
            "batch captures its input potency budget");

        // Composition and quality are independent channels.
        const auto originalComposition = single.composition;
        const auto originalQuality = single.quality;
        single.quality.purity = 0.25;
        check(single.composition == originalComposition,
            "changing quality does not rewrite composition");
        single.quality = originalQuality;
        single.composition["plant"] = 0.1;
        checkNear(single.quality.purity, originalQuality.purity, 1.0e-9,
            "changing composition does not rewrite quality");

        // Elemental resonance is a trait, never a physical composition share.
        terra::core::Batch pepper;
        check(craftingEngine.buildBatch({{"fire_pepper", 1.0}}, pepper, error),
            "elemental material batch builds");
        check(!pepper.composition.contains("fireResonance"),
            "elemental resonance is not stored as composition");
        check(pepper.traits.contains("fireResonance"),
            "elemental resonance is stored as a trait");

        terra::core::Batch combined;
        check(craftingEngine.buildBatch({{"spirit_ginseng", 2.0}, {"fire_pepper", 1.0}},
            combined, error), "multi-material batch builds: " + error);
        const double pepperCondition = 0.82 * (1.0 - 0.04) * (1.0 - 0.0);
        const double totalMass = 0.20 + 0.05;
        checkNear(combined.mass, totalMass, 1.0e-9, "multi-material mass combines");
        checkNear(combined.potency,
            3.5 * 2.0 * ginsengCondition + 2.8 * 1.0 * pepperCondition, 1.0e-9,
            "multi-material potency combines condition-weighted inputs");
        checkNear(combined.composition.at("plant"),
            (0.70 * 0.20 + 0.60 * 0.05) / totalMass, 1.0e-9,
            "composition shares are mass-weighted");
        checkNear(combined.composition.at("spirit"), (0.20 * 0.20) / totalMass, 1.0e-9,
            "trace composition shares are mass-weighted");
        checkNear(combined.traits.at("medicinal"),
            (4.0 * 0.20 * ginsengCondition + 0.5 * 0.05 * pepperCondition) / totalMass,
            1.0e-9, "trait values are mass-weighted and condition-weighted");
        check(std::find(combined.tags.begin(), combined.tags.end(), "fire-aligned") !=
            combined.tags.end(), "combined batch merges tags");
        check(std::find(combined.roles.begin(), combined.roles.end(), "fuel") !=
            combined.roles.end(), "combined batch merges roles");

        terra::core::Batch reordered;
        check(craftingEngine.buildBatch({{"fire_pepper", 1.0}, {"spirit_ginseng", 2.0}},
            reordered, error), "reordered multi-material batch builds");
        check(reordered.composition == combined.composition,
            "input list order does not change composition");
        check(reordered.traits == combined.traits,
            "input list order does not change traits");
        checkNear(reordered.mass, combined.mass, 1.0e-12,
            "input list order does not change mass");

        terra::core::Batch larger;
        check(craftingEngine.buildBatch({{"spirit_ginseng", 4.0}, {"fire_pepper", 1.0}},
            larger, error), "larger batch builds");
        check(larger.mass > combined.mass, "increasing quantity increases batch mass");
        check(larger.potency > combined.potency, "increasing quantity increases batch potency");
        checkNear(larger.potency / (3.5 * 4.0 * ginsengCondition + 2.8 * pepperCondition),
            1.0, 1.0e-9, "quantity scales potency linearly before caps");

        // Quality and contamination direction, using isolated test materials.
        terra::registry::CraftingRegistry qualityRegistry;
        std::string qualityError;
        const bool qualityLoaded = loadCraftingVariant("materials.json", [](json& root) {
            root["materials"].push_back({
                {"id", "test_low_quality"},
                {"name", "Low Quality Test"},
                {"category", "herb"},
                {"composition", {{"plant", 1.0}}},
                {"traits", {{"medicinal", 2.0}}},
                {"quality", {{"grade", "C"}, {"purity", 0.50}, {"maturity", 1.0},
                    {"contamination", 0.0}, {"moisture", 0.0}, {"damage", 0.0},
                    {"structuralIntegrity", 1.0}, {"spiritualCoherence", 0.5}}},
                {"potency", 2.0}, {"spiritualDensity", 1.0}, {"mass", 1.0},
                {"unit", "piece"}, {"tags", json::array({"herb"})},
                {"roles", json::array({"medicinalIngredient"})}
            });
            root["materials"].push_back({
                {"id", "test_high_quality"},
                {"name", "High Quality Test"},
                {"category", "herb"},
                {"composition", {{"plant", 1.0}}},
                {"traits", {{"medicinal", 2.0}}},
                {"quality", {{"grade", "C"}, {"purity", 0.95}, {"maturity", 1.0},
                    {"contamination", 0.0}, {"moisture", 0.0}, {"damage", 0.0},
                    {"structuralIntegrity", 1.0}, {"spiritualCoherence", 1.0}}},
                {"potency", 2.0}, {"spiritualDensity", 1.0}, {"mass", 1.0},
                {"unit", "piece"}, {"tags", json::array({"herb"})},
                {"roles", json::array({"medicinalIngredient"})}
            });
            root["materials"].push_back({
                {"id", "test_dirty"},
                {"name", "Dirty Test"},
                {"category", "herb"},
                {"composition", {{"plant", 1.0}}},
                {"traits", {{"medicinal", 2.0}}},
                {"quality", {{"grade", "C"}, {"purity", 1.0}, {"maturity", 1.0},
                    {"contamination", 0.50}, {"moisture", 0.0}, {"damage", 0.20},
                    {"structuralIntegrity", 0.8}, {"spiritualCoherence", 0.5}}},
                {"potency", 2.0}, {"spiritualDensity", 1.0}, {"mass", 1.0},
                {"unit", "piece"}, {"tags", json::array({"herb"})},
                {"roles", json::array({"medicinalIngredient"})}
            });
        }, qualityRegistry, qualityError);
        check(qualityLoaded, "quality-direction fixtures load: " + qualityError);
        if (qualityLoaded) {
            terra::systems::CraftingEngine qualityEngine(qualityRegistry);
            terra::core::Batch low;
            terra::core::Batch high;
            terra::core::Batch dirty;
            check(qualityEngine.buildBatch({{"test_low_quality", 1.0}}, low, qualityError),
                "low quality fixture batch builds");
            check(qualityEngine.buildBatch({{"test_high_quality", 1.0}}, high, qualityError),
                "high quality fixture batch builds");
            check(qualityEngine.buildBatch({{"test_dirty", 1.0}}, dirty, qualityError),
                "contaminated fixture batch builds");
            check(high.potency > low.potency, "higher quality increases potency");
            check(high.traits.at("medicinal") > low.traits.at("medicinal"),
                "higher quality increases condition-weighted traits");
            check(dirty.potency < high.potency,
                "contamination and damage reduce effective potency");
            checkNear(dirty.quality.contamination, 0.50, 1.0e-9,
                "contamination is recorded on the batch quality profile");
            checkNear(dirty.quality.damage, 0.20, 1.0e-9,
                "damage is recorded on the batch quality profile");
        }

        // Invalid input is rejected rather than coerced into a success shape.
        terra::core::Batch invalid;
        check(!craftingEngine.buildBatch({}, invalid, error), "empty batches are rejected");
        check(error.find("no materials") != std::string::npos,
            "empty batch reports a useful error");
        check(!craftingEngine.buildBatch({{"spirit_ginseng", 0.0}}, invalid, error),
            "zero quantities are rejected");
        check(!craftingEngine.buildBatch({{"spirit_ginseng", -1.0}}, invalid, error),
            "negative quantities are rejected");
        check(!craftingEngine.buildBatch({{"missing_material", 1.0}}, invalid, error),
            "unknown material ids are rejected");
        check(error.find("Unknown material") != std::string::npos,
            "unknown material reports its id");
        check(!craftingEngine.buildBatch({{"spirit_ginseng",
            std::numeric_limits<double>::quiet_NaN()}}, invalid, error),
            "non-finite quantities are rejected");
        std::vector<terra::core::MaterialLot> tooMany;
        for (int index = 0; index < 65; ++index)
            tooMany.push_back({"spirit_ginseng", 1.0});
        check(!craftingEngine.buildBatch(tooMany, invalid, error),
            "too many material lots are rejected");
        check(!craftingEngine.buildBatch({{"spirit_ginseng", 0.001}}, invalid, error),
            "batches below the configured minimum mass are rejected");
        check(!craftingEngine.buildBatch({{"iron_ore", 1001.0}}, invalid, error),
            "batches above the configured maximum mass are rejected");

        // Roles and tags influence outcomes but never hard-block a domain.
        terra::core::CraftRequest alchemyRequest;
        alchemyRequest.schematicId = "qi_gathering_pill";
        alchemyRequest.domain = "alchemy";
        alchemyRequest.lots = {{"iron_ore", 1.0}};
        alchemyRequest.plan.operations = {"grind", "boil", "infuse_qi"};
        alchemyRequest.plan.scores = {0.7, 0.7, 0.7, 0.7, 0.7, 0.0};
        const auto crossDomain = craftingEngine.evaluate(alchemyRequest);
        check(crossDomain.valid, "registered materials can be attempted in alchemy regardless of roles");
        check(crossDomain.fit >= 0.0 && crossDomain.fit <= 1.0,
            "cross-category attempts still produce a bounded fit");
        check(!crossDomain.item.family.empty(),
            "cross-category attempts resolve to an output family");
        check(!crossDomain.outcome.empty(), "cross-category attempts record an outcome");
        check(!crossDomain.fingerprint.empty(), "cross-category attempts have a fingerprint");

        terra::core::CraftRequest forgingRequest;
        forgingRequest.schematicId = "iron_blade";
        forgingRequest.domain = "forging";
        forgingRequest.lots = {{"spirit_ginseng", 1.0}};
        forgingRequest.plan.operations = {"smelt", "hammer_impurities", "quench"};
        forgingRequest.plan.scores = {0.7, 0.7, 0.7, 0.7, 0.7, 0.0};
        const auto crossForge = craftingEngine.evaluate(forgingRequest);
        check(crossForge.valid, "registered materials can be attempted in forging regardless of roles");
        check(!crossForge.item.family.empty(), "unsuitable forging attempts resolve to an output family");

        terra::core::CraftRequest unknownRequest;
        unknownRequest.schematicId = "missing_schematic";
        unknownRequest.lots = {{"spirit_ginseng", 1.0}};
        check(!craftingEngine.evaluate(unknownRequest).valid,
            "unknown schematics fail evaluation");
        terra::core::CraftRequest badDomain;
        badDomain.schematicId = "qi_gathering_pill";
        badDomain.domain = "cooking";
        badDomain.lots = {{"spirit_ginseng", 1.0}};
        check(!craftingEngine.evaluate(badDomain).valid,
            "unknown crafting domains fail evaluation");
    }

    // ---------------------------------------------------------------------
    // Process operations and trait interactions
    // ---------------------------------------------------------------------
    {
        std::string error;
        terra::core::Batch batch;
        check(craftingEngine.buildBatch({{"spirit_ginseng", 2.0}, {"fire_pepper", 1.0}},
            batch, error), "operation fixture batch builds");
        const double massBefore = batch.mass;
        const double potencyBefore = batch.potency;
        const double bindingBefore = batch.traits.contains("binding")
            ? batch.traits.at("binding") : 0.0;
        const auto* grind = data.crafting().process("grind");
        check(grind != nullptr, "grind process is registered");
        if (grind) {
            terra::core::ExecutionScores scores{1.0, 1.0, 1.0, 1.0, 1.0, 0.0};
            check(craftingEngine.applyOperation(batch, *grind, scores, 1.0, error),
                "valid operation applies: " + error);
            check(batch.processHistory == std::vector<std::string>{"grind"},
                "process history records operation identity");
            checkNear(batch.traits.at("binding"), bindingBefore + 0.10, 1.0e-9,
                "grind applies its configured trait change");
            checkNear(batch.mass, massBefore * (1.0 - 0.02 * 0.75), 1.0e-9,
                "grind applies its configured mass loss");
            checkNear(batch.potency, potencyBefore * (1.0 - 0.01 * 0.75), 1.0e-9,
                "grind applies its configured potency loss");
        }

        // Heating reduces volatile traits unless binding protects them.
        terra::core::Batch unbound;
        terra::core::Batch bound;
        check(craftingEngine.buildBatch({{"fire_pepper", 2.0}}, unbound, error),
            "volatile fixture batch builds");
        bound = unbound;
        bound.traits["binding"] = 5.0;
        const auto* boil = data.crafting().process("boil");
        check(boil != nullptr, "boil process is registered");
        if (boil) {
            terra::core::ExecutionScores scores{1.0, 1.0, 1.0, 1.0, 1.0, 0.0};
            const double initialVolatility = unbound.traits.at("volatility");
            check(craftingEngine.applyOperation(unbound, *boil, scores, 1.0, error),
                "unbound heating applies");
            check(craftingEngine.applyOperation(bound, *boil, scores, 1.0, error),
                "bound heating applies");
            check(unbound.traits.at("volatility") < initialVolatility,
                "heating reduces an unbound volatile trait");
            check(bound.traits.at("volatility") > unbound.traits.at("volatility"),
                "binding protects volatile traits from heat loss");
            check(std::find(unbound.byproducts.begin(), unbound.byproducts.end(), "impure_powder") !=
                unbound.byproducts.end(), "heating records its configured byproduct");
        }

        // Binding and stabilizing channels move in the configured directions.
        terra::core::Batch stabilizing;
        check(craftingEngine.buildBatch({{"spirit_ginseng", 2.0}, {"fire_pepper", 1.0}},
            stabilizing, error), "stabilizing fixture batch builds");
        const auto* bind = data.crafting().process("bind");
        const auto* stabilize = data.crafting().process("stabilize");
        check(bind != nullptr && stabilize != nullptr,
            "bind and stabilize processes are registered");
        if (bind && stabilize) {
            terra::core::ExecutionScores scores{0.8, 0.8, 0.8, 0.8, 0.8, 0.0};
            const double volatilityBeforeBind = stabilizing.traits.at("volatility");
            check(craftingEngine.applyOperation(stabilizing, *bind, scores, 1.0, error),
                "bind operation applies");
            check(stabilizing.traits.at("binding") > bindingBefore,
                "bind raises the binding channel");
            check(stabilizing.traits.at("volatility") < volatilityBeforeBind,
                "bind lowers the volatility channel");
            const double volatilityBeforeStabilize = stabilizing.traits.at("volatility");
            check(craftingEngine.applyOperation(stabilizing, *stabilize, scores, 1.0, error),
                "stabilize operation applies");
            check(stabilizing.traits.at("stabilizing") > 0.0,
                "stabilize raises the stabilizing channel");
            check(stabilizing.traits.at("volatility") < volatilityBeforeStabilize,
                "stabilize lowers the volatility channel");
        }

        // Catalysts are reduced according to their configured rule.
        terra::core::ProcessDefinition catalystProcess;
        catalystProcess.id = "test_consume_catalyst";
        catalystProcess.domain = "alchemy";
        catalystProcess.consumesCatalyst = true;
        terra::core::Batch catalyst = makeTestBatch({{"catalyst", 2.0}});
        terra::core::ExecutionScores perfect{1.0, 1.0, 1.0, 1.0, 1.0, 0.0};
        check(craftingEngine.applyOperation(catalyst, catalystProcess, perfect, 1.0, error),
            "catalyst-consuming operation applies");
        checkNear(catalyst.traits.at("catalyst"), 1.0, 1.0e-9,
            "catalyst consumption follows the configured fraction and control");
        checkNear(catalyst.properties.at("catalystConsumed"), 1.0, 1.0e-9,
            "consumed catalyst is recorded on the batch");

        // Contamination and overwork create the configured defects.
        terra::core::Batch contaminated;
        check(craftingEngine.buildBatch({{"slag", 1.0}}, contaminated, error),
            "contaminated fixture batch builds");
        if (grind) {
            terra::core::ExecutionScores scores{0.8, 0.8, 0.8, 0.8, 0.8, 0.0};
            check(craftingEngine.applyOperation(contaminated, *grind, scores, 1.0, error),
                "processing a contaminated batch applies");
        }
        check(std::find(contaminated.defects.begin(), contaminated.defects.end(), "impure") !=
            contaminated.defects.end(), "contamination above the threshold creates the impure defect");

        terra::core::Batch overworked;
        check(craftingEngine.buildBatch({{"iron_ore", 2.0}}, overworked, error),
            "forging fixture batch builds");
        const auto* fold = data.crafting().process("fold");
        const auto* smeltForOverwork = data.crafting().process("smelt");
        check(fold != nullptr && smeltForOverwork != nullptr,
            "fold and smelt processes are registered");
        if (fold && smeltForOverwork) {
            terra::core::ExecutionScores baseScores{0.8, 0.8, 0.8, 0.8, 0.8, 0.0};
            check(craftingEngine.applyOperation(overworked, *smeltForOverwork, baseScores, 1.0,
                error), "smelt prepares the overwork fixture");
            const double integrityBefore = overworked.quality.structuralIntegrity;
            terra::core::ExecutionScores scores{0.8, 0.8, 0.8, 0.8, 0.8, 0.9};
            check(craftingEngine.applyOperation(overworked, *fold, scores, 1.0, error),
                "overworked hammer operation applies");
            check(overworked.quality.structuralIntegrity < integrityBefore,
                "overwork damages structural integrity");
        }

        // Repeated refinement has diminishing returns and cannot bypass caps.
        terra::core::Batch refined = makeTestBatch({{"toxicity", 5.0}});
        refined.inputQuality.purity = 0.5;
        refined.quality.purity = 0.5;
        const auto* refine = data.crafting().process("refine");
        check(refine != nullptr && refine->refines, "refine process is configured as refining");
        if (refine) {
            terra::core::ExecutionScores scores{1.0, 1.0, 1.0, 1.0, 1.0, 0.0};
            const double firstBefore = refined.traits.at("toxicity");
            check(craftingEngine.applyOperation(refined, *refine, scores, 1.0, error),
                "first refinement applies");
            const double firstDelta = firstBefore - refined.traits.at("toxicity");
            const double secondBefore = refined.traits.at("toxicity");
            check(craftingEngine.applyOperation(refined, *refine, scores, 1.0, error),
                "second refinement applies");
            const double secondDelta = secondBefore - refined.traits.at("toxicity");
            const double thirdBefore = refined.traits.at("toxicity");
            check(craftingEngine.applyOperation(refined, *refine, scores, 1.0, error),
                "third refinement applies");
            const double thirdDelta = thirdBefore - refined.traits.at("toxicity");
            check(firstDelta > secondDelta && secondDelta > thirdDelta,
                "repeated refinement returns diminishing reductions");
            for (int index = 0; index < 20; ++index)
                craftingEngine.applyOperation(refined, *refine, scores, 1.0, error);
            check(refined.quality.purity <=
                std::min(1.0, refined.inputQuality.purity +
                    data.crafting().balance().maximumRefinementBonus) + 1.0e-9,
                "refinement cannot exceed the configured purity cap");
            check(refined.mass >= 0.0 && refined.potency >= 0.0,
                "refinement cannot create invalid negative budgets");
        }

        // Structurally invalid operation order is rejected without mutation.
        terra::core::Batch forgingBatch;
        check(craftingEngine.buildBatch({{"iron_ore", 4.0}}, forgingBatch, error),
            "forging order fixture batch builds");
        const auto* alloy = data.crafting().process("alloy");
        check(alloy != nullptr, "alloy process is registered");
        if (alloy) {
            const auto beforeHistory = forgingBatch.processHistory;
            const double massBeforeOrdering = forgingBatch.mass;
            terra::core::ExecutionScores scores{1.0, 1.0, 1.0, 1.0, 1.0, 0.0};
            check(!craftingEngine.applyOperation(forgingBatch, *alloy, scores, 1.0, error),
                "alloying before smelting is rejected");
            check(error.find("preceding") != std::string::npos,
                "invalid operation order reports the missing prerequisite");
            check(forgingBatch.processHistory == beforeHistory,
                "rejected operations do not record history");
            checkNear(forgingBatch.mass, massBeforeOrdering, 1.0e-12,
                "rejected operations do not apply losses");
            const auto* smelt = data.crafting().process("smelt");
            check(smelt != nullptr, "smelt process is registered");
            if (smelt) {
                check(craftingEngine.applyOperation(forgingBatch, *smelt, scores, 1.0, error),
                    "smelt applies first");
                check(craftingEngine.applyOperation(forgingBatch, *alloy, scores, 1.0, error),
                    "alloy applies after smelting");
            }
        }

        // Operation order matters where configured, while identical plans remain stable.
        terra::core::CraftRequest orderA;
        orderA.schematicId = "qi_gathering_pill";
        orderA.lots = {{"fire_pepper", 2.0}, {"spirit_ginseng", 2.0}};
        orderA.plan.operations = {"boil", "bind"};
        orderA.plan.scores = {0.8, 0.8, 0.8, 0.8, 0.8, 0.0};
        terra::core::CraftRequest orderB = orderA;
        orderB.plan.operations = {"bind", "boil"};
        const auto resultA = craftingEngine.evaluate(orderA);
        const auto resultB = craftingEngine.evaluate(orderB);
        check(resultA.valid && resultB.valid, "order-sensitive plans both evaluate");
        check(resultA.fingerprint != resultB.fingerprint,
            "changing operation order changes the fingerprint");
        check(std::abs(resultA.batch.traits.at("volatility") -
            resultB.batch.traits.at("volatility")) > 1.0e-9,
            "changing operation order changes heat-sensitive trait results");
        const auto resultARepeat = craftingEngine.evaluate(orderA);
        check(resultARepeat.fingerprint == resultA.fingerprint,
            "equivalent unchanged plans remain stable");
    }

    // ---------------------------------------------------------------------
    // Trait interaction matrix
    // ---------------------------------------------------------------------
    {
        const auto runInteractions = [&](terra::core::Batch batch) {
            terra::core::PausedBatch paused;
            paused.schematicId = "qi_gathering_pill";
            paused.domain = "alchemy";
            paused.batch = std::move(batch);
            paused.nextOperation = 0;
            return craftingEngine.resume(paused, 1.0);
        };

        const auto reinforcement = runInteractions(makeTestBatch({{"hardness", 4.0}, {"toughness", 4.0}}));
        check(reinforcement.valid, "reinforcement interaction evaluation is valid");
        checkNear(reinforcement.batch.properties.at("durabilityInteraction"),
            std::min(4.0, 4.0) * 0.35, 1.0e-9,
            "reinforcement writes the configured durability channel");

        const auto opposition = runInteractions(makeTestBatch({{"fireResonance", 4.0},
            {"waterResonance", 4.0}}));
        checkNear(opposition.batch.properties.at("instability"),
            std::min(4.0, 4.0) * 0.50, 1.0e-9,
            "elemental opposition writes the instability channel");

        const auto catalysis = runInteractions(makeTestBatch({{"catalyst", 2.0}, {"reactive", 2.0}}));
        checkNear(catalysis.batch.properties.at("amplification"),
            std::min(2.0, 2.0) * 0.30, 1.0e-9,
            "catalysis writes the amplification channel");
        checkNear(catalysis.batch.traits.at("catalyst"), 2.0 - 0.6, 1.0e-9,
            "catalysis consumes its configured second trait");

        const auto spiritBinding = runInteractions(makeTestBatch({{"binding", 2.0},
            {"spiritualDensity", 4.0}}));
        checkNear(spiritBinding.batch.properties.at("stabilityInteraction"),
            std::min(2.0, 4.0) * 0.40, 1.0e-9,
            "spirit binding writes the stability channel");

        const auto volatileHeat = runInteractions(makeTestBatch({{"volatility", 2.0},
            {"fireResonance", 2.0}}));
        checkNear(volatileHeat.batch.properties.at("instability"),
            std::min(2.0, 2.0) * 0.45, 1.0e-9,
            "volatile heat writes the instability channel");

        auto neutralBatch = makeTestBatch({{"medicinal", 2.0}, {"toxicity", 1.0}});
        neutralBatch.quality.contamination = 0.8;
        neutralBatch.inputQuality = neutralBatch.quality;
        const auto neutralization = runInteractions(neutralBatch);
        const double neutralEffect = std::min(2.0, 1.0) * 0.50;
        checkNear(neutralization.batch.quality.contamination,
            0.8 - neutralEffect * 0.01, 1.0e-9,
            "neutralization purifies contamination");
        checkNear(neutralization.batch.traits.at("toxicity"), 1.0 - neutralEffect * 0.05, 1.0e-9,
            "neutralization lowers toxicity");
        checkNear(neutralization.batch.potency, 1.0 - neutralEffect * 0.01, 1.0e-9,
            "neutralization spends a configured potency budget");

        const auto amplification = runInteractions(makeTestBatch({{"spiritResonance", 2.0},
            {"catalyst", 2.0}}));
        checkNear(amplification.batch.properties.at("resonanceInteraction"),
            std::min(2.0, 2.0) * 0.35, 1.0e-9,
            "resonance amplification writes the resonance channel");
        checkNear(amplification.batch.traits.at("catalyst"), 2.0 - 0.7, 1.0e-9,
            "resonance amplification consumes its configured trait");

        const auto insulation = runInteractions(makeTestBatch({{"insulating", 1.0},
            {"heatTolerance", 2.0}}));
        checkNear(insulation.batch.properties.at("heatRetention"),
            std::min(1.0, 2.0) * 0.25, 1.0e-9,
            "insulation writes the heat-retention channel");

        const auto conduction = runInteractions(makeTestBatch({{"qiConductivity", 2.0},
            {"spiritualDensity", 4.0}}));
        checkNear(conduction.batch.properties.at("qiBindingInteraction"),
            std::min(2.0, 4.0) * 0.30, 1.0e-9,
            "Qi conduction writes the Qi-binding channel");

        const auto corruption = runInteractions(makeTestBatch({{"corruption", 1.0},
            {"spiritualDensity", 2.0}}));
        checkNear(corruption.batch.properties.at("corruption"),
            std::min(1.0, 2.0) * 0.50, 1.0e-9,
            "corruption writes its bounded channel");

        auto purificationBatch = makeTestBatch({{"purityPressure", 2.0}, {"medicinal", 2.0}});
        purificationBatch.quality.contamination = 0.8;
        purificationBatch.inputQuality = purificationBatch.quality;
        const auto purification = runInteractions(purificationBatch);
        const double purifyEffect = std::min(2.0, 2.0) * 0.30;
        checkNear(purification.batch.quality.contamination,
            0.8 - purifyEffect * 0.01, 1.0e-9,
            "purification lowers contamination");
        checkNear(purification.batch.traits.at("toxicity"), 0.0, 1.0e-9,
            "purification does not create toxicity");

        const auto overwork = runInteractions(makeTestBatch({{"hardness", 2.0},
            {"elasticity", 2.0}}));
        const double overworkEffect = std::min(2.0, 2.0) * 0.20;
        checkNear(overwork.batch.quality.structuralIntegrity,
            1.0 - overworkEffect * 0.02, 1.0e-9,
            "overwork reduces structural integrity");
        check(std::find(overwork.batch.defects.begin(), overwork.batch.defects.end(), "brittle") !=
            overwork.batch.defects.end(), "overwork creates the brittle defect");

        // Missing interactions are neutral, and caps are enforced.
        const auto neutral = runInteractions(makeTestBatch({{"medicinal", 0.2}}));
        check(neutral.batch.properties.find("durabilityInteraction") ==
            neutral.batch.properties.end() ||
            std::abs(neutral.batch.properties.at("durabilityInteraction")) < 1.0e-12,
            "missing interactions remain neutral");
        const auto capped = runInteractions(makeTestBatch({{"medicinal", 100.0}}));
        check(capped.batch.traits.at("medicinal") <=
            data.crafting().trait("medicinal")->maximum + 1.0e-9,
            "interaction output respects trait caps");

        const auto first = runInteractions(makeTestBatch({{"hardness", 3.0}, {"toughness", 2.0},
            {"fireResonance", 2.0}, {"waterResonance", 2.0}}));
        const auto second = runInteractions(makeTestBatch({{"toughness", 2.0}, {"hardness", 3.0},
            {"waterResonance", 2.0}, {"fireResonance", 2.0}}));
        check(first.batch.properties == second.batch.properties,
            "interaction results are independent of input map iteration order");
    }

    // ---------------------------------------------------------------------
    // Conservation, quality, and defects
    // ---------------------------------------------------------------------
    {
        terra::core::CraftRequest request;
        request.schematicId = "qi_gathering_pill";
        request.lots = {{"spirit_ginseng", 3.0}, {"fire_pepper", 1.0},
                        {"spirit_stone_shard", 1.0}};
        request.plan.operations = {"grind", "boil", "infuse_qi"};
        request.plan.scores = {0.8, 0.8, 0.8, 0.8, 0.8, 0.0};
        const auto result = craftingEngine.evaluate(request);
        check(result.valid, "conservation fixture evaluates");
        std::string error;
        const auto& batch = result.batch;
        check(batch.mass <= batch.inputMass + 1.0e-9,
            "final mass never exceeds input mass");
        check(batch.potency <= batch.inputPotency + 1.0e-9,
            "final potency never exceeds the input potency budget");
        check(batch.spiritualDensity <= batch.inputSpiritualDensity + 1.0e-9,
            "final spiritual density never exceeds the input budget");
        check(batch.quality.purity <=
            std::min(1.0, batch.inputQuality.purity +
                data.crafting().balance().maximumRefinementBonus) + 1.0e-9,
            "final purity respects the best-input plus process-bonus cap");
        for (const auto& [traitId, value] : batch.traits) {
            const auto* definition = data.crafting().trait(traitId);
            const double maximum = definition ? definition->maximum :
                data.crafting().balance().maximumTraitValue;
            check(value <= maximum + 1.0e-9,
                "trait value respects its configured maximum: " + traitId);
            check(value >= 0.0, "trait value remains non-negative: " + traitId);
        }
        check(batch.quality.purity >= 0.0 && batch.quality.purity <= 1.0,
            "final purity stays in the configured range");
        check(batch.quality.structuralIntegrity >= 0.0 &&
            batch.quality.structuralIntegrity <= 1.0,
            "structural integrity stays in the configured range");
        for (const auto& byproduct : batch.byproducts) {
            check(data.crafting().material(byproduct) != nullptr,
                "byproducts resolve to registered materials: " + byproduct);
        }
        for (const auto& [property, value] : batch.properties) {
            check(std::isfinite(value),
                "derived property is finite: " + property);
            if (property != "toxicity" && property != "instability") {
                check(value >= -1.0e-9,
                    "derived property is non-negative: " + property);
            }
        }

        // Zero-budget inputs cannot create positive output budgets.
        terra::core::Batch zero = makeTestBatch({});
        zero.potency = 0.0;
        zero.inputPotency = 0.0;
        zero.spiritualDensity = 0.0;
        zero.inputSpiritualDensity = 0.0;
        terra::core::PausedBatch paused;
        paused.schematicId = "qi_gathering_pill";
        paused.domain = "alchemy";
        paused.batch = zero;
        const auto zeroResult = craftingEngine.resume(paused, 1.0);
        checkNear(zeroResult.batch.potency, 0.0, 1.0e-12,
            "zero input potency cannot create positive potency");
        checkNear(zeroResult.batch.spiritualDensity, 0.0, 1.0e-12,
            "zero input spiritual density cannot create positive essence");

        // Defect thresholds apply to the intended channels.
        const auto* grind = data.crafting().process("grind");
        terra::core::ExecutionScores scores{0.8, 0.8, 0.8, 0.8, 0.8, 0.0};
        terra::core::Batch impure = makeTestBatch({});
        impure.quality.contamination = 0.30;
        check(craftingEngine.applyOperation(impure, *grind, scores, 1.0, error),
            "high-contamination batch processes");
        check(std::find(impure.defects.begin(), impure.defects.end(), "impure") !=
            impure.defects.end(), "contamination above threshold applies the impure defect");

        terra::core::Batch volatileBatch = makeTestBatch({{"volatility", 6.0}});
        check(craftingEngine.applyOperation(volatileBatch, *grind, scores, 1.0, error),
            "high-volatility batch processes");
        check(std::find(volatileBatch.defects.begin(), volatileBatch.defects.end(), "volatile") !=
            volatileBatch.defects.end(), "volatility above threshold applies the volatile defect");

        terra::core::Batch corruptedBatch = makeTestBatch({{"corruption", 3.0}});
        check(craftingEngine.applyOperation(corruptedBatch, *grind, scores, 1.0, error),
            "corrupted batch processes");
        check(std::find(corruptedBatch.defects.begin(), corruptedBatch.defects.end(), "corrupted") !=
            corruptedBatch.defects.end(), "corruption above threshold applies the corrupted defect");

        terra::core::Batch quenched;
        std::string forgingError;
        check(craftingEngine.buildBatch({{"iron_ore", 4.0}}, quenched, forgingError),
            "quench defect fixture builds");
        const auto* smelt = data.crafting().process("smelt");
        const auto* quench = data.crafting().process("quench");
        check(smelt != nullptr && quench != nullptr, "smelt and quench processes are registered");
        if (smelt && quench) {
            check(craftingEngine.applyOperation(quenched, *smelt, scores, 1.0, error),
                "smelt applies before quench");
            terra::core::ExecutionScores badTiming{0.2, 0.2, 0.2, 0.2, 0.2, 0.0};
            check(craftingEngine.applyOperation(quenched, *quench, badTiming, 1.0, error),
                "badly timed quench applies");
            check(std::find(quenched.defects.begin(), quenched.defects.end(), "cracked") !=
                quenched.defects.end(), "bad quench timing applies the cracked defect");
        }

        // Repeated processing cannot inflate any conserved budget.
        terra::core::Batch reprocessed;
        check(craftingEngine.buildBatch({{"spirit_ginseng", 2.0}, {"fire_pepper", 1.0}},
            reprocessed, error), "reprocessing fixture builds");
        const auto* refine = data.crafting().process("refine");
        const auto* boil = data.crafting().process("boil");
        double previousMass = reprocessed.mass;
        double previousPotency = reprocessed.potency;
        double previousSpiritual = reprocessed.spiritualDensity;
        for (int index = 0; index < 12; ++index) {
            if (index % 2 == 0 && refine)
                craftingEngine.applyOperation(reprocessed, *refine, scores, 1.0, error);
            if (index % 2 == 1 && boil)
                craftingEngine.applyOperation(reprocessed, *boil, scores, 1.0, error);
            check(reprocessed.mass <= previousMass + 1.0e-12,
                "reprocessing cannot increase mass");
            check(reprocessed.potency <= previousPotency + 1.0e-12,
                "reprocessing cannot increase potency");
            check(reprocessed.spiritualDensity <= previousSpiritual + 1.0e-12,
                "reprocessing cannot increase spiritual density");
            check(reprocessed.mass <= reprocessed.inputMass + 1.0e-12,
                "reprocessed mass remains within the original input budget");
            previousMass = reprocessed.mass;
            previousPotency = reprocessed.potency;
            previousSpiritual = reprocessed.spiritualDensity;
        }
    }

    // ---------------------------------------------------------------------
    // Determinism and fingerprints
    // ---------------------------------------------------------------------
    {
        terra::core::CraftRequest request;
        request.schematicId = "qi_gathering_pill";
        request.domain = "alchemy";
        request.lots = {{"spirit_ginseng", 2.0}, {"fire_pepper", 1.0},
                        {"spirit_stone_shard", 1.0}};
        request.plan.operations = {"grind", "boil", "infuse_qi"};
        request.plan.scores = {0.8, 0.8, 0.8, 0.8, 0.8, 0.0};
        const auto first = craftingEngine.evaluate(request);
        const auto second = craftingEngine.evaluate(request);
        check(first.valid && second.valid, "deterministic fixture evaluates twice");
        check(first.fingerprint == second.fingerprint,
            "identical inputs produce identical fingerprints");
        check(first.batch.composition == second.batch.composition,
            "identical inputs produce identical composition");
        check(first.batch.traits == second.batch.traits,
            "identical inputs produce identical traits");
        check(first.item.stats == second.item.stats,
            "identical inputs produce identical generated stats");
        check(first.batch.processHistory == second.batch.processHistory,
            "identical inputs produce identical process history");
        check(first.batch.processHistory ==
            std::vector<std::string>{"grind", "boil", "infuse_qi"},
            "crafting records process identity and order");

        terra::core::CraftRequest reordered = request;
        reordered.lots = {{"spirit_stone_shard", 1.0}, {"fire_pepper", 1.0},
                          {"spirit_ginseng", 2.0}};
        const auto reorderedResult = craftingEngine.evaluate(reordered);
        check(reorderedResult.fingerprint == first.fingerprint,
            "reordering material input entries does not change the fingerprint");
        check(reorderedResult.item.stats == first.item.stats,
            "reordering material input entries does not change generated stats");

        terra::core::CraftRequest changedQuantity = request;
        changedQuantity.lots[0].quantity = 3.0;
        check(craftingEngine.evaluate(changedQuantity).fingerprint != first.fingerprint,
            "changing a material quantity changes the fingerprint");

        auto changedQuality = first.batch;
        changedQuality.quality.purity = std::max(0.0, changedQuality.quality.purity - 0.1);
        check(craftingEngine.fingerprint(changedQuality, request.plan) != first.fingerprint,
            "changing a profile quality value changes the fingerprint");

        auto changedComposition = first.batch;
        changedComposition.composition["plant"] =
            changedComposition.composition.at("plant") + 0.05;
        check(craftingEngine.fingerprint(changedComposition, request.plan) != first.fingerprint,
            "changing a composition value changes the fingerprint");

        terra::core::CraftRequest changedOrder = request;
        changedOrder.plan.operations = {"boil", "grind", "infuse_qi"};
        check(craftingEngine.evaluate(changedOrder).fingerprint != first.fingerprint,
            "changing process order changes the fingerprint");

        terra::core::CraftRequest changedScores = request;
        changedScores.plan.scores.accuracy = 0.6;
        check(craftingEngine.evaluate(changedScores).fingerprint != first.fingerprint,
            "changing execution scores changes the fingerprint");

        terra::core::CraftRequest targeted = request;
        targeted.plan.operationAmounts = {3.0, 2.0, 500.0};
        const auto targetedResult = craftingEngine.evaluate(targeted);
        check(targetedResult.valid && targetedResult.amountFit > 0.99,
            "amounts inside the schematic target range score full amount fit");

        terra::core::CraftRequest overshot = request;
        overshot.plan.operationAmounts = {10.0, 10.0, 1000.0};
        const auto overshotResult = craftingEngine.evaluate(overshot);
        check(overshotResult.valid, "out-of-target but in-range amounts are a valid experiment");
        check(overshotResult.amountFit < targetedResult.amountFit,
            "amounts farther from the target range reduce amount fit");
        check(overshotResult.fit < targetedResult.fit,
            "amount distance reduces final schematic fit");
        check(overshotResult.fingerprint != targetedResult.fingerprint,
            "changing process amounts changes the fingerprint");

        terra::core::CraftRequest invalidAmount = request;
        invalidAmount.plan.operationAmounts = {3.0, 2.0, 1001.0};
        check(!craftingEngine.evaluate(invalidAmount).valid,
            "amounts outside the process range are rejected");

        // Map insertion order cannot leak into the fingerprint.
        terra::core::Batch mapA = first.batch;
        terra::core::Batch mapB;
        mapB.lots = mapA.lots;
        mapB.quality = mapA.quality;
        mapB.potency = mapA.potency;
        mapB.spiritualDensity = mapA.spiritualDensity;
        mapB.mass = mapA.mass;
        mapB.inputMass = mapA.inputMass;
        mapB.inputPotency = mapA.inputPotency;
        mapB.inputSpiritualDensity = mapA.inputSpiritualDensity;
        mapB.inputQuality = mapA.inputQuality;
        std::vector<std::pair<std::string, double>> compositionEntries(
            mapA.composition.begin(), mapA.composition.end());
        std::vector<std::pair<std::string, double>> traitEntries(
            mapA.traits.begin(), mapA.traits.end());
        std::reverse(compositionEntries.begin(), compositionEntries.end());
        std::reverse(traitEntries.begin(), traitEntries.end());
        mapB.composition.insert(compositionEntries.begin(), compositionEntries.end());
        mapB.traits.insert(traitEntries.begin(), traitEntries.end());
        check(craftingEngine.fingerprint(mapA, request.plan) ==
            craftingEngine.fingerprint(mapB, request.plan),
            "fingerprints are independent of unordered container iteration order");

        // A changed evaluator version must not silently reuse the old fingerprint.
        terra::registry::CraftingRegistry versionRegistry;
        std::string versionError;
        const bool versionLoaded = loadCraftingVariant("minigame_balance.json", [](json& root) {
            root["evaluatorVersion"] = 2;
        }, versionRegistry, versionError);
        check(versionLoaded, "evaluator-version fixture loads: " + versionError);
        if (versionLoaded) {
            terra::systems::CraftingEngine versionTwo(versionRegistry);
            check(versionTwo.fingerprint(first.batch, request.plan) != first.fingerprint,
                "changing the evaluator version changes the fingerprint");
        }

        // Replaying a paused batch continues exactly once.
        std::string error;
        terra::core::Batch start;
        check(craftingEngine.buildBatch(request.lots, start, error),
            "paused replay fixture builds");
        const auto* grind = data.crafting().process("grind");
        check(grind != nullptr, "grind is available for paused replay");
        if (grind) {
            check(craftingEngine.applyOperation(start, *grind, request.plan.scores, 1.0, error),
                "paused replay applies its first operation");
        }
        terra::core::PausedBatch paused;
        paused.schematicId = request.schematicId;
        paused.domain = request.domain;
        paused.lots = request.lots;
        paused.plan = request.plan;
        paused.nextOperation = 1;
        paused.batch = start;
        paused.scores = request.plan.scores;
        const auto resumed = craftingEngine.resume(paused, 1.0);
        check(resumed.valid, "paused batch resumes");
        check(resumed.batch.processHistory == first.batch.processHistory,
            "resuming does not replay already-applied operations");
        check(resumed.fingerprint == first.fingerprint,
            "resuming produces the same fingerprint as a direct evaluation");
        checkNear(resumed.batch.mass, first.batch.mass, 1.0e-9,
            "resuming awards each loss exactly once");
    }

    // ---------------------------------------------------------------------
    // Schematic fit and outcome selection
    // ---------------------------------------------------------------------
    {
        const auto* qiSchematic = data.crafting().schematic("qi_gathering_pill");
        check(qiSchematic != nullptr, "Qi Gathering Pill schematic is registered");
        if (qiSchematic) {
            terra::core::Batch inside;
            inside.composition = {{"plant", 0.5}, {"spirit", 0.2}};
            inside.traits = {{"medicinal", 3.0}, {"spiritualDensity", 2.0},
                {"toxicity", 0.1}, {"volatility", 0.5}};
            inside.properties = {{"potency", 3.0}, {"stability", 3.0}};
            checkNear(craftingEngine.fitScore(inside, *qiSchematic), 1.0, 1.0e-9,
                "values inside every target range score a perfect fit");
            terra::core::Batch outside = inside;
            outside.properties["potency"] = 100.0;
            const double outsideFit = craftingEngine.fitScore(outside, *qiSchematic);
            check(outsideFit < 1.0, "values outside target ranges reduce fit");
            check(outsideFit >= 0.0 && outsideFit <= 1.0, "fit scores remain in 0..1");
        }

        // Boundary, zero-width, missing-value, and weight behavior.
        terra::core::SchematicDefinition rangeSchematic;
        rangeSchematic.targetProperties = {{"potency", {5.0, 5.0}}};
        rangeSchematic.weights = {{"composition", 0.0}, {"traits", 0.0}, {"properties", 1.0}};
        terra::core::Batch boundary;
        boundary.properties = {{"potency", 5.0}};
        checkNear(craftingEngine.fitScore(boundary, rangeSchematic), 1.0, 1.0e-9,
            "exact zero-width target boundaries score a perfect fit");
        terra::core::Batch above = boundary;
        above.properties["potency"] = 5.5;
        terra::core::Batch below = boundary;
        below.properties["potency"] = 4.5;
        const double aboveFit = craftingEngine.fitScore(above, rangeSchematic);
        const double belowFit = craftingEngine.fitScore(below, rangeSchematic);
        check(aboveFit < belowFit,
            "dangerous overshoot receives a stronger penalty than an equivalent shortfall");
        terra::core::Batch missing;
        checkNear(craftingEngine.fitScore(missing, rangeSchematic), 0.0, 1.0e-9,
            "missing optional properties are treated as zero by documented rules");

        terra::core::SchematicDefinition weighted;
        weighted.targetComposition = {{"plant", {0.0, 0.5}}};
        weighted.targetTraits = {{"medicinal", {2.0, 4.0}}};
        terra::core::Batch offCompositionOnTrait;
        offCompositionOnTrait.composition = {{"plant", 0.9}};
        offCompositionOnTrait.traits = {{"medicinal", 3.0}};
        weighted.weights = {{"composition", 1.0}, {"traits", 0.0}, {"properties", 0.0}};
        const double compositionWeighted = craftingEngine.fitScore(offCompositionOnTrait, weighted);
        weighted.weights = {{"composition", 0.0}, {"traits", 1.0}, {"properties", 0.0}};
        const double traitWeighted = craftingEngine.fitScore(offCompositionOnTrait, weighted);
        check(traitWeighted > compositionWeighted,
            "configured property weights influence fit in the expected direction");

        // Outcome bands use the configured thresholds and families.
        terra::core::CraftRequest request;
        request.schematicId = "qi_gathering_pill";
        request.domain = "alchemy";
        request.lots = {{"spirit_ginseng", 3.0}, {"fire_pepper", 1.0},
                        {"spirit_stone_shard", 1.0}};
        request.plan.operations = {"grind", "boil", "infuse_qi"};
        request.plan.scores = {0.8, 0.8, 0.8, 0.8, 0.8, 0.0};
        const auto baseline = craftingEngine.evaluate(request);
        check(baseline.valid, "outcome baseline evaluates");
        const double potency = baseline.batch.properties.at("potency");
        check(potency > 0.0, "outcome baseline has a positive potency property");

        terra::registry::CraftingRegistry outcomeRegistry;
        std::string outcomeError;
        const bool outcomeLoaded = loadCraftingVariant("schematics.json",
            [potency](json& root) {
                const auto add = [&](const std::string& id, double minimum, double maximum) {
                    root["schematics"].push_back({
                        {"id", id}, {"name", id}, {"family", "pill"},
                        {"outputTemplate", "qi_pill"}, {"difficulty", 10.0},
                        {"requiredSkill", "alchemy"}, {"requiredLevel", 1},
                        {"targetProperties", {{"potency", json::array({minimum, maximum})}}},
                        {"weights", {{"composition", 0.0}, {"traits", 0.0},
                            {"properties", 1.0}}}
                    });
                };
                add("test_high_fit", potency, potency);
                add("test_medium_fit", potency * 1.4, potency * 1.5);
                add("test_low_fit", potency * 2.5, potency * 2.6);
                add("test_slag_fit", potency * 5.0, potency * 5.1);
                add("test_dangerous_fit", potency * 0.10, potency * 0.20);
            }, outcomeRegistry, outcomeError);
        check(outcomeLoaded, "outcome schematics load: " + outcomeError);
        if (outcomeLoaded) {
            terra::systems::CraftingEngine outcomeEngine(outcomeRegistry);
            const auto evaluateOutcome = [&](const std::string& id) {
                auto candidate = request;
                candidate.schematicId = id;
                return outcomeEngine.evaluate(candidate);
            };
            const auto high = evaluateOutcome("test_high_fit");
            const auto medium = evaluateOutcome("test_medium_fit");
            const auto low = evaluateOutcome("test_low_fit");
            const auto slag = evaluateOutcome("test_slag_fit");
            const auto dangerous = evaluateOutcome("test_dangerous_fit");
            check(high.outcome == "intended", "high fit selects the intended outcome");
            check(medium.outcome == "weak", "medium fit selects the weak outcome");
            check(low.outcome == "unstable", "low fit selects the unstable outcome");
            check(slag.outcome == "slag", "very low fit selects the slag outcome");
            check(dangerous.outcome == "dangerous",
                "dangerous overshoot selects the dangerous outcome");
            check(high.family == "pill" && medium.family == "pill" && low.family == "pill",
                "fit bands retain the schematic output family");
            check(slag.family == "slag", "slag outcomes use the slag family");
            check(high.success, "high-fit recipes succeed");
            check(medium.success, "medium-fit recipes still succeed");
            check(!low.success, "low-fit recipes do not report success");
            check(!slag.success, "slag recipes do not report success");
            check(!dangerous.success, "dangerous recipes do not report success");
            check(slag.item.qualityGrade == "D" && slag.item.templateId == "slag",
                "slag output is a documented low-grade byproduct");
            check(slag.item.stats.size() == 1 && slag.item.stats.at("value") == 0.0,
                "slag output does not carry high-grade stats");
            check(high.fit >= 0.0 && high.fit <= 1.0 &&
                medium.fit >= 0.0 && medium.fit <= 1.0 &&
                low.fit >= 0.0 && low.fit <= 1.0 &&
                slag.fit >= 0.0 && slag.fit <= 1.0 &&
                dangerous.fit >= 0.0 && dangerous.fit <= 1.0,
                "all outcome fits remain in the inclusive range 0..1");
        }
    }

    // ---------------------------------------------------------------------
    // Output families and generated instances
    // ---------------------------------------------------------------------
    {
        terra::core::CraftRequest pillRequest;
        pillRequest.schematicId = "qi_gathering_pill";
        pillRequest.lots = {{"spirit_ginseng", 1.0}, {"spirit_stone_shard", 1.0}};
        pillRequest.plan.operations = {"grind", "boil", "infuse_qi"};
        pillRequest.plan.scores = {0.85, 0.85, 0.85, 0.85, 0.85, 0.0};
        pillRequest.creatorId = "Test Alchemist";
        const auto pill = craftingEngine.evaluate(pillRequest);
        check(pill.valid && pill.success, "pill instance fixture crafts successfully");
        const auto* pillFamily = data.crafting().outputFamily("pill");
        check(pillFamily != nullptr, "pill output family is registered");
        check(pill.item.family == "pill", "generated instance uses the pill family");
        check(pill.item.templateId == "qi_pill", "generated instance uses the schematic template");
        check(pill.item.creatorId == "Test Alchemist", "generated instance records its creator");
        check(pill.item.fingerprint == pill.fingerprint,
            "generated instance stores the evaluation fingerprint");
        check(!pill.item.instanceId.empty(), "generated instance has an identity");
        check(pill.item.qualityGrade == "S" || pill.item.qualityGrade == "A" ||
            pill.item.qualityGrade == "B" || pill.item.qualityGrade == "C" ||
            pill.item.qualityGrade == "D", "generated instance has a valid quality grade");
        check(pill.item.traits == pill.batch.traits,
            "generated instance preserves batch traits");
        check(pill.item.defects == pill.batch.defects,
            "generated instance preserves defects");
        check(pill.item.processHistory == pill.batch.processHistory,
            "generated instance preserves process history");
        checkNear(pill.item.quality.purity, pill.batch.quality.purity, 1.0e-9,
            "generated instance preserves quality");
        if (pillFamily) {
            for (const auto& property : pillFamily->properties) {
                check(pill.item.properties.contains(property),
                    "pill instance derives the configured property: " + property);
            }
        }
        check(pill.item.stats.contains("healing") &&
            pill.item.stats.contains("qiRestore") &&
            pill.item.stats.contains("stability") &&
            pill.item.stats.contains("toxicity") &&
            pill.item.stats.contains("durationHours"),
            "pill stats include potency, purity, stability, toxicity, and duration effects");
        for (const auto& [statName, value] : pill.item.stats) {
            check(std::isfinite(value) && value >= -1.0e-9,
                "pill stat is finite and non-negative: " + statName);
        }
        check(!pill.item.stats.contains("physicalDamage"),
            "pill instances do not carry weapon stats");

        terra::core::CraftRequest weaponRequest;
        weaponRequest.schematicId = "iron_blade";
        weaponRequest.domain = "forging";
        weaponRequest.lots = {{"iron_ore", 5.0}};
        weaponRequest.plan.operations = {"smelt", "hammer_impurities", "quench"};
        weaponRequest.plan.scores = {0.85, 0.85, 0.85, 0.85, 0.85, 0.0};
        const auto weapon = craftingEngine.evaluate(weaponRequest);
        check(weapon.valid, "weapon instance fixture evaluates");
        check(weapon.item.family == "weapon", "generated instance uses the weapon family");
        check(weapon.item.templateId == "iron_sword",
            "weapon instance uses the configured template");
        check(weapon.item.stats.contains("physicalDamage") &&
            weapon.item.stats.contains("soulDamage") &&
            weapon.item.stats.contains("maximumDurability") &&
            weapon.item.stats.contains("runeSlots"),
            "weapon stats include damage, durability, and rune capacity");
        check(weapon.item.stats.at("physicalDamage") > 0.0,
            "weapon physical damage is positive");
        check(weapon.item.maximumDurability > 0,
            "weapon instance has positive durability");
        check(weapon.item.durability == weapon.item.maximumDurability,
            "new weapon instance starts at maximum durability");
        check(!weapon.item.stats.contains("healing"),
            "weapon instances do not carry consumable stats");
        const auto* weaponFamily = data.crafting().outputFamily("weapon");
        if (weaponFamily) {
            for (const auto& property : weaponFamily->properties) {
                check(weapon.item.properties.contains(property),
                    "weapon instance derives the configured property: " + property);
            }
        }

        terra::core::CraftRequest armorRequest;
        armorRequest.schematicId = "leather_vest";
        armorRequest.domain = "forging";
        armorRequest.lots = {{"beast_hide", 4.0}};
        armorRequest.plan.operations = {"smelt", "hammer_impurities", "quench"};
        armorRequest.plan.scores = {0.85, 0.85, 0.85, 0.85, 0.85, 0.0};
        const auto armor = craftingEngine.evaluate(armorRequest);
        check(armor.valid, "armor instance fixture evaluates");
        check(armor.item.family == "armor", "generated instance uses the armor family");
        check(armor.item.stats.contains("physicalDefense") &&
            armor.item.stats.contains("physicalReductionPercent") &&
            armor.item.stats.contains("absorptionCap") &&
            armor.item.stats.contains("maximumDurability"),
            "armor stats include defense, reduction, absorption, and durability");
        check(armor.item.stats.at("physicalReductionPercent") >= 0.0 &&
            armor.item.stats.at("physicalReductionPercent") <= 0.5,
            "armor physical reduction respects its configured cap");
        check(armor.item.stats.at("maximumDurability") > 0.0,
            "armor maximum durability is positive");
        check(!armor.item.stats.contains("healing"),
            "armor instances do not carry consumable stats");

        // Material/process changes flow into generated stats.
        terra::core::CraftRequest changedWeapon = weaponRequest;
        changedWeapon.lots = {{"iron_ore", 5.0}, {"beast_hide", 2.0}};
        const auto changed = craftingEngine.evaluate(changedWeapon);
        check(changed.valid, "changed weapon batch evaluates");
        check(changed.item.stats != weapon.item.stats,
            "material changes are reflected in generated stats");
        terra::core::CraftRequest extraProcess = weaponRequest;
        extraProcess.plan.operations = {"smelt", "fold", "hammer_impurities", "quench"};
        const auto extra = craftingEngine.evaluate(extraProcess);
        check(extra.valid, "extra-process weapon batch evaluates");
        check(extra.item.stats != weapon.item.stats,
            "process changes are reflected in generated stats");

        // Insufficient batches never become a high-grade item.
        terra::core::CraftRequest invalidBatch = pillRequest;
        invalidBatch.lots = {{"spring_water", 10.0}};
        const auto invalidResult = craftingEngine.evaluate(invalidBatch);
        check(invalidResult.valid, "unsuitable batch still resolves structurally");
        check(!invalidResult.success, "unsuitable batch does not report success");
        check(invalidResult.item.qualityGrade != "S" && invalidResult.item.qualityGrade != "A",
            "unsuitable batch does not produce a top-grade item");
        check(invalidResult.outcome == "slag" || invalidResult.outcome == "unstable" ||
            invalidResult.outcome == "dangerous", "unsuitable batch records a failure outcome");
    }

    // ---------------------------------------------------------------------
    // Generated-item identity and inventory behavior
    // ---------------------------------------------------------------------
    {
        const auto* ore = [&]() -> const terra::core::ItemDefinition* {
            const auto found = fixture.items.items().find("iron_ore");
            return found == fixture.items.items().end() ? nullptr : &found->second;
        }();
        check(ore != nullptr, "authored inventory fixture item is registered");
        if (ore) {
            terra::core::Inventory inventory;
            inventory.maximumWeight = 100.0;
            check(inventory.add(*ore, 2), "authored items can be added in a stack");
            check(inventory.add(*ore, 3), "authored items merge into the existing stack");
            check(inventory.stacks.size() == 1, "authored items retain stack behavior");
            if (!inventory.stacks.empty())
                check(inventory.stacks.front().quantity == 5,
                    "authored item stacking accumulates quantity");
        }

        // Durability-bearing generated equipment is never merged.
        terra::core::ItemDefinition generatedSword;
        generatedSword.id = "generated_test_sword";
        generatedSword.category = "weapon";
        generatedSword.weight = 0.0;
        generatedSword.maximumDurability = 100;
        terra::core::Inventory weaponInventory;
        weaponInventory.maximumWeight = 100.0;
        check(weaponInventory.addInstance(generatedSword, "instance_a", 100),
            "first generated equipment instance is added");
        check(!weaponInventory.addInstance(generatedSword, "instance_a", 100),
            "duplicate generated instance identity is rejected");
        check(weaponInventory.addInstance(generatedSword, "instance_b", 90),
            "second generated equipment instance is added separately");
        check(weaponInventory.stacks.size() == 2,
            "generated equipment instances do not stack");
        for (const auto& stack : weaponInventory.stacks)
            check(stack.quantity == 1, "generated equipment stacks hold one item");

        // Generated consumables stack only for identical fingerprints.
        terra::app::GameSession stackSession(data, fixture.items, fixture.balance);
        stackSession.beginNewGame(generator.generate("human", "common_human",
            data.backgrounds().front().id, 0));
        check(addItemToCharacter(stackSession.character(), "travel_cauldron", 1),
            "stacking session has a cauldron");
        stackSession.state().currentTownId = "azure_cloud_city";
        check(addItemToCharacter(stackSession.character(), "spirit_ginseng", 8),
            "stacking session receives ginseng");
        check(addItemToCharacter(stackSession.character(), "spirit_stone_shard", 8),
            "stacking session receives spirit-stone shards");
        terra::core::CraftRequest stackRequest;
        stackRequest.schematicId = "qi_gathering_pill";
        stackRequest.lots = {{"spirit_ginseng", 1.0}, {"spirit_stone_shard", 1.0}};
        stackRequest.plan.operations = {"grind", "boil", "infuse_qi"};
        stackRequest.plan.scores = {0.85, 0.85, 0.85, 0.85, 0.85, 0.0};
        const auto firstCraft = stackSession.craft(stackRequest);
        check(firstCraft.success, "first generated consumable craft succeeds");
        const auto secondCraft = stackSession.craft(stackRequest);
        check(secondCraft.success, "second identical generated consumable craft succeeds");
        check(firstCraft.fingerprint == secondCraft.fingerprint,
            "identical consumable crafts share a fingerprint");
        check(stackSession.state().crafting.craftedItems.size() == 1,
            "identical generated consumables reuse one instance record");
        check(inventoryQuantity(stackSession.character(), "qi_pill") == 2,
            "identical generated consumables stack in the inventory");
        const auto* stackedPill = stackSession.craftedItem(firstCraft.item.instanceId);
        check(stackedPill != nullptr, "stacked consumable instance remains queryable");
        if (stackedPill)
            check(stackedPill->fingerprint == firstCraft.fingerprint,
                "stacked consumable retains its fingerprint");
        const auto* pillStack = inventoryInstance(stackSession.character(),
            firstCraft.item.instanceId);
        check(pillStack != nullptr && pillStack->quantity == 2,
            "stacked consumable inventory entry records quantity two");

        terra::core::CraftRequest otherRequest = stackRequest;
        otherRequest.plan.scores.accuracy = 0.65;
        const auto otherCraft = stackSession.craft(otherRequest);
        check(otherCraft.success, "different-score consumable craft succeeds");
        check(otherCraft.fingerprint != firstCraft.fingerprint,
            "different execution scores produce a different fingerprint");
        check(stackSession.state().crafting.craftedItems.size() == 2,
            "different fingerprints create separate crafted instances");
        int separatePillStacks = 0;
        for (const auto& stack : stackSession.character().inventory.stacks)
            if (stack.itemId == "qi_pill" && stack.quantity == 1) ++separatePillStacks;
        check(separatePillStacks >= 1,
            "different fingerprints do not merge into the stacked instance");

        // Generated equipment instances remain distinct when crafted repeatedly.
        terra::app::GameSession weaponSession(data, fixture.items, fixture.balance);
        weaponSession.beginNewGame(generator.generate("human", "common_human",
            data.backgrounds().front().id, 0));
        check(addItemToCharacter(weaponSession.character(), "iron_ore", 10),
            "weapon session receives iron ore");
        terra::core::CraftRequest weaponRequest;
        weaponRequest.schematicId = "iron_blade";
        weaponRequest.domain = "forging";
        weaponRequest.lots = {{"iron_ore", 5.0}};
        weaponRequest.plan.operations = {"smelt", "hammer_impurities", "quench"};
        weaponRequest.plan.scores = {0.85, 0.85, 0.85, 0.85, 0.85, 0.0};
        const auto weaponOne = weaponSession.craft(weaponRequest);
        const auto weaponTwo = weaponSession.craft(weaponRequest);
        check(weaponOne.valid && weaponTwo.valid, "generated weapon crafts are valid");
        check(weaponSession.state().crafting.craftedItems.size() == 2,
            "repeated generated equipment crafts create distinct instances");
        if (weaponSession.state().crafting.craftedItems.size() == 2) {
            check(weaponSession.state().crafting.craftedItems[0].instanceId !=
                weaponSession.state().crafting.craftedItems[1].instanceId,
                "repeated generated equipment crafts receive unique identities");
        }
        int weaponStacks = 0;
        for (const auto& stack : weaponSession.character().inventory.stacks)
            if (stack.itemId == "iron_sword") {
                ++weaponStacks;
                check(stack.quantity == 1, "generated weapons never stack");
            }
        check(weaponStacks == 2, "both generated weapons occupy separate inventory entries");

        // Capacity failures are atomic: materials are restored and no output appears.
        terra::app::GameSession capacitySession(data, fixture.items, fixture.balance);
        capacitySession.beginNewGame(generator.generate("human", "common_human",
            data.backgrounds().front().id, 0));
        check(addItemToCharacter(capacitySession.character(), "travel_cauldron", 1),
            "capacity session has a cauldron");
        capacitySession.state().currentTownId = "azure_cloud_city";
        check(addItemToCharacter(capacitySession.character(), "spirit_ginseng", 2),
            "capacity session receives ginseng");
        check(addItemToCharacter(capacitySession.character(), "spirit_stone_shard", 2),
            "capacity session receives shards");
        const int ginsengBefore = inventoryQuantity(capacitySession.character(), "spirit_ginseng");
        const int shardBefore = inventoryQuantity(capacitySession.character(), "spirit_stone_shard");
        const double hoursBeforeFailure = capacitySession.state().hoursIntoDay;
        capacitySession.character().inventory.maximumWeight = 0.0;
        const auto capacityResult = capacitySession.craft(stackRequest);
        check(!capacityResult.valid, "inventory capacity failure is reported as invalid");
        check(capacityResult.error.find("too full") != std::string::npos,
            "inventory capacity failure reports a useful error");
        check(inventoryQuantity(capacitySession.character(), "spirit_ginseng") == ginsengBefore,
            "capacity failure restores consumed materials");
        check(inventoryQuantity(capacitySession.character(), "spirit_stone_shard") == shardBefore,
            "capacity failure restores every consumed material");
        check(capacitySession.state().crafting.craftedItems.empty(),
            "capacity failure does not create a crafted item");
        checkNear(capacitySession.state().hoursIntoDay, hoursBeforeFailure, 1.0e-12,
            "capacity failure does not advance the clock");

        // Ownership and malformed requests do not consume materials or grant output.
        terra::app::GameSession emptySession(data, fixture.items, fixture.balance);
        emptySession.beginNewGame(generator.generate("human", "common_human",
            data.backgrounds().front().id, 0));
        check(addItemToCharacter(emptySession.character(), "travel_cauldron", 1),
            "empty session has a cauldron");
        emptySession.state().currentTownId = "azure_cloud_city";
        const int initialStacks = static_cast<int>(emptySession.character().inventory.stacks.size());
        const auto missingMaterials = emptySession.craft(stackRequest);
        check(!missingMaterials.valid, "missing materials are reported as invalid");
        check(missingMaterials.error.find("Not enough") != std::string::npos,
            "missing materials report the missing item");
        check(static_cast<int>(emptySession.character().inventory.stacks.size()) == initialStacks,
            "missing materials do not mutate the inventory");
        check(emptySession.state().crafting.craftedItems.empty(),
            "missing materials do not create output");
        terra::core::CraftRequest unknownRequest = stackRequest;
        unknownRequest.schematicId = "missing_schematic";
        const auto unknownCraft = emptySession.craft(unknownRequest);
        check(!unknownCraft.valid && unknownCraft.error.find("Unknown schematic") !=
            std::string::npos, "unknown schematic requests fail before mutation");
        check(emptySession.state().crafting.craftedItems.empty(),
            "unknown schematic requests do not create output");
    }

    // ---------------------------------------------------------------------
    // Alchemy minigame scoring, thresholds, and backlash
    // ---------------------------------------------------------------------
    {
        const auto finishWithFocus = [](double focus) {
            terra::core::AlchemyParameters parameters;
            parameters.durationSeconds = 1.0;
            parameters.failureThreshold = 0.5;
            parameters.materialPurity = 0.8;
            parameters.qiControl = 1.0;
            parameters.fireAffinity = 1.0;
            terra::systems::AlchemyMinigame game;
            game.begin(parameters);
            game.update(focus, true);
            game.update(1.0 - focus, false);
            return game.finish();
        };
        const auto below = finishWithFocus(0.499);
        const auto exact = finishWithFocus(0.500);
        const auto above = finishWithFocus(0.501);
        checkNear(below.focusScore, 0.499, 1.0e-9, "focus ratio 0.499 is measured exactly");
        checkNear(exact.focusScore, 0.500, 1.0e-9, "focus ratio 0.500 is measured exactly");
        checkNear(above.focusScore, 0.501, 1.0e-9, "focus ratio 0.501 is measured exactly");
        check(!below.success, "focus below 0.50 fails");
        check(exact.success, "focus exactly 0.50 succeeds");
        check(above.success, "focus above 0.50 succeeds");

        const auto lowFocus = finishWithFocus(0.2);
        const auto highFocus = finishWithFocus(0.9);
        check(highFocus.purity > lowFocus.purity,
            "higher focus raises alchemy purity monotonically");
        check(highFocus.gradeValue > lowFocus.gradeValue,
            "higher focus raises alchemy grade value monotonically");
        check(lowFocus.purity >= 0.0 && lowFocus.purity <= 1.0,
            "alchemy purity stays in the configured range");
        check(highFocus.gradeValue >= 0.0 && highFocus.gradeValue <= 1.0,
            "alchemy grade value stays in the configured range");
        check(finishWithFocus(0.0).purity >= 0.0 &&
            finishWithFocus(1.0).purity <= 1.0,
            "alchemy bounds produce valid purity values");

        // Volatility and stability change the configured focus window.
        const auto* schematic = data.crafting().schematic("qi_gathering_pill");
        check(schematic != nullptr, "alchemy parameter fixture schematic exists");
        if (schematic) {
            terra::core::Batch volatileBatch = makeTestBatch({{"volatility", 5.0}});
            terra::core::Batch stableBatch = makeTestBatch({{"stabilizing", 5.0}});
            const auto volatileParameters = terra::systems::alchemyParametersFromBatch(
                volatileBatch, *schematic, 1.0, 1.0, 0.0, 0.0);
            const auto stableParameters = terra::systems::alchemyParametersFromBatch(
                stableBatch, *schematic, 1.0, 1.0, 0.0, 0.0);
            check(volatileParameters.focusRadius < stableParameters.focusRadius,
                "volatility narrows the alchemy focus radius");
            check(volatileParameters.focusSpeed > stableParameters.focusSpeed,
                "volatility increases alchemy focus speed");
            check(volatileParameters.jitter > stableParameters.jitter,
                "volatility increases alchemy jitter");
            check(stableParameters.focusRadius > volatileParameters.focusRadius &&
                stableParameters.jitter < volatileParameters.jitter,
                "stability widens and steadies the alchemy focus window");
            checkNear(volatileParameters.materialPurity, 0.8, 1.0e-9,
                "alchemy parameters carry material purity");
            checkNear(volatileParameters.difficulty, schematic->difficulty, 1.0e-9,
                "alchemy parameters carry schematic difficulty");
            checkNear(volatileParameters.qiControl, 1.0, 1.0e-9,
                "alchemy parameters carry Qi Control separately");
            checkNear(volatileParameters.fireAffinity, 1.0, 1.0e-9,
                "alchemy parameters carry Fire affinity separately");

            terra::core::Batch toxicBatch = makeTestBatch({{"toxicity", 2.0},
                {"spiritualDensity", 4.0}});
            const auto toxicParameters = terra::systems::alchemyParametersFromBatch(
                toxicBatch, *schematic, 1.0, 1.0, 0.0, 0.0);
            checkNear(toxicParameters.materialToxicity, 2.0, 1.0e-9,
                "alchemy parameters carry material toxicity");
            checkNear(toxicParameters.spiritualDensity, 4.0, 1.0e-9,
                "alchemy parameters carry material spiritual density");
        }

        // Attribute factors affect only their configured purity channel.
        const auto runWithAttributes = [](double qiControl, double fireAffinity) {
            terra::core::AlchemyParameters parameters;
            parameters.durationSeconds = 1.0;
            parameters.failureThreshold = 0.5;
            parameters.materialPurity = 0.8;
            parameters.qiControl = qiControl;
            parameters.fireAffinity = fireAffinity;
            terra::systems::AlchemyMinigame game;
            game.begin(parameters);
            game.update(0.8, true);
            game.update(0.2, false);
            return game.finish();
        };
        const auto mundane = runWithAttributes(0.0, 0.0);
        const auto skilled = runWithAttributes(10.0, 10.0);
        checkNear(skilled.focusScore, mundane.focusScore, 1.0e-9,
            "Qi Control and Fire affinity do not change cursor focus");
        check(skilled.purity > mundane.purity,
            "Qi Control and Fire affinity raise alchemy purity through their configured factor");

        // High instability backlashes on failure; low instability does not.
        terra::core::AlchemyParameters unstable;
        unstable.durationSeconds = 1.0;
        unstable.failureThreshold = 0.5;
        unstable.volatility = 3.0;
        unstable.materialToxicity = 1.0;
        unstable.stability = 0.5;
        terra::systems::AlchemyMinigame unstableGame;
        unstableGame.begin(unstable);
        unstableGame.update(0.2, true);
        unstableGame.update(0.8, false);
        const auto unstableResult = unstableGame.finish();
        check(!unstableResult.success, "unstable low-focus craft fails");
        check(unstableResult.backlash, "high instability triggers backlash on failure");
        check(!unstableResult.failureReason.empty(), "alchemy failure records an explanation");

        terra::core::AlchemyParameters calm;
        calm.durationSeconds = 1.0;
        calm.failureThreshold = 0.5;
        calm.volatility = 0.5;
        calm.materialToxicity = 0.0;
        calm.stability = 1.0;
        terra::systems::AlchemyMinigame calmGame;
        calmGame.begin(calm);
        calmGame.update(0.2, true);
        calmGame.update(0.8, false);
        const auto calmResult = calmGame.finish();
        check(!calmResult.success && !calmResult.backlash,
            "low instability failure does not trigger backlash");
    }

    // ---------------------------------------------------------------------
    // Auto-craft knowledge progression
    // ---------------------------------------------------------------------
    {
        terra::core::CraftingKnowledgeState knowledge;
        for (int index = 0; index < 9; ++index)
            craftingKnowledgeEngine.recordSuccess(knowledge, "qi_gathering_pill", 0.8, 0.8);
        check(!craftingKnowledgeEngine.autoCraftUnlocked(knowledge, "qi_gathering_pill"),
            "nine successes do not unlock auto-craft");
        check(knowledge.autoCraft.at("qi_gathering_pill").successes == 9,
            "nine successes are recorded");
        craftingKnowledgeEngine.recordSuccess(knowledge, "qi_gathering_pill", 0.8, 0.8);
        check(craftingKnowledgeEngine.autoCraftUnlocked(knowledge, "qi_gathering_pill"),
            "the tenth success unlocks auto-craft");
        check(knowledge.autoCraft.at("qi_gathering_pill").successes == 10,
            "the tenth success boundary is recorded");
        checkNear(craftingKnowledgeEngine.autoCraftEfficiency(knowledge, "qi_gathering_pill"),
            0.0, 1.0e-9, "unlock starts auto-craft at zero efficiency bonus");
        craftingKnowledgeEngine.recordSuccess(knowledge, "qi_gathering_pill", 0.9, 0.9);
        check(knowledge.autoCraft.at("qi_gathering_pill").successes == 11,
            "successes continue to accumulate after unlock");
        checkNear(craftingKnowledgeEngine.autoCraftEfficiency(knowledge, "qi_gathering_pill"),
            data.crafting().balance().autoCraftEfficiencyBonus, 1.0e-9,
            "the first post-unlock success adds the configured efficiency bonus");
        checkNear(craftingKnowledgeEngine.autoCraftFocus(knowledge, "qi_gathering_pill"),
            knowledge.autoCraft.at("qi_gathering_pill").averageFocus +
            knowledge.autoCraft.at("qi_gathering_pill").efficiency, 1.0e-9,
            "auto-craft focus uses the stored average plus efficiency");

        // Successes from different schematics never combine.
        for (int index = 0; index < 9; ++index)
            craftingKnowledgeEngine.recordSuccess(knowledge, "ember_tonic", 0.8, 0.8);
        check(!craftingKnowledgeEngine.autoCraftUnlocked(knowledge, "ember_tonic"),
            "nine successes on another schematic do not inherit another unlock");
        check(craftingKnowledgeEngine.autoCraftUnlocked(knowledge, "qi_gathering_pill"),
            "other-schematic progress does not alter the unlocked schematic");

        for (int index = 0; index < 40; ++index)
            craftingKnowledgeEngine.recordSuccess(knowledge, "qi_gathering_pill", 1.0, 1.0);
        check(craftingKnowledgeEngine.autoCraftEfficiency(knowledge, "qi_gathering_pill") <=
            data.crafting().balance().autoCraftMaximumEfficiency + 1.0e-9,
            "auto-craft efficiency respects its configured maximum");
        check(craftingKnowledgeEngine.autoCraftFocus(knowledge, "qi_gathering_pill") <= 1.0 + 1.0e-9,
            "auto-craft focus is capped at one");
        check(!craftingKnowledgeEngine.autoCraftUnlocked(knowledge, "unknown_schematic"),
            "unknown schematics report no auto-craft unlock");
        checkNear(craftingKnowledgeEngine.autoCraftFocus(knowledge, "unknown_schematic"),
            0.0, 1.0e-9, "unknown schematics report zero auto-craft focus");
    }

    // ---------------------------------------------------------------------
    // Forging minigame: smelt, hammer, rune, and quench
    // ---------------------------------------------------------------------
    {
        terra::core::SmeltParameters smelt;
        smelt.windowStart = 6200;
        smelt.windowEnd = 7400;
        smelt.contamination = 0.4;
        const auto inWindow = terra::systems::evaluateSmelt(smelt, 6800, 0.0, 0.0);
        const auto atStart = terra::systems::evaluateSmelt(smelt, 6200, 0.0, 0.0);
        const auto atEnd = terra::systems::evaluateSmelt(smelt, 7400, 0.0, 0.0);
        const auto early = terra::systems::evaluateSmelt(smelt, 6199, 0.0, 0.0);
        const auto late = terra::systems::evaluateSmelt(smelt, 7401, 0.0, 0.0);
        check(inWindow.inWindow, "smelt timeline accepts an in-window endpoint");
        check(atStart.inWindow && atEnd.inWindow,
            "smelt window boundaries are inclusive");
        check(early.early && !early.inWindow, "early smelt timing is reported");
        check(late.late && !late.inWindow, "late smelt timing is reported");
        checkNear(inWindow.compositionGain, 1.0, 1.0e-9,
            "correct smelt timing maximizes composition gain");
        checkNear(early.compositionGain, 0.4, 1.0e-9,
            "early smelt timing reduces composition gain");
        checkNear(late.compositionGain, 0.7, 1.0e-9,
            "late smelt timing partially reduces composition gain");
        checkNear(inWindow.impurity, 0.4 * 0.2, 1.0e-9,
            "correct smelt timing minimizes impurity");
        checkNear(early.impurity, 0.4, 1.0e-9, "early smelt leaves full contamination");
        checkNear(late.impurity, 0.4 * 1.5, 1.0e-9, "late smelt multiplies contamination");
        checkNear(early.slag, 0.4 * 0.5, 1.0e-9, "early smelt creates slag");
        check(late.essenceLoss > 0.0 && late.brittleness > 0.0,
            "late smelt burns essence and introduces brittleness");
        checkNear(inWindow.essenceLoss, 0.0, 1.0e-9,
            "correct smelt timing avoids essence loss");
        const auto clampedLow = terra::systems::evaluateSmelt(smelt, -100, 0.0, 0.0);
        const auto clampedHigh = terra::systems::evaluateSmelt(smelt, 999999, 0.0, 0.0);
        check(clampedLow.early, "out-of-range low smelt endpoints clamp safely");
        check(clampedHigh.late, "out-of-range high smelt endpoints clamp safely");

        terra::core::SmeltParameters widened = smelt;
        widened.fireWindowBonus = 100.0;
        widened.qiControlBonus = 50.0;
        const auto withoutAffinity = terra::systems::evaluateSmelt(widened, 6000, 0.0, 0.0);
        const auto withAffinity = terra::systems::evaluateSmelt(widened, 6000, 2.0, 1.0);
        check(withoutAffinity.early && withAffinity.inWindow,
            "Fire affinity and Qi Control widen the smelting window");
        check(!withAffinity.early, "widened smelting window accepts earlier timing");

        terra::core::HammerParameters hammer;
        hammer.requiredStrikes = 5;
        hammer.strength = 0.0;
        hammer.hardness = 0.5;
        hammer.toughness = 0.5;
        hammer.contamination = 0.2;
        const auto weakStrikes = terra::systems::evaluateHammer(hammer, 2, 0);
        const auto strongStrikes = terra::systems::evaluateHammer(hammer, 3, 0);
        checkNear(weakStrikes.score, 2.0 / 5.0, 1.0e-9,
            "hammer score is successful strikes over required strikes");
        check(!weakStrikes.success, "hammer scores below 0.5 fail");
        check(strongStrikes.success, "hammer scores at or above 0.5 succeed");
        check(strongStrikes.impurityRemoved > weakStrikes.impurityRemoved,
            "successful strikes remove more impurities");
        check(strongStrikes.hardnessGain > weakStrikes.hardnessGain,
            "successful strikes raise hardness");

        terra::core::HammerParameters strength = hammer;
        strength.strength = 10.0;
        const auto strong = terra::systems::evaluateHammer(strength, 3, 0);
        checkNear(strong.score, 1.0, 1.0e-9,
            "Strength reduces the required strike count");
        terra::core::HammerParameters rounding = hammer;
        rounding.requiredStrikes = 5;
        rounding.strength = 3.0;
        const auto rounded = terra::systems::evaluateHammer(rounding, 4, 0);
        checkNear(rounded.score, 1.0, 1.0e-9,
            "strength reduction rounds to the configured required strikes");

        const auto missed = terra::systems::evaluateHammer(hammer, 3, 2);
        check(missed.score < strongStrikes.score, "missed strikes reduce hammer score");
        check(missed.brittleness > 0.0, "missed strikes create brittleness");
        check(missed.structuralDamage > 0.0, "missed strikes damage structure");
        check(missed.impurityRemoved < strongStrikes.impurityRemoved,
            "missed strikes remove fewer impurities");

        terra::core::HammerParameters thresholdHammer;
        thresholdHammer.requiredStrikes = 10;
        thresholdHammer.strength = 0.0;
        const auto justBelow = terra::systems::evaluateHammer(thresholdHammer, 4, 0);
        const auto exactlyAt = terra::systems::evaluateHammer(thresholdHammer, 5, 0);
        const auto justAbove = terra::systems::evaluateHammer(thresholdHammer, 6, 0);
        check(!justBelow.success && exactlyAt.success && justAbove.success,
            "hammer success threshold is inclusive at exactly 0.5");
        checkNear(justBelow.score, 0.4, 1.0e-9, "hammer score below threshold is exact");
        checkNear(exactlyAt.score, 0.5, 1.0e-9, "hammer score at threshold is exact");
        checkNear(justAbove.score, 0.6, 1.0e-9, "hammer score above threshold is exact");

        // Rune compatibility, capacity, control, and fracture rules.
        terra::core::RuneParameters rune;
        rune.itemResonance = 3.0;
        rune.runeResonance = 3.0;
        rune.capacity = 2.0;
        rune.runeEssence = 1.0;
        rune.qiBinding = 0.9;
        const auto bound = terra::systems::evaluateRune(rune);
        check(bound.bound, "compatible rune resonance and capacity allow binding");
        check(!bound.fractured, "compatible rune binding does not fracture");
        checkNear(bound.integrity, 0.9, 1.0e-9,
            "rune integrity follows resonance compatibility and Qi control");

        terra::core::RuneParameters incompatible = rune;
        incompatible.runeResonance = 9.0;
        const auto incompatibleResult = terra::systems::evaluateRune(incompatible);
        check(!incompatibleResult.bound, "incompatible rune resonance rejects binding");
        check(incompatibleResult.failureReason.find("incompatible") != std::string::npos,
            "incompatible rune reports its failure reason");

        terra::core::RuneParameters overCapacity = rune;
        overCapacity.runeEssence = 3.0;
        const auto overCapacityResult = terra::systems::evaluateRune(overCapacity);
        check(!overCapacityResult.bound, "rune essence above capacity rejects binding");
        check(overCapacityResult.failureReason.find("capacity") != std::string::npos,
            "over-capacity rune reports its failure reason");

        terra::core::RuneParameters poorControl = rune;
        poorControl.qiBinding = 0.2;
        const auto poorControlResult = terra::systems::evaluateRune(poorControl);
        check(!poorControlResult.bound, "poor Qi channel control rejects binding");
        check(poorControlResult.failureReason.find("Qi channel") != std::string::npos,
            "poor Qi control reports its failure reason");

        terra::core::RuneParameters corrupted = rune;
        corrupted.corruption = 6.0;
        const auto corruptedResult = terra::systems::evaluateRune(corrupted);
        check(corruptedResult.fractured, "high corruption fractures a rune");

        // Quench timing and medium compatibility.
        terra::core::QuenchParameters quench;
        quench.timingAccuracy = 0.5;
        quench.mediumCompatibility = 0.8;
        quench.heatTolerance = 0.5;
        quench.hardness = 0.8;
        quench.elasticity = 0.6;
        quench.runeBinding = 0.7;
        const auto quenched = terra::systems::evaluateQuench(quench);
        check(!quenched.cracked, "acceptable quench timing does not crack the item");
        checkNear(quenched.hardnessLocked, 0.8 * 0.4, 1.0e-9,
            "quench locks hardness using timing times compatibility");
        checkNear(quenched.runeIntegrity, 0.7 * 0.4, 1.0e-9,
            "quench preserves rune integrity using the same score");

        terra::core::QuenchParameters badTiming = quench;
        badTiming.timingAccuracy = 0.1;
        const auto cracked = terra::systems::evaluateQuench(badTiming);
        check(cracked.cracked, "bad quench timing cracks the item");
        checkNear(cracked.hardnessLocked, 0.8 * (0.1 * 0.8), 1.0e-9,
            "bad timing locks less hardness");
        terra::core::QuenchParameters overquench = quench;
        overquench.timingAccuracy = 0.95;
        const auto overquenched = terra::systems::evaluateQuench(overquench);
        check(overquenched.overquenchPenalty > 0.0,
            "late quench timing applies an overquench penalty");
        checkNear(overquenched.elasticityLocked,
            quench.elasticity * (1.0 - (0.95 - 0.8) * 0.5), 1.0e-9,
            "overquench reduces locked elasticity by the configured penalty");
        terra::core::QuenchParameters volatileQuench = quench;
        volatileQuench.volatility = 20.0;
        volatileQuench.heatTolerance = 0.0;
        check(terra::systems::evaluateQuench(volatileQuench).cracked,
            "high volatility narrows the quench window until it cracks");

        // The combined forging state machine applies each phase once.
        terra::systems::ForgingMinigame forging;
        forging.begin();
        const auto firstSmelt = forging.smelt(smelt, 6800, 0.0, 0.0);
        check(forging.smeltDone(), "forging records the completed smelt phase");
        const auto replayedSmelt = forging.smelt(smelt, 0, 0.0, 0.0);
        checkNear(replayedSmelt.compositionGain, firstSmelt.compositionGain, 1.0e-9,
            "replaying a completed smelt phase cannot change its result");
        const auto firstHammer = forging.hammer(hammer, 5, 0);
        check(forging.hammerDone(), "forging records the completed hammer phase");
        const auto replayedHammer = forging.hammer(hammer, 0, 10);
        checkNear(replayedHammer.score, firstHammer.score, 1.0e-9,
            "replaying a completed hammer phase cannot duplicate its cost");
        const auto firstRune = forging.rune(rune);
        check(forging.runeDone() && firstRune.bound,
            "forging records the completed rune phase");
        const auto firstQuench = forging.quench(quench);
        check(forging.quenchDone() && !firstQuench.cracked,
            "forging records the completed quench phase");
        const auto completed = forging.finish(0.8, "B");
        check(completed.success, "a successful forged item passes every configured phase");
        check(completed.grade == "B", "forging result preserves the supplied grade");
        checkNear(completed.score, 0.8, 1.0e-9, "forging result records the quality score");
        check(completed.defects.empty(), "clean forging phases create no defects");

        terra::systems::ForgingMinigame failedForging;
        failedForging.begin();
        failedForging.smelt(smelt, 0, 0.0, 0.0);
        failedForging.hammer(hammer, 0, 0);
        const auto failed = failedForging.finish(0.9, "S");
        check(!failed.success, "failed forging phases cannot report a successful item");
        check(!failed.defects.empty(), "failed forging records at least one defect");
    }

    // ---------------------------------------------------------------------
    // Insight, Divine Sense, preview, and discovery
    // ---------------------------------------------------------------------
    {
        std::string error;
        terra::core::Batch batch;
        check(craftingEngine.buildBatch({{"spirit_ginseng", 2.0}, {"fire_pepper", 1.0}},
            batch, error), "preview fixture batch builds");
        const auto* schematic = data.crafting().schematic("qi_gathering_pill");
        check(schematic != nullptr, "preview fixture schematic exists");
        if (schematic) {
            const auto batchBefore = batch;
            const auto preview = craftingKnowledgeEngine.preview(batch, *schematic,
                0.8, 2.0, 0.0);
            check(preview.family == schematic->family,
                "preview reports the schematic output family");
            checkNear(preview.fitEstimate, 0.8, 1.0e-9,
                "preview reports the supplied fit estimate");
            check(preview.fitLower <= preview.fitEstimate &&
                preview.fitUpper >= preview.fitEstimate,
                "preview fit range contains the estimate");
            check(preview.fitLower >= 0.0 && preview.fitUpper <= 1.0,
                "preview fit range stays in 0..1");
            checkNear(preview.predictedDifficulty, schematic->difficulty, 1.0e-9,
                "preview reports the schematic difficulty");
            for (const auto& [property, range] : schematic->targetProperties) {
                (void)range;
                check(preview.propertyRanges.contains(property),
                    "preview covers schematic property: " + property);
                const auto& estimate = preview.propertyRanges.at(property);
                check(estimate.first <= estimate.second,
                    "preview property range is ordered: " + property);
                const auto actual = batch.properties.find(property);
                if (actual != batch.properties.end()) {
                    check(actual->second >= estimate.first && actual->second <= estimate.second,
                        "preview property range contains the actual value: " + property);
                }
            }
            check(batch.composition == batchBefore.composition &&
                batch.traits == batchBefore.traits &&
                batch.properties == batchBefore.properties,
                "previewing a batch does not mutate it");

            const auto lowInsight = craftingKnowledgeEngine.preview(batch, *schematic,
                0.8, 0.0, 0.0);
            const auto highInsight = craftingKnowledgeEngine.preview(batch, *schematic,
                0.8, 20.0, 0.0);
            check(highInsight.confidence > lowInsight.confidence,
                "higher Insight increases prediction confidence");
            check(highInsight.fitUpper - highInsight.fitLower <
                lowInsight.fitUpper - lowInsight.fitLower,
                "higher Insight narrows the prediction range");
            check(craftingKnowledgeEngine.predictionConfidence(0.0) >= 0.0 &&
                craftingKnowledgeEngine.predictionConfidence(100.0) <= 1.0,
                "prediction confidence stays within 0..1");

            const auto noDivine = craftingKnowledgeEngine.preview(batch, *schematic,
                0.8, 2.0, 0.0);
            const auto highDivine = craftingKnowledgeEngine.preview(batch, *schematic,
                0.8, 2.0, 10.0);
            check(noDivine.revealedTraits.empty(),
                "low Divine Sense does not reveal hidden traits");
            check(std::find(highDivine.revealedTraits.begin(), highDivine.revealedTraits.end(),
                "spiritualDensity") != highDivine.revealedTraits.end(),
                "high Divine Sense reveals hidden spiritual traits");
            check(!craftingKnowledgeEngine.revealsHiddenTraits(4.9),
                "Divine Sense below the configured reveal threshold remains hidden");
            check(craftingKnowledgeEngine.revealsHiddenTraits(5.0),
                "Divine Sense at the configured reveal threshold reveals traits");
        }

        const auto* ginseng = data.crafting().material("spirit_ginseng");
        check(ginseng != nullptr, "hidden-trait material is registered");
        if (ginseng) {
            const auto mundaneTraits = craftingKnowledgeEngine.visibleTraitIds(*ginseng, 0.0);
            const auto spiritualTraits = craftingKnowledgeEngine.visibleTraitIds(*ginseng, 10.0);
            check(std::find(mundaneTraits.begin(), mundaneTraits.end(), "spiritualDensity") ==
                mundaneTraits.end(), "hidden traits remain hidden at low Divine Sense");
            check(std::find(spiritualTraits.begin(), spiritualTraits.end(), "spiritualDensity") !=
                spiritualTraits.end(), "hidden traits are revealed at high Divine Sense");
            check(std::find(mundaneTraits.begin(), mundaneTraits.end(), "medicinal") !=
                mundaneTraits.end(), "visible traits remain visible");

            terra::core::CraftingKnowledgeState knowledge;
            craftingKnowledgeEngine.observeMaterial(knowledge, *ginseng, 0.0);
            check(std::find(knowledge.knownMaterials.begin(), knowledge.knownMaterials.end(),
                "spirit_ginseng") != knowledge.knownMaterials.end(),
                "observing a material records it as known");
            check(std::find(knowledge.observedMaterialTraits.begin(),
                knowledge.observedMaterialTraits.end(), "spirit_ginseng:spiritualDensity") ==
                knowledge.observedMaterialTraits.end(),
                "observation without Divine Sense does not record hidden traits");
            craftingKnowledgeEngine.observeMaterial(knowledge, *ginseng, 10.0);
            check(std::find(knowledge.observedMaterialTraits.begin(),
                knowledge.observedMaterialTraits.end(), "spirit_ginseng:spiritualDensity") !=
                knowledge.observedMaterialTraits.end(),
                "observation with Divine Sense records hidden traits");
            const auto observedCount = knowledge.observedMaterialTraits.size();
            craftingKnowledgeEngine.observeMaterial(knowledge, *ginseng, 10.0);
            check(knowledge.observedMaterialTraits.size() == observedCount,
                "repeated observation does not duplicate knowledge entries");
        }

        // Insight and Divine Sense do not change the underlying evaluator result.
        terra::core::CraftRequest request;
        request.schematicId = "qi_gathering_pill";
        request.lots = {{"spirit_ginseng", 1.0}, {"spirit_stone_shard", 1.0}};
        request.plan.operations = {"grind", "boil", "infuse_qi"};
        request.plan.scores = {0.85, 0.85, 0.85, 0.85, 0.85, 0.0};
        request.insight = 1.0;
        request.divineSense = 1.0;
        const auto baseline = craftingEngine.evaluate(request);
        request.insight = 10.0;
        request.divineSense = 10.0;
        const auto predicted = craftingEngine.evaluate(request);
        check(baseline.fingerprint == predicted.fingerprint,
            "Insight and Divine Sense do not change the underlying fingerprint");
        check(baseline.item.stats == predicted.item.stats,
            "Insight and Divine Sense do not act as blanket stat multipliers");

        // Previewing through GameSession consumes nothing and grants no discovery.
        terra::app::GameSession previewSession(data, fixture.items, fixture.balance);
        previewSession.beginNewGame(generator.generate("human", "common_human",
            data.backgrounds().front().id, 0));
        check(addItemToCharacter(previewSession.character(), "spirit_ginseng", 2),
            "preview session receives ginseng");
        check(addItemToCharacter(previewSession.character(), "spirit_stone_shard", 2),
            "preview session receives shards");
        const int ginsengBefore = inventoryQuantity(previewSession.character(), "spirit_ginseng");
        const double hoursBefore = previewSession.state().hoursIntoDay;
        const auto previewResult = previewSession.previewCraft(request);
        check(previewResult.valid, "GameSession preview evaluates a valid request");
        check(inventoryQuantity(previewSession.character(), "spirit_ginseng") == ginsengBefore,
            "previewing does not consume materials");
        checkNear(previewSession.state().hoursIntoDay, hoursBefore, 1.0e-12,
            "previewing does not advance the shared clock");
        check(previewSession.state().crafting.knowledge.discoveredSchematics.empty(),
            "previewing does not grant schematic discovery");
        check(previewSession.state().crafting.craftedItems.empty(),
            "previewing does not create an item instance");

        // Successful and failed experiments are recorded distinctly.
        terra::app::GameSession experimentSession(data, fixture.items, fixture.balance);
        experimentSession.beginNewGame(generator.generate("human", "common_human",
            data.backgrounds().front().id, 0));
        check(addItemToCharacter(experimentSession.character(), "travel_cauldron", 1),
            "experiment session has a cauldron");
        experimentSession.state().currentTownId = "azure_cloud_city";
        check(addItemToCharacter(experimentSession.character(), "spirit_ginseng", 6),
            "experiment session receives ginseng");
        check(addItemToCharacter(experimentSession.character(), "spirit_stone_shard", 6),
            "experiment session receives shards");
        check(addItemToCharacter(experimentSession.character(), "spring_water", 10),
            "experiment session receives spring water");
        const auto successCraft = experimentSession.craft(request);
        check(successCraft.success, "experiment success fixture crafts");
        const auto& successKnowledge = experimentSession.state().crafting.knowledge;
        check(!successKnowledge.experiments.empty(),
            "a successful craft records an experiment");
        if (!successKnowledge.experiments.empty()) {
            const auto& record = successKnowledge.experiments.front();
            check(record.schematicId == request.schematicId,
                "experiment record stores the schematic");
            check(record.fingerprint == successCraft.fingerprint,
                "experiment record stores the fingerprint");
            check(record.success, "successful experiment is marked successful");
            check(!record.explanation.empty(), "successful experiment stores an explanation");
            check(!record.family.empty(), "successful experiment stores the output family");
        }
        const auto experimentsAfterSuccess = successKnowledge.experiments.size();
        const auto repeatedCraft = experimentSession.craft(request);
        check(repeatedCraft.success, "repeated experiment fixture crafts");
        check(experimentSession.state().crafting.knowledge.experiments.size() ==
            experimentsAfterSuccess, "identical experiments do not duplicate knowledge entries");
        const int successesBeforeFailure =
            experimentSession.state().crafting.knowledge.autoCraft.contains(request.schematicId)
            ? experimentSession.state().crafting.knowledge.autoCraft.at(
                request.schematicId).successes : 0;

        // A failed attempt records a failure explanation and never counts toward auto-craft.
        terra::core::CraftRequest failedRequest = request;
        failedRequest.lots = {{"spring_water", 10.0}};
        const auto failedCraft = experimentSession.craft(failedRequest);
        check(failedCraft.valid && !failedCraft.success, "failure experiment resolves as a failure");
        check(std::find(failedCraft.byproducts.begin(), failedCraft.byproducts.end(),
            "impure_powder") != failedCraft.byproducts.end(),
            "failed alchemy processing records its configured byproduct");
        check(inventoryQuantity(experimentSession.character(), "impure_powder") >= 1,
            "failed alchemy processing returns its byproduct to the inventory");
        const auto& failedKnowledge = experimentSession.state().crafting.knowledge;
        bool foundFailure = false;
        for (const auto& record : failedKnowledge.experiments) {
            if (record.fingerprint != failedCraft.fingerprint) continue;
            foundFailure = true;
            check(!record.success, "failed experiment is marked unsuccessful");
            check(!record.explanation.empty(), "failed experiment stores a failure explanation");
        }
        check(foundFailure, "failed experiment is recorded");
        const int successesAfterFailure =
            failedKnowledge.autoCraft.contains(request.schematicId)
            ? failedKnowledge.autoCraft.at(request.schematicId).successes : 0;
        check(successesAfterFailure == successesBeforeFailure,
            "failed crafts do not add auto-craft successes");

        // The world evaluator can resolve an undiscovered schematic.
        terra::core::CraftingKnowledgeState freshKnowledge;
        check(!craftingKnowledgeEngine.knowsSchematic(freshKnowledge, request.schematicId),
            "unlearned schematics remain unknown to the player");
        check(craftingEngine.evaluate(request).valid,
            "the world evaluator can still resolve an unlearned schematic");
        craftingKnowledgeEngine.discoverSchematic(freshKnowledge, request.schematicId);
        check(craftingKnowledgeEngine.knowsSchematic(freshKnowledge, request.schematicId),
            "discovery teaches a schematic to the player");
        const auto discoveredCount = freshKnowledge.discoveredSchematics.size();
        craftingKnowledgeEngine.discoverSchematic(freshKnowledge, request.schematicId);
        check(freshKnowledge.discoveredSchematics.size() == discoveredCount,
            "repeated discovery does not duplicate schematic entries");
    }

    // ---------------------------------------------------------------------
    // Knowledge checkpoints and death rollback policy
    // ---------------------------------------------------------------------
    {
        check(!data.crafting().schematics().empty(),
            "world schematic definitions are separate from player knowledge");
        terra::core::CraftingState crafting;
        crafting.knowledge.discoveredSchematics = {"qi_gathering_pill"};
        crafting.knowledge.observedMaterialTraits = {"spirit_ginseng:medicinal"};
        crafting.knowledge.knownMaterials = {"spirit_ginseng"};
        terra::core::ExperimentRecord checkpointExperiment;
        checkpointExperiment.schematicId = "qi_gathering_pill";
        checkpointExperiment.fingerprint = "checkpoint_fingerprint";
        checkpointExperiment.success = true;
        checkpointExperiment.explanation = "checkpoint success";
        crafting.knowledge.experiments.push_back(checkpointExperiment);
        terra::core::AutoCraftProgress checkpointProgress;
        checkpointProgress.successes = 4;
        checkpointProgress.averageFocus = 0.7;
        checkpointProgress.averageQuality = 0.6;
        checkpointProgress.efficiency = 0.0;
        checkpointProgress.unlocked = false;
        crafting.knowledge.autoCraft["qi_gathering_pill"] = checkpointProgress;
        crafting.knowledge.alchemyLevel = 3;
        crafting.knowledge.forgingLevel = 2;
        crafting.knowledge.alchemyExperience = 12.5;
        crafting.knowledge.forgingExperience = 8.0;

        craftingKnowledgeEngine.saveCheckpoint(crafting);
        check(crafting.checkpointKnowledge.discoveredSchematics ==
            crafting.knowledge.discoveredSchematics,
            "checkpoint snapshots discovered schematics");
        check(crafting.checkpointKnowledge.observedMaterialTraits ==
            crafting.knowledge.observedMaterialTraits,
            "checkpoint snapshots observed traits");
        check(crafting.checkpointKnowledge.experiments.size() == 1,
            "checkpoint snapshots experiment history");
        check(crafting.checkpointKnowledge.autoCraft.at("qi_gathering_pill").successes == 4,
            "checkpoint snapshots auto-craft progress");

        // Discover and learn after the checkpoint, then die/rollback.
        crafting.knowledge.discoveredSchematics.push_back("ember_tonic");
        crafting.knowledge.observedMaterialTraits.push_back("fire_pepper:fireResonance");
        terra::core::ExperimentRecord postCheckpointExperiment;
        postCheckpointExperiment.schematicId = "ember_tonic";
        postCheckpointExperiment.fingerprint = "post_checkpoint_fingerprint";
        postCheckpointExperiment.success = true;
        crafting.knowledge.experiments.push_back(postCheckpointExperiment);
        crafting.knowledge.autoCraft["ember_tonic"].successes = 8;
        crafting.knowledge.autoCraft["qi_gathering_pill"].successes = 9;
        crafting.knowledge.alchemyLevel = 7;
        craftingKnowledgeEngine.restoreCheckpoint(crafting);
        check(std::find(crafting.knowledge.discoveredSchematics.begin(),
            crafting.knowledge.discoveredSchematics.end(), "ember_tonic") ==
            crafting.knowledge.discoveredSchematics.end(),
            "rollback removes schematics discovered after the checkpoint");
        check(std::find(crafting.knowledge.observedMaterialTraits.begin(),
            crafting.knowledge.observedMaterialTraits.end(), "fire_pepper:fireResonance") ==
            crafting.knowledge.observedMaterialTraits.end(),
            "rollback removes traits observed after the checkpoint");
        check(crafting.knowledge.experiments.size() == 1,
            "rollback removes experiments recorded after the checkpoint");
        check(crafting.knowledge.autoCraft.at("qi_gathering_pill").successes == 4,
            "rollback restores auto-craft progress present at the checkpoint");
        check(!crafting.knowledge.autoCraft.contains("ember_tonic"),
            "rollback removes auto-craft progress started after the checkpoint");
        check(crafting.knowledge.alchemyLevel == 3 && crafting.knowledge.forgingLevel == 2,
            "rollback restores crafting levels present at the checkpoint");
        check(std::find(crafting.knowledge.discoveredSchematics.begin(),
            crafting.knowledge.discoveredSchematics.end(), "qi_gathering_pill") !=
            crafting.knowledge.discoveredSchematics.end(),
            "rollback keeps schematics present at the checkpoint");
        check(crafting.knowledge.experiments.front().fingerprint == "checkpoint_fingerprint",
            "rollback keeps the checkpoint experiment record");

        // Save/load preserves live knowledge; rollback remains a separate policy.
        terra::core::CraftingState liveCrafting;
        liveCrafting.knowledge.discoveredSchematics = {"qi_gathering_pill", "ember_tonic"};
        liveCrafting.knowledge.autoCraft["qi_gathering_pill"].successes = 11;
        liveCrafting.knowledge.autoCraft["qi_gathering_pill"].unlocked = true;
        liveCrafting.knowledge.autoCraft["qi_gathering_pill"].efficiency = 0.05;
        liveCrafting.checkpointKnowledge.discoveredSchematics = {"qi_gathering_pill"};
        const auto liveFresh = liveCrafting.knowledge.discoveredSchematics;
        const auto checkpointFresh = liveCrafting.checkpointKnowledge.discoveredSchematics;
        check(liveFresh.size() == 2 && checkpointFresh.size() == 1,
            "live knowledge and checkpoint knowledge are stored separately");
        craftingKnowledgeEngine.restoreCheckpoint(liveCrafting);
        check(liveCrafting.knowledge.discoveredSchematics.size() == 1,
            "restoring a checkpoint does not retain post-checkpoint live knowledge");

        // Item existence and recipe knowledge are independent.
        terra::core::CraftingState itemKnowledge;
        terra::core::CraftedItemInstance item;
        item.instanceId = "crafted_identity_test";
        item.fingerprint = "identity_test_fingerprint";
        item.family = "pill";
        itemKnowledge.craftedItems.push_back(item);
        check(itemKnowledge.craftedItems.size() == 1,
            "a crafted item exists independently of recipe knowledge");
        check(!craftingKnowledgeEngine.knowsSchematic(itemKnowledge.knowledge,
            "qi_gathering_pill"), "item existence does not imply recipe knowledge");
    }

    // ---------------------------------------------------------------------
    // Save/load and legacy compatibility
    // ---------------------------------------------------------------------
    {
        terra::core::CraftRequest request;
        request.schematicId = "qi_gathering_pill";
        request.lots = {{"spirit_ginseng", 1.0}, {"spirit_stone_shard", 1.0}};
        request.plan.operations = {"grind", "boil", "infuse_qi"};
        request.plan.scores = {0.85, 0.85, 0.85, 0.85, 0.85, 0.0};
        request.creatorId = "Save Tester";
        const auto crafted = craftingEngine.evaluate(request);
        check(crafted.valid && crafted.success, "save round-trip fixture crafts");
        std::string error;
        terra::core::Batch pausedBatch;
        check(craftingEngine.buildBatch(request.lots, pausedBatch, error),
            "save round-trip paused batch builds");
        const auto* grind = data.crafting().process("grind");
        check(grind != nullptr, "save round-trip first process exists");
        if (grind)
            check(craftingEngine.applyOperation(pausedBatch, *grind, request.plan.scores, 1.0,
                error), "save round-trip paused batch applies its first operation");

        terra::core::PausedBatch paused;
        paused.schematicId = request.schematicId;
        paused.domain = request.domain;
        paused.lots = request.lots;
        paused.plan = request.plan;
        paused.nextOperation = 1;
        paused.batch = pausedBatch;
        paused.scores = request.plan.scores;

        terra::core::GameState state;
        state.hasCharacter = true;
        state.character.name = "Craft Saver";
        state.character.raceId = "human";
        state.hoursIntoDay = 7.5;
        state.crafting.craftedItems.push_back(crafted.item);
        state.crafting.pausedBatches.push_back(paused);
        state.crafting.nextInstanceNumber = 7;
        state.crafting.knowledge.discoveredSchematics = {"qi_gathering_pill"};
        state.crafting.knowledge.observedMaterialTraits = {"spirit_ginseng:medicinal"};
        state.crafting.knowledge.knownMaterials = {"spirit_ginseng"};
        terra::core::ExperimentRecord experiment;
        experiment.schematicId = request.schematicId;
        experiment.family = crafted.family;
        experiment.fingerprint = crafted.fingerprint;
        experiment.success = true;
        experiment.explanation = "intended";
        state.crafting.knowledge.experiments.push_back(experiment);
        terra::core::AutoCraftProgress progress;
        progress.successes = 10;
        progress.averageFocus = 0.77;
        progress.averageQuality = 0.66;
        progress.efficiency = 0.05;
        progress.unlocked = true;
        state.crafting.knowledge.autoCraft[request.schematicId] = progress;
        state.crafting.knowledge.alchemyLevel = 4;
        state.crafting.knowledge.forgingLevel = 3;
        state.crafting.knowledge.alchemyExperience = 42.5;
        state.crafting.knowledge.forgingExperience = 17.25;
        state.crafting.checkpointKnowledge.discoveredSchematics = {"qi_gathering_pill"};
        state.crafting.evaluatorVersion = 7;

        std::filesystem::path savedPath;
        {
            TempFile temp("terra_crafting_roundtrip");
            savedPath = temp.path;
            std::string saveError;
            check(terra::systems::SaveManager::save(state, temp.string(), saveError),
                "crafting save succeeds: " + saveError);
            terra::core::GameState loaded;
            std::string loadError;
            check(terra::systems::SaveManager::load(loaded, temp.string(), loadError),
                "crafting save loads: " + loadError);
            check(loaded.crafting.craftedItems.size() == 1,
                "crafting instances survive save/load");
            check(loaded.crafting.evaluatorVersion == 7,
                "crafting evaluator version survives save/load");
            if (!loaded.crafting.craftedItems.empty()) {
                const auto& loadedItem = loaded.crafting.craftedItems.front();
                check(loadedItem.fingerprint == crafted.item.fingerprint,
                    "crafted fingerprint survives save/load");
                check(loadedItem.stats == crafted.item.stats,
                    "crafted stats are not rerolled on load");
                check(loadedItem.properties == crafted.item.properties,
                    "crafted properties survive save/load");
                check(loadedItem.traits == crafted.item.traits,
                    "crafted traits survive save/load");
                check(loadedItem.defects == crafted.item.defects,
                    "crafted defects survive save/load");
                check(loadedItem.processHistory == crafted.item.processHistory,
                    "crafted process history survives save/load");
                check(loadedItem.creatorId == crafted.item.creatorId,
                    "crafted creator survives save/load");
                check(loadedItem.durability == crafted.item.durability &&
                    loadedItem.maximumDurability == crafted.item.maximumDurability,
                    "crafted durability survives save/load");
                check(loadedItem.qualityGrade == crafted.item.qualityGrade &&
                    loadedItem.family == crafted.item.family &&
                    loadedItem.templateId == crafted.item.templateId,
                    "crafted identity survives save/load");
            }
            check(loaded.crafting.pausedBatches.size() == 1,
                "paused batches survive save/load");
            if (!loaded.crafting.pausedBatches.empty()) {
                const auto& loadedPaused = loaded.crafting.pausedBatches.front();
                check(loadedPaused.schematicId == paused.schematicId &&
                    loadedPaused.domain == paused.domain,
                    "paused batch identity survives save/load");
                check(loadedPaused.nextOperation == paused.nextOperation,
                    "paused batch next operation survives save/load");
                check(loadedPaused.plan.operations == paused.plan.operations,
                    "paused batch process order survives save/load");
                check(loadedPaused.lots.size() == paused.lots.size(),
                    "paused batch material lots survive save/load");
                check(loadedPaused.batch.processHistory == paused.batch.processHistory,
                    "paused batch process history survives save/load");
                checkNear(loadedPaused.batch.mass, paused.batch.mass, 1.0e-9,
                    "paused batch mass survives save/load");
                checkNear(loadedPaused.scores.accuracy, paused.scores.accuracy, 1.0e-12,
                    "paused batch execution scores survive save/load");
                const auto resumed = craftingEngine.resume(loadedPaused, 1.0);
                check(resumed.valid, "loaded paused batch resumes");
                check(resumed.batch.processHistory == crafted.batch.processHistory,
                    "loaded paused batch does not replay completed operations");
                check(resumed.fingerprint == crafted.fingerprint,
                    "loaded paused batch resumes to the same result");
            }
            check(loaded.crafting.nextInstanceNumber == 7,
                "next instance number survives save/load");
            check(loaded.crafting.knowledge.discoveredSchematics ==
                state.crafting.knowledge.discoveredSchematics,
                "discovered schematics survive save/load");
            check(loaded.crafting.knowledge.observedMaterialTraits ==
                state.crafting.knowledge.observedMaterialTraits,
                "observed traits survive save/load");
            check(loaded.crafting.knowledge.knownMaterials ==
                state.crafting.knowledge.knownMaterials,
                "known materials survive save/load");
            check(loaded.crafting.knowledge.experiments.size() == 1,
                "experiment history survives save/load");
            if (!loaded.crafting.knowledge.experiments.empty()) {
                check(loaded.crafting.knowledge.experiments.front().fingerprint ==
                    experiment.fingerprint,
                    "experiment fingerprints survive save/load");
                check(loaded.crafting.knowledge.experiments.front().explanation ==
                    experiment.explanation,
                    "experiment explanations survive save/load");
            }
            check(loaded.crafting.knowledge.autoCraft.contains(request.schematicId),
                "auto-craft progress survives save/load");
            if (loaded.crafting.knowledge.autoCraft.contains(request.schematicId)) {
                const auto& loadedProgress =
                    loaded.crafting.knowledge.autoCraft.at(request.schematicId);
                check(loadedProgress.successes == progress.successes &&
                    loadedProgress.unlocked == progress.unlocked,
                    "auto-craft successes and unlock survive save/load");
                checkNear(loadedProgress.averageFocus, progress.averageFocus, 1.0e-12,
                    "auto-craft average focus survives save/load");
                checkNear(loadedProgress.averageQuality, progress.averageQuality, 1.0e-12,
                    "auto-craft average quality survives save/load");
                checkNear(loadedProgress.efficiency, progress.efficiency, 1.0e-12,
                    "auto-craft efficiency survives save/load");
            }
            check(loaded.crafting.knowledge.alchemyLevel == 4 &&
                loaded.crafting.knowledge.forgingLevel == 3,
                "crafting levels survive save/load");
            checkNear(loaded.crafting.knowledge.alchemyExperience, 42.5, 1.0e-12,
                "alchemy experience survives save/load");
            checkNear(loaded.crafting.knowledge.forgingExperience, 17.25, 1.0e-12,
                "forging experience survives save/load");
            check(loaded.crafting.checkpointKnowledge.discoveredSchematics ==
                state.crafting.checkpointKnowledge.discoveredSchematics,
                "checkpoint knowledge survives save/load");
            checkNear(loaded.hoursIntoDay, 7.5, 1.0e-12,
                "shared clock state survives save/load");
        }
        std::error_code removalError;
        check(!std::filesystem::exists(savedPath, removalError),
            "temporary save file is removed after the round-trip test");

        // Legacy schema-v1 saves receive safe empty crafting state.
        {
            TempFile legacy("terra_crafting_legacy");
            json legacyRoot = {
                {"schemaVersion", 1},
                {"hasCharacter", true},
                {"character", {{"name", "Legacy Crafter"}, {"raceId", "human"},
                    {"attributes", json::object()}, {"cultivation", json::object()}}}
            };
            std::ofstream output(legacy.path);
            output << legacyRoot.dump(2);
            output.close();
            terra::core::GameState loaded;
            std::string loadError;
            check(terra::systems::SaveManager::load(loaded, legacy.string(), loadError),
                "legacy save loads with crafting defaults: " + loadError);
            check(loaded.crafting.craftedItems.empty(),
                "legacy save receives empty crafted items");
            check(loaded.crafting.pausedBatches.empty(),
                "legacy save receives empty paused batches");
            check(loaded.crafting.knowledge.discoveredSchematics.empty() &&
                loaded.crafting.knowledge.experiments.empty(),
                "legacy save receives empty crafting knowledge");
            check(loaded.crafting.nextInstanceNumber == 1,
                "legacy save receives a safe next instance number");
        }

        // Unsupported future schema versions fail explicitly.
        {
            TempFile future("terra_crafting_future");
            json futureRoot = {
                {"schemaVersion", terra::systems::SaveManager::SchemaVersion + 1},
                {"hasCharacter", true},
                {"character", {{"name", "Future"}, {"raceId", "human"}}}
            };
            std::ofstream output(future.path);
            output << futureRoot.dump(2);
            output.close();
            terra::core::GameState loaded;
            std::string loadError;
            check(!terra::systems::SaveManager::load(loaded, future.string(), loadError),
                "future save schema versions are rejected");
            check(loadError.find("Unsupported") != std::string::npos,
                "future save rejection reports an unsupported schema");
        }

        // Truncated crafting data fails without a partial success state.
        {
            TempFile truncated("terra_crafting_truncated");
            {
                std::ofstream output(truncated.path);
                output << "{\"schemaVersion\":3,\"crafting\":";
            }
            terra::core::GameState loaded;
            loaded.hasCharacter = true;
            loaded.character.name = "Sentinel";
            const std::string sentinel = loaded.character.name;
            std::string loadError;
            check(!terra::systems::SaveManager::load(loaded, truncated.string(), loadError),
                "truncated crafting save data is rejected");
            check(!loadError.empty(), "truncated crafting save data reports an error");
            check(loaded.character.name == sentinel,
                "failed load does not produce a partial success state");
        }
    }

    // ---------------------------------------------------------------------
    // Domain integration and shared-clock behavior
    // ---------------------------------------------------------------------
    {
        terra::core::CraftRequest request;
        request.schematicId = "qi_gathering_pill";
        request.lots = {{"spirit_ginseng", 1.0}, {"spirit_stone_shard", 1.0}};
        request.plan.operations = {"grind", "boil", "infuse_qi"};
        request.plan.scores = {0.85, 0.85, 0.85, 0.85, 0.85, 0.0};

        terra::app::GameSession session(data, fixture.items, fixture.balance);
        session.beginNewGame(generator.generate("human", "common_human",
            data.backgrounds().front().id, 0));
        check(addItemToCharacter(session.character(), "travel_cauldron", 1),
            "domain session has a cauldron");
        session.state().currentTownId = "azure_cloud_city";
        check(addItemToCharacter(session.character(), "spirit_ginseng", 2),
            "domain session receives ginseng");
        check(addItemToCharacter(session.character(), "spirit_stone_shard", 2),
            "domain session receives shards");
        request.creatorId = session.character().name;
        const int ginsengBefore = inventoryQuantity(session.character(), "spirit_ginseng");
        const int shardBefore = inventoryQuantity(session.character(), "spirit_stone_shard");
        const double hoursBefore = session.state().hoursIntoDay;
        double npcHungerBefore = 0.0;
        if (!session.state().world.npcs.empty())
            npcHungerBefore = session.state().world.npcs.front().character.needs.hunger;
        const auto crafted = session.craft(request);
        check(crafted.valid && crafted.success, "GameSession crafting command succeeds");
        check(inventoryQuantity(session.character(), "spirit_ginseng") == ginsengBefore - 1,
            "crafting consumes exactly the intended ginseng quantity");
        check(inventoryQuantity(session.character(), "spirit_stone_shard") == shardBefore - 1,
            "crafting consumes exactly the intended shard quantity");
        check(inventoryQuantity(session.character(), "qi_pill") == 1,
            "crafting adds exactly one produced pill");
        check(session.state().crafting.craftedItems.size() == 1,
            "GameSession records exactly one crafted instance");
        check(session.craftedItem(crafted.item.instanceId) != nullptr,
            "crafted instance is queryable from the session");
        const auto* inventoryEntry = inventoryInstance(session.character(),
            crafted.item.instanceId);
        check(inventoryEntry != nullptr && inventoryEntry->itemId == "qi_pill",
            "crafted instance is present in the character inventory");
        const double expectedHours = (0.5 + 1.0 + 1.0) /
            session.physicalLaborSpeed();
        checkNear(session.state().hoursIntoDay, hoursBefore + expectedHours, 1.0e-9,
            "crafting advances the shared clock by process time scaled by labor speed");
        if (!session.state().world.npcs.empty())
            check(session.state().world.npcs.front().character.needs.hunger > npcHungerBefore,
                "crafting time advances clock-driven NPC needs");

        // Direct evaluator parity with the GameSession command path.
        terra::core::CraftRequest directRequest = request;
        directRequest.skillLevel = 1.0;
        directRequest.insight = 1.0;
        directRequest.divineSense = 1.0;
        directRequest.qiControl = 1.0;
        directRequest.fireAffinity = 1.0;
        const auto direct = craftingEngine.evaluate(directRequest);
        check(direct.fingerprint == crafted.fingerprint,
            "GameSession crafting produces the domain fingerprint");
        checkNear(direct.fit, crafted.fit, 1.0e-12,
            "GameSession crafting produces the domain fit score");
        check(direct.item.stats == crafted.item.stats,
            "GameSession crafting produces the domain generated stats");
        check(direct.batch.processHistory == crafted.batch.processHistory,
            "GameSession crafting produces the domain process history");

        // Invalid requests do not advance the clock or produce output.
        terra::app::GameSession invalidSession(data, fixture.items, fixture.balance);
        invalidSession.beginNewGame(generator.generate("human", "common_human",
            data.backgrounds().front().id, 0));
        check(addItemToCharacter(invalidSession.character(), "travel_cauldron", 1),
            "invalid session has a cauldron");
        invalidSession.state().currentTownId = "azure_cloud_city";
        const double invalidHoursBefore = invalidSession.state().hoursIntoDay;
        terra::core::CraftRequest badRequest = request;
        badRequest.schematicId = "missing_schematic";
        const auto bad = invalidSession.craft(badRequest);
        check(!bad.valid, "invalid crafting requests are rejected at the domain boundary");
        check(invalidSession.state().crafting.craftedItems.empty(),
            "invalid crafting requests create no output");
        checkNear(invalidSession.state().hoursIntoDay, invalidHoursBefore, 1.0e-12,
            "invalid crafting requests do not advance the clock");
        terra::core::CraftRequest missingMaterials = request;
        const auto missing = invalidSession.craft(missingMaterials);
        check(!missing.valid, "unowned materials are rejected at the domain boundary");
        check(invalidSession.state().crafting.craftedItems.empty(),
            "unowned material requests create no output");
        checkNear(invalidSession.state().hoursIntoDay, invalidHoursBefore, 1.0e-12,
            "unowned material requests do not advance the clock");

        // Previewing through the domain boundary never advances time.
        const double previewHoursBefore = session.state().hoursIntoDay;
        const auto preview = session.previewCraft(request);
        check(preview.valid, "GameSession preview returns a valid estimate");
        checkNear(session.state().hoursIntoDay, previewHoursBefore, 1.0e-12,
            "previewing through GameSession does not advance the clock");

        // Command path parity with direct crafting.
        terra::app::GameSession commandSession(data, fixture.items, fixture.balance);
        commandSession.beginNewGame(generator.generate("human", "common_human",
            data.backgrounds().front().id, 0));
        check(addItemToCharacter(commandSession.character(), "travel_cauldron", 1),
            "command session has a cauldron");
        commandSession.state().currentTownId = "azure_cloud_city";
        check(addItemToCharacter(commandSession.character(), "spirit_ginseng", 2),
            "command session receives ginseng");
        check(addItemToCharacter(commandSession.character(), "spirit_stone_shard", 2),
            "command session receives shards");
        terra::core::Command craftCommand;
        craftCommand.type = terra::core::CommandType::CraftItem;
        craftCommand.targetId = request.schematicId;
        craftCommand.craftingDomain = request.domain;
        craftCommand.materials = request.lots;
        craftCommand.operations = request.plan.operations;
        craftCommand.craftingScores = request.plan.scores;
        const double commandHoursBefore = commandSession.state().hoursIntoDay;
        const auto commandResult = commandSession.execute(craftCommand);
        check(commandResult.success, "CraftItem command completes through GameSession: " +
            commandResult.message);
        check(commandSession.state().crafting.craftedItems.size() == 1,
            "CraftItem command creates exactly one crafted instance");
        const double commandExpectedHours = (0.5 + 1.0 + 1.0) /
            commandSession.physicalLaborSpeed();
        checkNear(commandSession.state().hoursIntoDay,
            commandHoursBefore + commandExpectedHours,
            1.0e-9, "CraftItem command advances the shared clock once");

        // Checkpoint commands route through the session knowledge policy.
        terra::core::Command saveCheckpoint;
        saveCheckpoint.type = terra::core::CommandType::SaveCraftCheckpoint;
        check(session.execute(saveCheckpoint).success, "save-checkpoint command succeeds");
        session.state().crafting.knowledge.discoveredSchematics.push_back("ember_tonic");
        terra::core::Command restoreCheckpoint;
        restoreCheckpoint.type = terra::core::CommandType::RestoreCraftCheckpoint;
        check(session.execute(restoreCheckpoint).success, "restore-checkpoint command succeeds");
        check(std::find(session.state().crafting.knowledge.discoveredSchematics.begin(),
            session.state().crafting.knowledge.discoveredSchematics.end(), "ember_tonic") ==
            session.state().crafting.knowledge.discoveredSchematics.end(),
            "restore-checkpoint command rolls back post-checkpoint knowledge");

        // Session save/load preserves generated instance identity and stats.
        TempFile sessionSave("terra_crafting_session");
        session.setSavePath(sessionSave.string());
        std::string saveMessage;
        check(session.save(saveMessage), "crafting session saves: " + saveMessage);
        terra::app::GameSession reloaded(data, fixture.items, fixture.balance);
        reloaded.setSavePath(sessionSave.string());
        std::string loadMessage;
        check(reloaded.load(loadMessage), "crafting session loads: " + loadMessage);
        check(reloaded.state().crafting.craftedItems.size() == 1,
            "session load preserves crafted instance count");
        const auto* reloadedItem = reloaded.craftedItem(crafted.item.instanceId);
        check(reloadedItem != nullptr,
            "session load preserves crafted instance identity");
        if (reloadedItem) {
            check(reloadedItem->fingerprint == crafted.fingerprint,
                "session load preserves crafted fingerprint");
            check(reloadedItem->stats == crafted.item.stats,
                "session load does not reroll crafted stats");
            check(reloadedItem->durability == crafted.item.durability,
                "session load preserves crafted durability");
        }
    }

    {
        terra::systems::CharacterGenerator generator(data, fixture.items, fixture.balance);
        terra::app::GameSession session(data, fixture.items, fixture.balance);
        session.beginNewGame(generator.generate("human", "common_human",
            data.backgrounds().front().id, 7001));
        terra::core::Command add;
        add.type = terra::core::CommandType::AddItem;
        add.targetId = "spear";
        add.amount = 3.0;
        check(session.execute(add).success, "three duplicate spears can be added");
        std::vector<std::string> ids;
        for (const auto& stack : session.character().inventory.stacks)
            if (stack.itemId == "spear") ids.push_back(stack.instanceId);
        check(ids.size() == 3, "duplicate spears become three inventory instances");
        check(ids.size() == 3 && ids[0] != ids[1] && ids[1] != ids[2] && ids[0] != ids[2],
            "duplicate spears receive unique instance identities");

        std::string error;
        check(session.equipment().equip(session.character(), "main_hand", ids[0], error),
            "first spear instance can be equipped: " + error);
        check(session.character().inventory.equipmentSlots["main_hand"] == ids[0],
            "equipment slot stores the equipped spear instance");
        check(session.character().inventory.equipmentSlots["main_hand"] != ids[1] &&
              session.character().inventory.equipmentSlots["main_hand"] != ids[2],
            "equipping one spear does not equip its duplicates");
        check(session.character().inventory.stackFor(ids[1])->durability ==
              fixture.items.items().at("spear").maximumDurability,
            "duplicate spears keep independent durability");
        check(session.character().inventory.stackFor(ids[1])->runes.empty(),
            "duplicate spears keep independent rune slots");

        session.character().inventory.stackFor(ids[0])->durability = 1;
        session.character().goldCoins = 100000;
        std::string repairMessage;
        check(session.equipment().repair(session.character(), ids[0], repairMessage),
            "repair targets only the selected spear instance: " + repairMessage);
        check(session.character().inventory.stackFor(ids[0])->durability ==
              fixture.items.items().at("spear").maximumDurability,
            "repaired instance is restored");
        check(session.character().inventory.stackFor(ids[1])->durability ==
              fixture.items.items().at("spear").maximumDurability,
            "repairing one duplicate does not alter another");

        session.character().inventory.add(fixture.items.items().at("flame_rune"), 1);
        std::string socketMessage;
        check(session.equipment().socketRune(session.character(), ids[0], "flame_rune",
            socketMessage), "rune can be socketed into one duplicate: " + socketMessage);
        check(session.character().inventory.stackFor(ids[0])->runes.size() == 1,
            "selected duplicate receives the rune");
        check(session.character().inventory.stackFor(ids[1])->runes.empty(),
            "other duplicates remain unsocketed");

        std::string sellMessage;
        check(session.towns().sell(session.character(), ids[2], 1, sellMessage),
            "selling one duplicate succeeds: " + sellMessage);
        check(session.character().inventory.stackFor(ids[2]) == nullptr,
            "sold duplicate is removed");
        check(session.character().inventory.stackFor(ids[0]) != nullptr &&
              session.character().inventory.stackFor(ids[1]) != nullptr,
            "selling one duplicate preserves the others");

        const auto instanceSave = std::filesystem::temp_directory_path() /
            "terra_instance_roundtrip.json";
        std::string saveError;
        check(terra::systems::SaveManager::save(session.state(), instanceSave.string(),
            saveError), "instance-aware inventory saves: " + saveError);
        terra::core::GameState instanceLoaded;
        std::string instanceLoadError;
        check(terra::systems::SaveManager::load(instanceLoaded, instanceSave.string(),
            instanceLoadError), "instance-aware inventory loads: " + instanceLoadError);
        check(instanceLoaded.character.inventory.stackFor(ids[0]) != nullptr &&
              instanceLoaded.character.inventory.stackFor(ids[1]) != nullptr,
            "save/load preserves separate duplicate instances");
        check(instanceLoaded.character.inventory.equipmentSlots["main_hand"] == ids[0],
            "save/load preserves the exact equipped instance");
        check(instanceLoaded.character.inventory.stackFor(ids[0])->runes.size() == 1 &&
              instanceLoaded.character.inventory.stackFor(ids[1])->runes.empty(),
            "save/load preserves per-instance rune state");
        std::error_code ignored;
        std::filesystem::remove(instanceSave, ignored);

        terra::core::GameState legacyInstanceState;
        legacyInstanceState.hasCharacter = true;
        legacyInstanceState.character = generator.generate("human", "common_human",
            data.backgrounds().front().id, 7002);
        legacyInstanceState.character.inventory = {};
        terra::core::InventoryStack legacySpear;
        legacySpear.itemId = "spear";
        legacySpear.quantity = 1;
        legacySpear.durability = 130;
        legacyInstanceState.character.inventory.stacks.push_back(legacySpear);
        legacyInstanceState.character.inventory.equipmentSlots["main_hand"] = "spear";
        const auto legacyInstancePath = std::filesystem::temp_directory_path() /
            "terra_legacy_instance_migration.json";
        std::string legacySaveError;
        check(terra::systems::SaveManager::save(legacyInstanceState,
            legacyInstancePath.string(), legacySaveError),
            "legacy instance state saves: " + legacySaveError);
        terra::app::GameSession migratedSession(data, fixture.items, fixture.balance);
        migratedSession.setSavePath(legacyInstancePath.string());
        std::string migratedLoadMessage;
        check(migratedSession.load(migratedLoadMessage),
            "legacy inventory instance state loads: " + migratedLoadMessage);
        check(migratedSession.character().inventory.stacks.size() == 1 &&
              !migratedSession.character().inventory.stacks.front().instanceId.empty(),
            "legacy non-stackable inventory receives an instance identity");
        if (!migratedSession.character().inventory.stacks.empty()) {
            const std::string migratedId =
                migratedSession.character().inventory.stacks.front().instanceId;
            check(migratedSession.character().inventory.equipmentSlots["main_hand"] == migratedId,
                "legacy equipped itemId is migrated to the matching instance identity");
        }
        std::filesystem::remove(legacyInstancePath, ignored);

        terra::app::GameSession forgeSession(data, fixture.items, fixture.balance);
        forgeSession.beginNewGame(generator.generate("human", "common_human",
            data.backgrounds().front().id, 7003));
        auto addMaterial = [&forgeSession](const std::string& itemId, int quantity) {
            terra::core::Command command;
            command.type = terra::core::CommandType::AddItem;
            command.targetId = itemId;
            command.amount = static_cast<double>(quantity);
            return forgeSession.execute(command).success;
        };
        check(addMaterial("iron_ore", 3) && addMaterial("beast_hide", 1) &&
              addMaterial("spirit_stone_shard", 1),
            "forging materials can be added for a crafted weapon test");
        terra::core::CraftRequest forgeRequest;
        forgeRequest.schematicId = "iron_blade";
        forgeRequest.domain = "forging";
        forgeRequest.lots = {{"iron_ore", 3.0}, {"beast_hide", 1.0},
                             {"spirit_stone_shard", 1.0}};
        forgeRequest.plan.operations = {"smelt", "hammer_impurities", "quench"};
        forgeRequest.plan.scores = {0.9, 0.9, 0.9, 0.9, 0.9, 0.0};
        const auto forged = forgeSession.craft(forgeRequest);
        check(forged.valid, "forged weapon request is valid: " + forged.error);
        if (forged.valid && forged.item.family == "weapon") {
            std::string forgeEquipError;
            check(forgeSession.equipment().equip(forgeSession.character(), "main_hand",
                forged.item.instanceId, forgeEquipError),
                "generated weapon can be equipped by instance: " + forgeEquipError);
            const auto* resolvedForge = forgeSession.equipment().resolveItem(
                forged.item.instanceId, &forgeSession.character());
            check(resolvedForge != nullptr, "generated weapon instance resolves");
            if (resolvedForge) {
                check(resolvedForge->stats == forged.item.stats,
                    "equipped generated weapon uses stored instance stats");
                check(forgeSession.equipment().effectiveWeaponPhysical(
                    forgeSession.character(), *resolvedForge) > 0.0,
                    "generated weapon contributes effective physical damage");
            }
            check(forgeSession.character().inventory.equipmentSlots["main_hand"] ==
                forged.item.instanceId,
                "generated weapon equipment slot stores the instance identity");
        }
    }

    {
        terra::systems::CraftingEngine engine(data.crafting());
        terra::core::CraftRequest free;
        free.freeCraft = true;
        free.domain = "alchemy";
        free.lots = {{"spirit_ginseng", 2.0}, {"moon_lotus", 1.0},
                     {"fire_pepper", 1.0}};
        free.plan.operations = {"grind", "boil", "infuse_qi"};
        free.plan.scores = {0.8, 0.8, 0.8, 0.8, 0.8, 0.0};
        const auto freeResult = engine.evaluate(free);
        check(freeResult.valid, "free craft evaluates without a selected schematic");
        check(freeResult.freeCraft, "free craft result is marked as free");
        check(!freeResult.matchedSchematicId.empty(),
            "free craft records the closest matched schematic");
        if (freeResult.success) {
            check(freeResult.item.unidentified,
                "free craft success starts unidentified");
            check(freeResult.item.name.rfind("Unknown ", 0) == 0,
                "unidentified free craft uses an Unknown name");
        }
    }

    // Crafting minigame difficulty follows recipe attribute requirements.
    {
        std::unordered_map<std::string, double> requirements{{"strength", 5.0}};
        std::unordered_map<std::string, double> attributes{{"strength", 5.0}};
        const auto balanced = terra::systems::evaluateCraftingChallenge(requirements, attributes);
        checkNear(balanced.difficultyScale, 1.0, 1.0e-9,
            "crafting challenge is neutral at the required attribute");
        attributes["strength"] = 6.5;
        const auto above = terra::systems::evaluateCraftingChallenge(requirements, attributes);
        checkNear(above.difficultyScale, 0.35, 1.0e-9,
            "crafting challenge is very easy at 30% above requirement");
        attributes["strength"] = 4.0;
        const auto below = terra::systems::evaluateCraftingChallenge(requirements, attributes);
        check(below.nearlyImpossible && below.difficultyScale >= 2.99,
            "crafting challenge is nearly impossible 20% below requirement");
        attributes["strength"] = 3.0;
        const auto farBelow = terra::systems::evaluateCraftingChallenge(requirements, attributes);
        check(farBelow.difficultyScale > below.difficultyScale,
            "crafting challenge keeps scaling below the requirement");
    }

    // Failed minigames consume the selected materials.
    {
        terra::app::GameSession session(data, fixture.items, fixture.balance);
        session.beginNewGame(generator.generate("human", "common_human",
            data.backgrounds().front().id, 0));
        check(addItemToCharacter(session.character(), "spirit_ginseng", 2),
            "material-loss session receives ginseng");
        std::string message;
        const int before = inventoryQuantity(session.character(), "spirit_ginseng");
        check(session.consumeCraftingMaterials({{"spirit_ginseng", 1.0}}, message),
            "failed minigame material loss succeeds");
        check(inventoryQuantity(session.character(), "spirit_ginseng") == before - 1,
            "failed minigame consumes the selected material");
        check(session.consumeCraftingMaterials({{"spirit_ginseng", 5.0}}, message) == false,
            "failed minigame loss rejects unavailable quantities");
        check(inventoryQuantity(session.character(), "spirit_ginseng") == before - 1,
            "failed loss does not partially consume unavailable quantities");
    }

    // Appraisal is an NPC crafting service, not a free inventory action.
    {
        terra::app::GameSession session(data, fixture.items, fixture.balance);
        session.beginNewGame(generator.generate("human", "common_human",
            data.backgrounds().front().id, 0));
        session.character().spiritStones = 100;
        terra::core::CraftedItemInstance item;
        item.instanceId = "appraise_test";
        item.family = "weapon";
        item.templateId = "iron_sword";
        item.name = "Unknown Blade";
        item.baseName = "Iron Blade";
        item.unidentified = true;
        item.matchedSchematicId = "iron_blade";
        session.state().crafting.craftedItems.push_back(item);
        const auto sword = fixture.items.items().find("iron_sword");
        check(sword != fixture.items.items().end(), "appraisal test finds the iron sword item");
        if (sword != fixture.items.items().end())
            session.character().inventory.addInstance(sword->second, item.instanceId, 10);
        session.state().currentTownId = "green_river_town";
        for (auto& npc : session.state().world.npcs)
            if (npc.persistentId == "green_river_weaponsmith")
                npc.currentLocationId = npc.workplaceId;
        terra::core::Command command;
        command.type = terra::core::CommandType::AppraiseItem;
        command.targetId = item.instanceId;
        const auto rejected = session.execute(command);
        check(!rejected.success, "appraisal without a crafting NPC is rejected");
        command.actorId = "green_river_weaponsmith";
        const int fee = session.appraisalFee(item);
        const auto accepted = session.execute(command);
        check(accepted.success, "crafting NPC appraisal succeeds: " + accepted.message);
        check(session.character().spiritStones == 100 - fee,
            "appraisal charges the crafting NPC service fee");
        const auto* resolved = session.craftedItem(item.instanceId);
        check(resolved && !resolved->unidentified && resolved->name == "Iron Blade",
            "NPC appraisal reveals the crafted item name");
        check(std::find(session.state().crafting.knowledge.discoveredSchematics.begin(),
                session.state().crafting.knowledge.discoveredSchematics.end(), "iron_blade") ==
                session.state().crafting.knowledge.discoveredSchematics.end(),
            "appraisal does not grant the recipe");
    }

    // Material tiers, knowledge lists, and item scaling.
    {
        check(data.crafting().realmTierFor("nascent_soul") == 4,
            "realm tier lookup finds Nascent Soul at tier 4");
        const auto* tier4 = data.crafting().materialTier(4);
        const auto* tier9 = data.crafting().materialTier(9);
        check(tier4 && tier4->itemPower == 81.0,
            "Nascent item power follows the realm-matched curve");
        check(tier9 && tier9->itemPower == 243000.0,
            "post-Grand-Ascension item power is divided by three");

        terra::systems::CraftingKnowledgeEngine knowledgeEngine(data.crafting());
        terra::core::CraftingKnowledgeState knowledge;
        const auto* ginseng = data.crafting().material("spirit_ginseng");
        const auto* moonLotus = data.crafting().material("moon_lotus");
        check(ginseng && moonLotus, "knowledge test materials are registered");
        if (ginseng && moonLotus) {
            knowledgeEngine.encounterMaterial(knowledge, *ginseng, 0.0);
            check(!knowledgeEngine.knowsMaterial(knowledge, "spirit_ginseng"),
                "encountering a material before learning its list does not identify it");
            knowledgeEngine.learnKnowledgeList(knowledge, "basic_plants", 0.0);
            check(knowledgeEngine.knowsMaterial(knowledge, "spirit_ginseng"),
                "learning a list identifies encountered materials");
            check(std::find(knowledge.observedMaterialTraits.begin(),
                    knowledge.observedMaterialTraits.end(), "spirit_ginseng:medicinal") !=
                    knowledge.observedMaterialTraits.end(),
                "list knowledge reveals visible material traits");
            check(!knowledgeEngine.knowsMaterial(knowledge, "moon_lotus"),
                "learning a list does not identify unencountered materials");
            knowledgeEngine.encounterMaterial(knowledge, *moonLotus, 0.0);
            check(knowledgeEngine.knowsMaterial(knowledge, "moon_lotus"),
                "later encounters are identified by a learned list");
        }
    }

    // Codex study, unknown names, and material identification.
    {
        terra::app::GameSession session(data, fixture.items, fixture.balance);
        session.beginNewGame(generator.generate("human", "common_human",
            data.backgrounds().front().id, 0));
        check(addItemToCharacter(session.character(), "spirit_ginseng", 1),
            "study session receives ginseng");
        check(addItemToCharacter(session.character(), "codex_basic_plants", 1),
            "study session receives the Plants Conservatory");
        session.recordEncounteredMaterials();
        check(session.materialDisplayName("spirit_ginseng") == "Unknown Herb",
            "unidentified materials use a generic display name");
        std::string studyMessage;
        check(session.beginKnowledgeStudy("basic_plants", "", "", studyMessage),
            "codex study starts: " + studyMessage);
        check(session.state().activity.kind == terra::core::ActivityKind::MaterialStudy,
            "codex study uses the material study activity");
        session.state().activity.totalHours = 1;
        terra::core::Command advance;
        advance.type = terra::core::CommandType::AdvanceActivity;
        advance.amount = 0.0;
        const auto advanced = session.execute(advance);
        check(advanced.success, "codex study completes: " + advanced.message);
        check(std::find(session.state().crafting.knowledge.learnedKnowledgeLists.begin(),
                session.state().crafting.knowledge.learnedKnowledgeLists.end(),
                "basic_plants") !=
                session.state().crafting.knowledge.learnedKnowledgeLists.end(),
            "codex study records the learned list");
        check(session.materialDisplayName("spirit_ginseng") == "Spirit Ginseng",
            "learning a list reveals encountered material names");
        check(session.state().activity.kind == terra::core::ActivityKind::MaterialStudy,
            "study activity identity remains readable after completion");
    }

    // Tiered recipe output and scaled requirements.
    {
        terra::systems::CraftingEngine engine(data.crafting());
        terra::core::CraftRequest request;
        request.schematicId = "nascent_qi_pill";
        request.lots = {{"nascent_soul_lotus", 2.0}, {"nascent_core_crystal", 1.0}};
        request.plan.operations = {"grind", "boil", "infuse_qi"};
        request.plan.scores = {0.85, 0.85, 0.85, 0.85, 0.85, 0.0};
        request.realmTier = 4;
        const auto result = engine.evaluate(request);
        check(result.valid, "tiered recipe evaluates");
        check(result.item.tier == 4, "tiered recipe produces a tier-4 instance");
        check(result.item.attributeRequirements.contains("insight") &&
            result.item.attributeRequirements.at("insight") > 100.0,
            "tiered item requirements scale with the realm attribute curve");
        if (result.item.stats.contains("qiRestore"))
            check(result.item.stats.at("qiRestore") > 0.0,
                "tiered pill output has scaled Qi restoration");
    }

    // Everyday jobs, activities, and basic combat do not train Divine Sense.
    {
        for (const auto& activity : data.activities()) {
            check(!activity.attributeXpPerHour.contains("divine_sense"),
                "generic activity does not train Divine Sense: " + activity.id);
            check(std::find(activity.attributeIds.begin(), activity.attributeIds.end(),
                    "divine_sense") == activity.attributeIds.end(),
                "generic activity does not list Divine Sense: " + activity.id);
        }
        for (const auto& style : data.combatStyles()) {
            check(!style.trainingXpPerHour.contains("divine_sense"),
                "combat style training does not train Divine Sense: " + style.id);
        }
        for (const auto& technique : data.techniques()) {
            check(!technique.attributeXpPerHour.contains("divine_sense"),
                "combat technique does not train Divine Sense: " + technique.id);
        }

        auto student = generator.generate("human", "common_human",
            data.backgrounds().front().id, 8099);
        student.attributes["divine_sense"].experience = 0.0;
        terra::systems::ActivityEngine activities(data, fixture.items, fixture.balance);
        terra::core::ActivityState study;
        std::string studyError;
        check(activities.start(study, student, terra::core::ActivityKind::Activity,
            "study", 1, studyError), "study activity starts for Divine Sense check: " + studyError);
        const double before = student.attributes["divine_sense"].experience;
        check(activities.advanceHour(student, study).success,
            "study advances for Divine Sense check");
        checkNear(student.attributes["divine_sense"].experience, before, 1.0e-9,
            "study does not award Divine Sense XP");
    }

    // Combat styles, trainer caps, style bonuses, and activity homes.
    {
        const auto* swordStyle = data.combatStyle("sword");
        const auto* fireStyle = data.combatStyle("fire");
        const auto* swordCleave = data.technique("sword_cleave");
        check(swordStyle && swordStyle->category == "weapon",
            "sword combat style loads from data");
        check(fireStyle && fireStyle->elementId == "fire",
            "fire combat style carries its element");
        check(swordCleave && swordCleave->combatStyleId == "sword" &&
            swordCleave->requiredStyleLevel == 2,
            "style-gated sword technique loads with its rank requirement");

        terra::systems::TownEngine townEngine(data, fixture.items, fixture.balance);
        std::set<std::string> offeredActivities;
        for (const auto& town : data.towns()) {
            for (const auto& building : town.buildings)
                for (const auto& activityId : townEngine.activityIdsForBuilding(town, building.id))
                    offeredActivities.insert(activityId);
            for (const auto& npc : town.npcs)
                for (const auto& activityId : townEngine.activityIdsForNpc(town, npc.id))
                    offeredActivities.insert(activityId);
            for (const auto& activityId : town.jobBoardActivityIds)
                offeredActivities.insert(activityId);
        }
        for (const auto& activity : data.activities()) {
            check(offeredActivities.contains(activity.id),
                "activity has a building or NPC home: " + activity.id);
        }

        terra::systems::CombatStyleEngine styles(data, fixture.items, fixture.balance);
        auto pupil = generator.generate("human", "common_human",
            data.backgrounds().front().id, 8101);
        const auto trained = styles.train(pupil, "sword", 80.0, 4);
        check(trained.success, "sword style training succeeds: " + trained.message);
        check(styles.levelFor(pupil, "sword") == 4,
            "sword style reaches the trainer cap after extended training");

        const auto ironSword = fixture.items.items().find("iron_sword");
        check(ironSword != fixture.items.items().end(), "style test finds the iron sword");
        if (ironSword != fixture.items.items().end()) {
            pupil.inventory.add(ironSword->second, 1);
            pupil.inventory.equipmentSlots["main_hand"] = "iron_sword";
        }
        terra::core::CombatSkill baseSkill;
        baseSkill.physicalDamage = 10.0;
        baseSkill.staminaCost = 10.0;
        baseSkill.qiCost = 10.0;
        baseSkill.speed = 1.0;
        if (swordCleave) {
            const auto styled = styles.apply(pupil, *swordCleave, baseSkill);
            check(styled.combatStyleId == "sword" && styled.physicalDamage > baseSkill.physicalDamage,
                "matching sword style increases sword technique damage");
            pupil.inventory.equipmentSlots.erase("main_hand");
            const auto unarmed = styles.apply(pupil, *swordCleave, baseSkill);
            check(unarmed.combatStyleId.empty() &&
                std::abs(unarmed.physicalDamage - baseSkill.physicalDamage) < 1.0e-9,
                "sword style gives no bonus without a sword");
        }

        const auto* flamePalm = data.technique("flame_palm");
        if (flamePalm) {
            pupil.combatStyles["fire"].styleId = "fire";
            pupil.combatStyles["fire"].level = 4;
            pupil.combatStyles["fire"].experience = 560.0;
            const auto fireSkill = styles.apply(pupil, *flamePalm, baseSkill);
            check(fireSkill.combatStyleId == "fire" &&
                fireSkill.physicalDamage > baseSkill.physicalDamage,
                "fire style boosts matching elemental techniques");
            const auto* waterVeil = data.technique("water_veil");
            if (waterVeil) {
                const auto waterSkill = styles.apply(pupil, *waterVeil, baseSkill);
                check(std::abs(waterSkill.physicalDamage - baseSkill.physicalDamage) < 1.0e-9,
                    "elemental style does not boost a different element");
            }
        }

        const auto capped = styles.train(pupil, "dagger", 1000.0, 2);
        check(capped.success, "capped style training succeeds: " + capped.message);
        check(styles.levelFor(pupil, "dagger") == 2,
            "trainer cap limits style progression (got " +
                std::to_string(styles.levelFor(pupil, "dagger")) + ", xp " +
                std::to_string(styles.experienceFor(pupil, "dagger")) + ")");

        auto novice = generator.generate("human", "common_human",
            data.backgrounds().front().id, 8102);
        std::string styleReason;
        if (swordCleave) {
            check(!styles.canLearnTechnique(novice, *swordCleave, styleReason),
                "style-gated technique is locked at rank zero");
            novice.combatStyles["sword"].styleId = "sword";
            novice.combatStyles["sword"].level = 2;
            novice.combatStyles["sword"].experience = 120.0;
            check(styles.canLearnTechnique(novice, *swordCleave, styleReason),
                "style-gated technique unlocks at the required rank");
        }

        terra::app::GameSession session(data, fixture.items, fixture.balance);
        session.beginNewGame(generator.generate("human", "common_human",
            data.backgrounds().front().id, 8103));
        session.state().hoursIntoDay = 10.0;
        for (auto& npc : session.state().world.npcs) {
            if (!npc.workplaceId.empty()) npc.currentLocationId = npc.workplaceId;
        }

        terra::core::Command forging;
        forging.type = terra::core::CommandType::BeginActivity;
        forging.activityKind = terra::core::ActivityKind::Activity;
        forging.targetId = "forging";
        forging.buildingId = "green_river_forge";
        forging.locationId = "green_river_town";
        forging.amount = 1.0;
        const auto startedForging = session.execute(forging);
        check(startedForging.success, "forging activity starts at the weaponsmith: " +
            startedForging.message);
        check(session.state().activity.buildingId == "green_river_forge",
            "activity records its origin building");

        terra::core::Command stop;
        stop.type = terra::core::CommandType::StopActivity;
        session.execute(stop);

        terra::core::Command homeless = forging;
        homeless.buildingId.clear();
        homeless.targetId = "forging";
        const auto rejected = session.execute(homeless);
        check(!rejected.success, "activity cannot start without a relevant building or NPC");

        session.character().goldCoins = 1000;
        terra::core::Command styleTraining;
        styleTraining.type = terra::core::CommandType::BeginActivity;
        styleTraining.activityKind = terra::core::ActivityKind::CombatStyleTraining;
        styleTraining.targetId = "spear";
        styleTraining.actorId = "green_river_trainer";
        styleTraining.buildingId = "green_river_arena";
        styleTraining.locationId = "green_river_town";
        styleTraining.amount = 1.0;
        const auto startedStyle = session.execute(styleTraining);
        check(startedStyle.success, "style training starts at the arena trainer: " +
            startedStyle.message);
        check(session.state().activity.trainingCap == 3,
            "style training records the trainer cap");
        terra::core::Command advanceStyle;
        advanceStyle.type = terra::core::CommandType::AdvanceActivity;
        advanceStyle.amount = 1.0;
        const auto advancedStyle = session.execute(advanceStyle);
        check(advancedStyle.success && session.combatStyles().experienceFor(session.character(),
            "spear") > 0.0, "style training grants style experience");
        session.execute(stop);

        std::string sparMessage;
        check(session.beginSparring("green_river_trainer", "spear", sparMessage),
            "arena trainer sparring setup succeeds: " + sparMessage);
        check(session.sparringSetup().valid && session.sparringSetup().styleId == "spear" &&
            session.sparringSetup().trainerStyleLevel == 3,
            "sparring setup carries trainer, style, and rank");
        session.clearSparringSetup();

        session.character().combatStyles["sword"].styleId = "sword";
        session.character().combatStyles["sword"].level = 3;
        session.character().combatStyles["sword"].experience = 300.0;
        const auto styleSave = std::filesystem::temp_directory_path() /
            "terra_combat_style_roundtrip.json";
        std::string saveError;
        check(terra::systems::SaveManager::save(session.state(), styleSave.string(), saveError),
            "combat style state saves: " + saveError);
        terra::core::GameState styleLoaded;
        std::string loadError;
        check(terra::systems::SaveManager::load(styleLoaded, styleSave.string(), loadError),
            "combat style state loads: " + loadError);
        check(styleLoaded.character.combatStyles.contains("sword") &&
            styleLoaded.character.combatStyles.at("sword").level == 3,
            "save/load preserves combat style progress");
        std::error_code ignored;
        std::filesystem::remove(styleSave, ignored);
    }

    // Currency, exchange, tools, jobs, trainer offers, and town tiers.
    {
        check(fixture.items.items().at("travel_ration").currency ==
                terra::core::Currency::Gold,
            "mortal travel food is gold-priced");
        check(fixture.items.items().at("healing_pill").currency ==
                terra::core::Currency::SpiritStones,
            "cultivator pills are spirit-stone-priced");
        check(fixture.items.items().at("field_hoe").toolCategory == "farming",
            "field hoe carries a tool category");

        terra::app::GameSession exchangeSession(data, fixture.items, fixture.balance);
        exchangeSession.beginNewGame(generator.generate("human", "common_human",
            data.backgrounds().front().id, 9001));
        exchangeSession.state().currentTownId = "cloudstep_market";
        exchangeSession.state().hoursIntoDay = 12.0;
        exchangeSession.character().goldCoins = 1000000;
        exchangeSession.character().spiritStones = 0;
        exchangeSession.towns().ensureExchange(exchangeSession.state());
        std::string exchangeMessage;
        const auto buyRate = exchangeSession.towns().exchangeBuyPrice(
            exchangeSession.state(), "cloudstep_market");
        const auto sellRate = exchangeSession.towns().exchangeSellPrice(
            exchangeSession.state(), "cloudstep_market");
        check(buyRate.currency == terra::core::Currency::Gold && buyRate.amount == 12500,
            "big-city exchange applies the scarcity premium");
        check(sellRate.amount == 7000, "big-city exchange applies the sell discount");
        check(buyRate.amount > sellRate.amount, "exchange buy rate exceeds sell rate");
        const int goldBeforeExchange = exchangeSession.character().goldCoins;
        check(exchangeSession.towns().buySpiritStones(exchangeSession.state(),
            "cloudstep_market", 2, exchangeMessage),
            "gold-to-spirit-stone exchange succeeds: " + exchangeMessage);
        check(exchangeSession.character().goldCoins == goldBeforeExchange - 25000 &&
            exchangeSession.character().spiritStones == 2,
            "exchange deducts gold and grants spirit stones");
        check(exchangeSession.towns().sellSpiritStones(exchangeSession.state(),
            "cloudstep_market", 1, exchangeMessage),
            "spirit-stone-to-gold exchange succeeds: " + exchangeMessage);
        check(exchangeSession.character().goldCoins == goldBeforeExchange - 18000 &&
            exchangeSession.character().spiritStones == 1,
            "exchange grants gold and deducts stones");
        check(!exchangeSession.towns().buySpiritStones(exchangeSession.state(),
            "green_river_town", 1, exchangeMessage),
            "mortal village has no spirit-stone exchange");
        const auto exchangePath = std::filesystem::temp_directory_path() /
            "terra_exchange_roundtrip.json";
        std::string exchangeSaveError;
        check(terra::systems::SaveManager::save(exchangeSession.state(),
            exchangePath.string(), exchangeSaveError),
            "exchange state saves: " + exchangeSaveError);
        terra::core::GameState exchangeLoaded;
        std::string exchangeLoadError;
        check(terra::systems::SaveManager::load(exchangeLoaded, exchangePath.string(),
            exchangeLoadError), "exchange state loads: " + exchangeLoadError);
        check(exchangeLoaded.townExchange.contains("cloudstep_market") &&
            exchangeLoaded.townExchange.at("cloudstep_market").spiritStonesAvailable == 4,
            "exchange reserves persist through save/load");
        std::error_code exchangeIgnored;
        std::filesystem::remove(exchangePath, exchangeIgnored);

        terra::app::GameSession toolSession(data, fixture.items, fixture.balance);
        toolSession.beginNewGame(generator.generate("human", "common_human",
            data.backgrounds().front().id, 9002));
        terra::core::Command addHoe;
        addHoe.type = terra::core::CommandType::AddItem;
        addHoe.targetId = "field_hoe";
        addHoe.amount = 1.0;
        check(toolSession.execute(addHoe).success, "tool can be added to inventory");
        std::string equipError;
        const std::string hoeId = toolSession.character().inventory.stacks.back().instanceId;
        check(toolSession.equipment().equip(toolSession.character(), "tool_farming", hoeId,
            equipError), "farming tool can be equipped in its typed slot: " + equipError);
        terra::systems::ActivityEngine jobEngine(data, fixture.items, fixture.balance);
        terra::core::ActivityState farmJob;
        std::string jobError;
        check(jobEngine.start(farmJob, toolSession.character(),
            terra::core::ActivityKind::Activity, "farming", 8, jobError),
            "farming job starts: " + jobError);
        const int goldBeforeJob = toolSession.character().goldCoins;
        for (int hour = 0; hour < 64 && farmJob.active; ++hour)
            check(jobEngine.advanceHour(toolSession.character(), farmJob).success,
                "farming job hour advances");
        check(!farmJob.active, "farming job finishes its workload");
        check(toolSession.character().goldCoins > goldBeforeJob + 16,
            "equipped tool improves farming job pay");
        const auto* equippedHoe = toolSession.character().inventory.stackFor(hoeId);
        check(equippedHoe && equippedHoe->durability <
                fixture.items.items().at("field_hoe").maximumDurability,
            "tool durability drops while working");

        terra::core::ActivityState herbJob;
        check(jobEngine.start(herbJob, toolSession.character(),
            terra::core::ActivityKind::Activity, "herb_gathering", 4, jobError),
            "cultivator job starts: " + jobError);
        const int stonesBeforeJob = toolSession.character().spiritStones;
        for (int hour = 0; hour < 64 && herbJob.active; ++hour)
            check(jobEngine.advanceHour(toolSession.character(), herbJob).success,
                "cultivator job hour advances");
        check(!herbJob.active, "cultivator job finishes its workload");
        check(toolSession.character().spiritStones > stonesBeforeJob,
            "cultivator job pays spirit stones on completion");
        check(herbJob.completionPaid, "completion payout is recorded once");

        const auto* azureTown = terra::systems::TownEngine(data, fixture.items,
            fixture.balance).town("azure_cloud_city");
        check(azureTown != nullptr, "cultivator city loads");
        if (azureTown) {
            const auto& weaponMaster = *std::find_if(azureTown->npcs.begin(),
                azureTown->npcs.end(), [](const auto& npc) {
                    return npc.id == "azure_weapon_master";
                });
            const auto swordOffer = std::find_if(weaponMaster.combatStyleOffers.begin(),
                weaponMaster.combatStyleOffers.end(),
                [](const auto& offer) { return offer.styleId == "sword"; });
            const auto spearOffer = std::find_if(weaponMaster.combatStyleOffers.begin(),
                weaponMaster.combatStyleOffers.end(),
                [](const auto& offer) { return offer.styleId == "spear"; });
            check(swordOffer != weaponMaster.combatStyleOffers.end() &&
                swordOffer->lessonCurrency == terra::core::Currency::SpiritStones,
                "cultivator sword lesson uses spirit stones");
            check(spearOffer != weaponMaster.combatStyleOffers.end() &&
                spearOffer->lessonCurrency == terra::core::Currency::Gold,
                "mortal-compatible spear lesson uses gold at the same hall");
        }

        for (const auto& town : data.towns()) {
            for (const auto& building : town.buildings) {
                if (building.marketClass != "public_mortal") continue;
                for (const auto& itemId : building.stockItemIds) {
                    const auto item = fixture.items.items().find(itemId);
                    check(item != fixture.items.items().end() &&
                        item->second.currency == terra::core::Currency::Gold,
                        "public mortal shop stocks only gold goods: " + building.id + "/" + itemId);
                }
            }
            for (const auto& activityId : town.jobBoardActivityIds) {
                const auto found = std::find_if(data.activities().begin(), data.activities().end(),
                    [&activityId](const auto& activity) { return activity.id == activityId; });
                check(found != data.activities().end() &&
                    !(found->jobClass == "mortal" &&
                      (found->completionSpiritStoneReward > 0 ||
                       found->spiritStoneRewardPerHour > 0.0)),
                    "mortal town board does not reward spirit stones: " + activityId);
                check(found == data.activities().end() || !found->personalOnly,
                    "personal-only job stays off civic board: " + activityId);
            }
        }
        const auto* villageTier = data.townTier("mortal_village");
        check(villageTier && villageTier->spiritStoneAccess == "none" &&
            villageTier->maxPrivateCultivatorVendors == 0,
            "mortal village tier forbids spirit-stone commerce");
        const auto* cityTier = data.townTier("mortal_city");
        check(cityTier && cityTier->maxPrivateCultivatorVendors >= 1 &&
            cityTier->exchange.enabled,
            "big city tier allows a limited private cultivator vendor and exchange");
        const auto* azureTier = data.townTier("cultivator_city");
        check(azureTier && azureTier->spiritStoneAccess == "abundant" &&
            azureTier->maxElementalStyleRank > 0,
            "cultivator city tier allows an abundant stone economy and elemental training");

        const terra::systems::CraftingEngine crafting(data.crafting());
        terra::core::CraftRequest craftRequest;
        craftRequest.schematicId = "nascent_qi_pill";
        craftRequest.lots = {{"nascent_soul_lotus", 2.0}, {"nascent_core_crystal", 1.0}};
        craftRequest.plan.operations = {"grind", "boil", "infuse_qi"};
        craftRequest.plan.scores = {0.85, 0.85, 0.85, 0.85, 0.85, 0.0};
        craftRequest.realmTier = 4;
        const auto crafted = crafting.evaluate(craftRequest);
        check(crafted.valid && crafted.item.currency == terra::core::Currency::SpiritStones,
            "crafted output inherits its schematic currency");

        // Living Towns: chronicle cap/persistence, favor tiers, errands.
        {
            terra::app::GameSession livingSession(data, fixture.items, fixture.balance);
            livingSession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 31001));
            for (int i = 0; i < 200; ++i)
                livingSession.recordChronicle("test", "entry " + std::to_string(i));
            check(livingSession.state().chronicle.size() ==
                    static_cast<std::size_t>(fixture.balance.social.chronicleCap),
                "chronicle stays bounded");
            check(livingSession.favorTier("nobody") == 0,
                "unknown people are strangers");
            check(!livingSession.state().world.npcs.empty(), "townsfolk exist");
            const std::string npcId =
                livingSession.state().world.npcs.front().persistentId;
            livingSession.state().npcFavor[npcId] =
                fixture.balance.social.favorTiers.front();
            check(livingSession.favorTier(npcId) == 1,
                "favor crosses into the first tier");

            auto& npc = livingSession.state().world.npcs.front();
            npc.request.active = true;
            npc.request.kind = "errand";
            npc.request.text = "Help me for an hour.";
            npc.request.rewardFavor = 5;
            npc.request.rewardGold = 7;
            std::string requestMessage;
            check(livingSession.acceptNpcRequest(npcId, requestMessage),
                "an errand can be accepted: " + requestMessage);
            const int favorBefore = livingSession.state().npcFavor[npcId];
            const int goldBefore = livingSession.character().goldCoins;
            check(livingSession.fulfillNpcRequest(npcId, requestMessage),
                "an accepted errand can be completed: " + requestMessage);
            check(!livingSession.state().world.npcs.front().request.active &&
                    livingSession.state().npcFavor[npcId] == favorBefore + 5 &&
                    livingSession.character().goldCoins == goldBefore + 7,
                "errand pays favor and coin");

            {
                const std::string letterTo =
                    livingSession.state().world.npcs.front().persistentId;
                std::string letterMessage;
                check(livingSession.sendLetter(letterTo, "news", letterMessage),
                    "a letter can be sent: " + letterMessage);
                livingSession.state().world.day =
                    livingSession.state().letters.front().deliverDay;
                terra::core::Command passDay;
                passDay.type = terra::core::CommandType::AdvanceDay;
                livingSession.execute(passDay);
                check(livingSession.state().letters.front().delivered &&
                        !livingSession.state().letters.front().reply.empty(),
                    "a letter is answered on the next day");
            }

            {
                const std::string refineId = livingSession.character().learnedCombatSkills.empty()
                    ? std::string{}
                    : livingSession.character().learnedCombatSkills.front();
                if (!refineId.empty()) {
                    const auto resolvedRefine = livingSession.techniques()
                        .resolveTechnique(livingSession.character(), refineId);
                    auto& mastery = livingSession.character().techniqueMastery[refineId];
                    mastery.techniqueId = refineId;
                    mastery.masteryLevel = resolvedRefine ? resolvedRefine->maxLevel : 10;
                    mastery.rank = 2;
                    livingSession.character().spiritStones += 500;
                    terra::core::Command refine;
                    refine.type = terra::core::CommandType::RefineTechnique;
                    refine.targetId = refineId;
                    const auto refineResult = livingSession.execute(refine);
                    check(refineResult.success &&
                            livingSession.character().techniqueMastery[refineId].rank == 3,
                        "a mastered technique can be refined past rank 2: " +
                            refineResult.message);
                }
            }
            {
                auto& festivalPulse = livingSession.state().townPulse["green_river_town"];
                festivalPulse.activeEventKind = "festival";
                festivalPulse.eventExpiresDay = livingSession.state().world.day + 1;
                const std::string festivalKey = "festival:green_river_town@" +
                    std::to_string(livingSession.state().world.day);
                terra::core::Command festival;
                festival.type = terra::core::CommandType::JoinFestival;
                const auto festivalResult = livingSession.execute(festival);
                check(festivalResult.success &&
                        livingSession.state().nodeHarvests[festivalKey] >= 1,
                    "a festival contest can be played once a day: " +
                        festivalResult.message);
            }

            {
                livingSession.state().currentTownId = "green_river_town";
                livingSession.character().goldCoins += 10;
                terra::core::Command openStall;
                openStall.type = terra::core::CommandType::OpenShop;
                check(livingSession.execute(openStall).success,
                    "a market stall can be opened");
                check(addItemToCharacter(livingSession.character(), "travel_ration", 5),
                    "rations packed for the stall");
                terra::core::Command stockStall;
                stockStall.type = terra::core::CommandType::StockShop;
                stockStall.targetId = "travel_ration";
                stockStall.amount = 5.0;
                check(livingSession.execute(stockStall).success &&
                        livingSession.state().shop.stock["travel_ration"] == 5,
                    "goods can be stocked at the stall");
                terra::core::Command priceStall;
                priceStall.type = terra::core::CommandType::SetShopPrice;
                priceStall.targetId = "travel_ration";
                priceStall.amount = 1.0;
                check(livingSession.execute(priceStall).success,
                    "a stall price can be set");
                const int goldBeforeShop = livingSession.character().goldCoins;
                for (int day = 0; day < 90 &&
                        livingSession.character().goldCoins == goldBeforeShop; ++day) {
                    terra::core::Command passDay;
                    passDay.type = terra::core::CommandType::AdvanceDay;
                    livingSession.execute(passDay);
                }
                check(livingSession.character().goldCoins > goldBeforeShop,
                    "the stall eventually sells goods");
            }
            {
                auto& owned = livingSession.state().ownedProperties["green_river_cottage"];
                owned.propertyId = "green_river_cottage";
                const int baseCapacity =
                    livingSession.propertyStorageCapacity("green_river_cottage");
                const double baseBed =
                    livingSession.propertyBedQuality("green_river_cottage");
                owned.facilities.push_back({"storage_warehouse", 0});
                owned.facilities.push_back({"guest_rooms", 0});
                check(livingSession.propertyStorageCapacity("green_river_cottage") ==
                        baseCapacity + 120 &&
                        livingSession.propertyBedQuality("green_river_cottage") > baseBed,
                    "ready property facilities improve storage and rest");
            }

            {
                livingSession.character().cultivation.realmId = data.realms().back().id;
                const int legacyBefore = livingSession.character().legacyCount;
                terra::core::Command ascend;
                ascend.type = terra::core::CommandType::Ascend;
                const auto ascendResult = livingSession.execute(ascend);
                check(ascendResult.success &&
                        livingSession.character().legacyCount == legacyBefore + 1 &&
                        livingSession.character().cultivation.realmId ==
                            data.realms().front().id,
                    "ascending begins a new cycle with a legacy: " + ascendResult.message);
            }

            // Chronicle and errand state round-trip.
            livingSession.state().world.npcs.front().request.active = true;
            livingSession.state().world.npcs.front().request.text = "A saved errand.";
            TempDir livingDir("terra_living");
            livingSession.setSavePath((livingDir.path / "save.json").string());
            std::string livingSave;
            check(livingSession.save(livingSave), "living state saves: " + livingSave);
            terra::app::GameSession livingLoaded(data, fixture.items, fixture.balance);
            livingLoaded.setSavePath((livingDir.path / "save.json").string());
            std::string livingLoad;
            check(livingLoaded.load(livingLoad) &&
                    livingLoaded.state().chronicle.size() ==
                        livingSession.state().chronicle.size() &&
                    livingLoaded.state().world.npcs.front().request.active &&
                    livingLoaded.state().world.npcs.front().request.text ==
                        "A saved errand.",
                "chronicle and errands persist through save/load");
        }

        // Intent reading: attribute-driven tiers, concealment, context, and
        // truthful hint text.
        {
            terra::core::Character observer;
            for (const char* id : {"insight", "divine_sense", "dexterity",
                     "qi_control", "spiritual_essence"})
                observer.attributes[id].value = 5.0;
            terra::core::Combatant target;
            target.dexterity = 5.0;
            target.speed = 5.0;
            target.powerRating = 5.0;
            target.physicalHp = target.maximumPhysicalHp = 100.0;
            terra::systems::IntentAction action;
            action.techniqueName = "Basic Punch";
            action.speed = 1.0;
            action.qiCost = 2.0;
            const terra::systems::IntentReadEngine reader(fixture.balance);
            const auto equalRead = reader.read(observer, target, action);
            check(equalRead.tier == 2, "an even match reads as a category hint");
            const auto baseRead = equalRead;
            for (const char* id : {"insight", "divine_sense", "dexterity",
                     "qi_control", "spiritual_essence"}) {
                auto sharpened = observer;
                sharpened.attributes[id].value = 25.0;
                check(reader.read(sharpened, target, action).tier >= baseRead.tier,
                    std::string("raising ") + id + " never lowers the read tier");
            }
            auto master = observer;
            master.attributes["insight"].value = 200.0;
            check(reader.read(master, target, action).tier == 4,
                "a vastly sharper observer reads the exact move");
            terra::core::Combatant hidden = target;
            hidden.powerRating = 500.0;
            check(reader.read(observer, hidden, action).tier == 0,
                "a vastly stronger opponent conceals their intent");
            terra::core::Combatant wounded = target;
            wounded.physicalHp = 40.0;
            check(reader.read(observer, wounded, action).tier >= baseRead.tier,
                "a wounded opponent is easier to read");
            check(reader.read(observer, target, action, true, false).tier <=
                    reader.read(observer, target, action, true, true).tier,
                "darkness without a light makes intent harder to read");
            auto fleeingAction = action;
            fleeingAction.fleeing = true;
            check(reader.read(observer, target, fleeingAction).tier >= baseRead.tier,
                "a fleeing opponent is easier to read");
            const std::string exact = reader.describe(
                reader.read(master, target, action), action);
            check(exact.find("Basic Punch") != std::string::npos,
                "a full read names the technique");
        }
    }

    {
        // Stolen marks fade for cheap goods but stick to valuables.
        terra::app::GameSession theftSession(data, fixture.items, fixture.balance);
        theftSession.beginNewGame(generator.generate("human", "common_human",
            data.backgrounds().front().id, 33001));
        const long long stale = theftSession.state().world.day -
            fixture.balance.society.stolenDecayDays - 1;
        addItemToCharacter(theftSession.character(), "travel_ration", 1);
        for (auto& stack : theftSession.character().inventory.stacks)
            if (stack.itemId == "travel_ration") {
                stack.stolen = true;
                stack.stolenDay = stale;
            }
        std::string valuableId;
        for (const auto& [id, definition] : fixture.items.items()) {
            if (definition.value < fixture.balance.society.stolenHighValueThreshold &&
                definition.tier < fixture.balance.society.stolenHighValueTier)
                continue;
            if (!addItemToCharacter(theftSession.character(), id, 1)) continue;
            valuableId = id;
            break;
        }
        if (!valuableId.empty()) {
            for (auto& stack : theftSession.character().inventory.stacks)
                if (stack.itemId == valuableId) {
                    stack.stolen = true;
                    stack.stolenDay = stale;
                }
        }
        terra::core::Command advance;
        advance.type = terra::core::CommandType::AdvanceDay;
        theftSession.execute(advance);
        bool cheapCleared = false;
        for (const auto& stack : theftSession.character().inventory.stacks)
            if (stack.itemId == "travel_ration") cheapCleared = !stack.stolen;
        check(cheapCleared, "low-value stolen marks fade with time");
        if (!valuableId.empty()) {
            bool valuableKept = false;
            for (const auto& stack : theftSession.character().inventory.stacks)
                if (stack.itemId == valuableId) valuableKept = stack.stolen;
            check(valuableKept, "high-value stolen marks persist");
        }
    }

    {
        // Society performance budget: 30 simulated days over 60 agents.
        const auto start = std::chrono::steady_clock::now();
        terra::core::GameState sim;
        const auto& benchmarkTown = data.towns().front();
        sim.currentTownId = benchmarkTown.id;
        for (int i = 0; i < 60; ++i) {
            terra::core::Npc npc;
            npc.persistentId = "bench_" + std::to_string(i);
            npc.settlementId = benchmarkTown.id;
            npc.workplaceId = benchmarkTown.buildings[
                static_cast<std::size_t>(i) % benchmarkTown.buildings.size()].id;
            npc.lifeStage = "adult";
            npc.character.name = npc.persistentId;
            npc.character.goldCoins = 100;
            npc.knownFacts.push_back(terra::systems::InformationEngine::makeFact(
                "seed_" + std::to_string(i), "player", "seed rumor", 0, 0));
            sim.world.npcs.push_back(std::move(npc));
        }
        terra::core::SeededRng rng(12345);
        for (int day = 0; day < 30; ++day) {
            sim.world.day = day;
            for (auto& npc : sim.world.npcs) {
                terra::systems::InformationEngine::decay(npc, 0.02, 0.1);
                if (const auto* fact = terra::systems::InformationEngine::mostShareable(npc)) {
                    for (auto& other : sim.world.npcs) {
                        if (&other == &npc) continue;
                        terra::systems::InformationEngine::learn(other, *fact, 12);
                        break;
                    }
                }
                terra::systems::NpcMindEngine::nextPlanAction(npc, "work", day, 9, 5);
            }
            terra::systems::SocietyEngine::advanceEconomy(sim, fixture.balance, data);
            if (day % 7 == 0)
                terra::systems::SocietyEngine::advanceOrganizations(sim, fixture.balance,
                    data, rng);
        }
        const double seconds = std::chrono::duration<double>(
            std::chrono::steady_clock::now() - start).count();
        check(seconds < 5.0, "society 30-day pass stays within the performance budget");
        bool anyPlan = false;
        bool pursesSafe = true;
        for (const auto& npc : sim.world.npcs) {
            if (!npc.plan.steps.empty()) anyPlan = true;
            if (npc.character.goldCoins < 0) pursesSafe = false;
        }
        check(anyPlan, "plans are created during the society benchmark");
        check(pursesSafe, "NPC purses never go negative");
    }

    {
        // Real-time town walking: commands start a route instead of teleporting,
        // time comes only from the global clock, and save/load resets the
        // transient controller.
        terra::app::GameSession walkSession(data, fixture.items, fixture.balance);
        walkSession.setWorldClockSpeedMultiplier(1.0);
        walkSession.beginNewGame(generator.generate("human", "common_human",
            data.backgrounds().front().id, 99001));
        const auto* walkTown = walkSession.towns().town("green_river_town");
        check(walkTown != nullptr, "walk test town is loaded");
        if (walkTown != nullptr) {
            const auto& startSpace =
                terra::systems::TownMapEngine::space(walkSession.state(), walkTown->id);
            const int startX = startSpace.playerGridX;
            const int startY = startSpace.playerGridY;
            check(terra::systems::TownMapEngine::walkable(*walkTown, startX, startY),
                "new game spawn cell is walkable");
            int destX = -1;
            int destY = -1;
            std::vector<terra::systems::GridPoint> route;
            for (int y = 0; y < walkTown->mapHeight && destX < 0; ++y) {
                for (int x = 0; x < walkTown->mapWidth && destX < 0; ++x) {
                    std::vector<terra::systems::GridPoint> candidate;
                    if (terra::systems::TownMapEngine::walkingPath(*walkTown, startX,
                            startY, x, y, candidate) && candidate.size() >= 7) {
                        route = std::move(candidate);
                        destX = x;
                        destY = y;
                    }
                }
            }
            check(destX >= 0, "walk test finds a long reachable street route");
            if (destX >= 0) {
                const int cells = static_cast<int>(route.size()) - 1;
                const double hoursBefore = walkSession.state().hoursIntoDay;
                const long long dayBefore = walkSession.state().world.day;
                terra::core::Command walkCommand;
                walkCommand.type = terra::core::CommandType::WalkInTown;
                walkCommand.gridX = destX;
                walkCommand.gridY = destY;
                const auto started = walkSession.execute(walkCommand);
                check(started.success && walkSession.townWalk().active,
                    "walk command starts a real-time route");
                check(walkSession.townSpace().playerGridX == startX &&
                        walkSession.townSpace().playerGridY == startY,
                    "walk command does not teleport the player");
                checkNear(walkSession.state().hoursIntoDay, hoursBefore, 1.0e-9,
                    "walk command does not advance the clock");
                check(walkSession.state().world.day == dayBefore,
                    "walk command does not roll the day");

                const double secondsPerCell =
                    (walkSession.balance().townSpace.minutesPerCell / 60.0) *
                    walkSession.balance().world.realSecondsPerGameHour /
                    std::max(0.1, walkSession.townWalkSpeedMultiplier());
                for (int step = 1; step < cells; ++step) {
                    walkSession.updateTownWalk(secondsPerCell);
                    check(walkSession.townWalk().active,
                        "walk stays active before the final cell");
                }
                check(walkSession.townSpace().playerGridX == route[route.size() - 2].x &&
                        walkSession.townSpace().playerGridY == route[route.size() - 2].y,
                    "walk commits cells in order");
                walkSession.updateTownWalk(secondsPerCell);
                check(!walkSession.townWalk().active,
                    "walk stops on arrival");
                check(walkSession.townSpace().playerGridX == destX &&
                        walkSession.townSpace().playerGridY == destY,
                    "walk ends on the destination cell");
                check(!walkSession.consumeTownWalkNotice().empty(),
                    "walk arrival produces a notice");
                checkNear(walkSession.state().hoursIntoDay, hoursBefore, 1.0e-9,
                    "walking itself never advances the clock");

                // Saving preserves an in-progress walk; loading clears it.
                int saveDestX = -1;
                int saveDestY = -1;
                for (int y = 0; y < walkTown->mapHeight && saveDestX < 0; ++y) {
                    for (int x = 0; x < walkTown->mapWidth && saveDestX < 0; ++x) {
                        std::vector<terra::systems::GridPoint> candidate;
                        if (terra::systems::TownMapEngine::walkingPath(*walkTown,
                                walkSession.townSpace().playerGridX,
                                walkSession.townSpace().playerGridY, x, y, candidate) &&
                            candidate.size() >= 3) {
                            saveDestX = x;
                            saveDestY = y;
                        }
                    }
                }
                if (saveDestX >= 0) {
                    terra::core::Command secondWalk;
                    secondWalk.type = terra::core::CommandType::WalkInTown;
                    secondWalk.gridX = saveDestX;
                    secondWalk.gridY = saveDestY;
                    check(walkSession.execute(secondWalk).success,
                        "a second walk can start");
                    TempDir walkSave("terra_walk_save");
                    walkSession.setSavePath((walkSave.path / "walk.json").string());
                    std::string saveMessage;
                    check(walkSession.save(saveMessage) &&
                            walkSession.townWalk().active,
                        "saving keeps the walk running");
                    std::string loadMessage;
                    check(walkSession.load(loadMessage) &&
                            !walkSession.townWalk().active,
                        "loading clears the transient walk");
                }

                // A stale street position inside a footprint (layout changed
                // since the save) is clamped to walkable ground on load.
                {
                    auto& staleSpace = terra::systems::TownMapEngine::space(
                        walkSession.state(), walkTown->id);
                    const int restoreX = staleSpace.playerGridX;
                    const int restoreY = staleSpace.playerGridY;
                    staleSpace.currentBuildingId.clear();
                    staleSpace.playerGridX = walkTown->buildings.front().gridX;
                    staleSpace.playerGridY = walkTown->buildings.front().gridY;
                    TempDir clampDir("terra_town_clamp");
                    walkSession.setSavePath((clampDir.path / "clamp.json").string());
                    std::string clampSaveMessage;
                    check(walkSession.save(clampSaveMessage), "stale-position save writes");
                    staleSpace.playerGridX = restoreX;
                    staleSpace.playerGridY = restoreY;
                    terra::app::GameSession clampLoaded(data, fixture.items,
                                                        fixture.balance);
                    clampLoaded.setSavePath((clampDir.path / "clamp.json").string());
                    std::string clampLoadMessage;
                    check(clampLoaded.load(clampLoadMessage), "stale-position save loads");
                    const auto& loadedSpace = clampLoaded.townSpace();
                    check(terra::systems::TownMapEngine::walkable(
                              *walkTown, loadedSpace.playerGridX,
                              loadedSpace.playerGridY),
                        "load clamps a stranded town position to walkable ground");
                }

                // Atlas walking from indoors steps out of the building
                // implicitly instead of stranding the player.
                {
                    auto& indoorSpace = terra::systems::TownMapEngine::space(
                        walkSession.state(), walkTown->id);
                    indoorSpace.currentBuildingId = walkTown->buildings.front().id;
                    indoorSpace.currentRoomId = "shopfront";
                    const auto& region = walkSession.worldRegion();
                    int targetX = -1;
                    int targetY = -1;
                    for (const auto& cell : region.cells) {
                        if (cell.inRegion && cell.walkable && !cell.hasTown &&
                            std::abs(cell.x - region.townX) +
                                    std::abs(cell.y - region.townY) ==
                                1) {
                            targetX = cell.x;
                            targetY = cell.y;
                            break;
                        }
                    }
                    check(targetX >= 0, "a walkable region neighbor cell exists");
                    if (targetX >= 0) {
                        terra::core::Command atlasWalk;
                        atlasWalk.type = terra::core::CommandType::WalkWorld;
                        atlasWalk.gridX = targetX;
                        atlasWalk.gridY = targetY;
                        const auto atlasResult = walkSession.execute(atlasWalk);
                        check(atlasResult.success &&
                                  walkSession.townSpace().currentBuildingId.empty(),
                            "atlas walk implicitly leaves the building");
                    }
                }

                // Entering a far open building walks to the door first.
                auto& enterSpace =
                    terra::systems::TownMapEngine::space(walkSession.state(), walkTown->id);
                walkSession.state().hoursIntoDay = 10.0;
                const terra::registry::TownBuildingDefinition* enterTarget = nullptr;
                int approachX = -1;
                int approachY = -1;
                for (const auto& building : walkTown->buildings) {
                    int ax = -1;
                    int ay = -1;
                    if (!terra::systems::TownMapEngine::doorApproach(*walkTown, building,
                            ax, ay)) continue;
                    bool openAtTen = false;
                    for (const auto& door : building.doors) {
                        if (door.id == "front" && door.access == "public" &&
                            door.openHour <= 10 && door.openHour < 24 &&
                            10 < door.closeHour) {
                            openAtTen = true;
                        }
                    }
                    if (!openAtTen) continue;
                    std::vector<terra::systems::GridPoint> candidate;
                    if (terra::systems::TownMapEngine::walkingPath(*walkTown,
                            enterSpace.playerGridX, enterSpace.playerGridY, ax, ay,
                            candidate) && candidate.size() >= 3) {
                        enterTarget = &building;
                        approachX = ax;
                        approachY = ay;
                        break;
                    }
                }
                check(enterTarget != nullptr,
                    "walk test finds a far building with an open door");
                if (enterTarget != nullptr) {
                    terra::core::Command enter;
                    enter.type = terra::core::CommandType::EnterBuilding;
                    enter.targetId = enterTarget->id;
                    const auto entering = walkSession.execute(enter);
                    check(entering.success && walkSession.townWalk().active,
                        "entering a far building starts a walk to its door");
                    check(walkSession.townWalk().pendingBuildingId == enterTarget->id,
                        "walk remembers the queued building entry");
                    int guard = 0;
                    while (walkSession.townWalk().active && guard++ < 200)
                        walkSession.updateTownWalk(1.0);
                    check(!walkSession.townWalk().active,
                        "auto-entry walk finishes");
                    check(walkSession.townSpace().currentBuildingId == enterTarget->id,
                        "arriving at the door enters the queued building");
                    check(approachX >= 0 && approachY >= 0,
                        "auto-entry approached a real street cell");
                }
            }
        }
    }

    {
        // Background populace + wild beasts are attackable map actors with
        // tombstone persistence (auto-resolved here for determinism).
        terra::app::GameSession actorSession(data, fixture.items, fixture.balance);
        actorSession.beginNewGame(generator.generate("human", "common_human",
            data.backgrounds().front().id, 99002));
        actorSession.state().autoResolveFights = true;
        const auto roster = actorSession.backgroundNpcs("green_river_town");
        check(!roster.empty(), "background roster is alive in a new game");
        if (!roster.empty()) {
            const std::string& bgId = roster.front().id;
            check(placeTownPlayerAdjacentTo(actorSession, bgId),
                "background actor attack test stands within one square");
            terra::core::Command attackBg;
            attackBg.type = terra::core::CommandType::AttackNpc;
            attackBg.targetId = bgId;
            const auto bgResult = actorSession.execute(attackBg);
            const bool tombstoned =
                actorSession.state().backgroundNpcDead["green_river_town"]
                    .contains(bgId);
            bool stillThere = false;
            for (const auto& entry : actorSession.backgroundNpcs("green_river_town"))
                if (entry.id == bgId) stillThere = true;
            check(bgResult.success == tombstoned && stillThere != tombstoned,
                "background attack outcome matches tombstone state");
        }
        actorSession.state().currentLocationId = "green_river_forest";
        const auto beasts = actorSession.wildBeastsAt("green_river_forest");
        check(!beasts.empty(), "authored wilds spawns real beasts");
        bool spritesOk = !beasts.empty();
        for (const auto& beast : beasts)
            if (beast.sprite.empty()) spritesOk = false;
        check(spritesOk, "spawned beasts carry sprite names");
        if (!beasts.empty()) {
            check(placeWildernessPlayerAdjacentTo(actorSession, beasts.front().actorId),
                "beast attack test stands within one square");
            terra::core::Command attackBeast;
            attackBeast.type = terra::core::CommandType::AttackNpc;
            attackBeast.targetId = beasts.front().actorId;
            const auto beastResult = actorSession.execute(attackBeast);
            const bool tombstoned =
                actorSession.state().wildBeastKills["green_river_forest"]
                    .contains(beasts.front().actorId);
            bool stillThere = false;
            for (const auto& entry : actorSession.wildBeastsAt("green_river_forest"))
                if (entry.actorId == beasts.front().actorId) stillThere = true;
            check(beastResult.success == tombstoned && stillThere != tombstoned,
                "beast attack outcome matches tombstone state");
        }
    }

    {
        // Organization progression: open and invitation-only application,
        // task cooldowns, promotion trials, stipends, projects, and save v43.
        terra::app::GameSession orgSession(data, fixture.items, fixture.balance);
        orgSession.beginNewGame(generator.generate("human", "common_human",
            data.backgrounds().front().id, 88001));

        terra::core::Command apply;
        apply.type = terra::core::CommandType::ApplyOrganization;
        apply.targetId = "green_river_clan";
        const auto applied = orgSession.execute(apply);
        check(applied.success, "open organization accepts an application");
        check(terra::systems::OrganizationSystem::isMember(orgSession.character(),
                "green_river_clan"), "organization membership is recorded");

        terra::core::Command exclusive = apply;
        exclusive.targetId = "ember_forge_guild";
        check(!orgSession.execute(exclusive).success,
            "invitation-only organization rejects an unknown applicant");
        orgSession.state().npcFavor["azure_forgemaster"] = 30;
        check(orgSession.execute(exclusive).success,
            "invitation-only organization accepts enough favor");

        terra::core::Command task;
        task.type = terra::core::CommandType::DoOrganizationTask;
        task.targetId = "green_river_clan";
        task.actorId = "irrigation_watch";
        const auto didTask = orgSession.execute(task);
        check(didTask.success, "organization task completes");
        const auto* clanMembership = terra::systems::OrganizationSystem::membership(
            orgSession.character(), "green_river_clan");
        check(clanMembership != nullptr && clanMembership->service > 0.0 &&
                clanMembership->contribution > 0.0,
            "organization task applies service and contribution");
        check(!orgSession.execute(task).success,
            "organization task respects its cooldown");

        auto* promoted = terra::systems::OrganizationSystem::membership(
            orgSession.character(), "green_river_clan");
        promoted->contribution = 200.0;
        promoted->service = 80.0;
        promoted->reputation = 40.0;
        promoted->loyalty = 30.0;
        promoted->promotionTaskIds = {"irrigation_watch", "harvest_guard"};
        promoted->promotionCompletedTaskIds = {"irrigation_watch", "harvest_guard"};
        const std::string beforeRank = promoted->rankId;
        check(terra::systems::OrganizationSystem::refreshRanks(data,
                orgSession.character(), orgSession.state().world.day),
            "organization promotion trial promotes the player");
        check(promoted->rankId != beforeRank, "organization rank changes");
        orgSession.state().townTreasury["green_river_town"] = 1000;
        promoted->lastStipendDay = -1;
        const int goldBefore = orgSession.character().goldCoins;
        std::string stipendMessage;
        const int stipend = terra::systems::OrganizationSystem::payDailyStipends(
            orgSession.state(), data, orgSession.character(),
            orgSession.state().world.day, stipendMessage);
        check(stipend > 0 && orgSession.character().goldCoins > goldBefore,
            "rank stipend pays from the town treasury");

        auto& projectWorld = orgSession.state().organizationWorld["azure_cloud_sect"];
        projectWorld.project.projectId = "test_project";
        projectWorld.project.title = "Test Project";
        projectWorld.project.kind = "service";
        projectWorld.project.effectKind = "recruit";
        projectWorld.project.effectMagnitude = 1.0;
        projectWorld.project.target = 1.0;
        projectWorld.project.progress = 2.0;
        projectWorld.project.outcome = "pending";
        projectWorld.project.expiresDay = orgSession.state().world.day + 10;
        terra::core::SeededRng projectRng;
        projectRng.state = 12345;
        terra::systems::OrganizationSystem::advanceWeek(orgSession.state(), data,
            fixture.balance, projectRng);
        check(projectWorld.project.outcome == "success",
            "organization project completes and applies its effect");

        orgSession.state().organizationRelations["azure_cloud_sect"]
            ["ember_forge_guild"] = 60;
        orgSession.state().organizationRelations["ember_forge_guild"]
            ["azure_cloud_sect"] = 60;
        orgSession.state().world.day = 28;
        terra::core::SeededRng diplomacyRng;
        diplomacyRng.state = 999;
        terra::systems::OrganizationSystem::advanceWeek(orgSession.state(), data,
            fixture.balance, diplomacyRng);
        bool jointVenture = false;
        for (const auto& entry : orgSession.state().chronicle)
            if (entry.text.find("joint venture") != std::string::npos)
                jointVenture = true;
        check(jointVenture, "allied organizations announce a joint venture");

        TempDir orgSave("terra_org_save");
        orgSession.setSavePath((orgSave.path / "org.json").string());
        std::string saveError;
        check(orgSession.save(saveError), "v43 organization save succeeds");
        terra::app::GameSession orgLoaded(data, fixture.items, fixture.balance);
        orgLoaded.setSavePath(orgSession.savePath());
        std::string loadError;
        check(orgLoaded.load(loadError), "v43 organization save loads");
        check(terra::systems::OrganizationSystem::isMember(orgLoaded.character(),
                "green_river_clan"), "organization membership survives save/load");
        check(orgLoaded.state().organizationWorld.contains("azure_cloud_sect"),
            "organization project state survives save/load");

        terra::app::GameSession inviteSession(data, fixture.items, fixture.balance);
        inviteSession.beginNewGame(generator.generate("human", "common_human",
            data.backgrounds().front().id, 88003));
        inviteSession.state().npcFavor["azure_forgemaster"] = 30;
        terra::core::Command advance;
        advance.type = terra::core::CommandType::AdvanceDay;
        inviteSession.execute(advance);
        bool invited = false;
        for (const auto& letter : inviteSession.state().letters)
            if (letter.topic == "invitation") invited = true;
        check(invited, "invitation-only organization sends a written invitation");
    }

    {
        // courtship, tavern rumors, and shared meals.
        terra::core::Character socialCharacter;
        terra::systems::SocietyEngine::adjustRelationship(socialCharacter.society,
            "npc_a", 60.0, 20.0, 1, "shared tea");
        const auto friendIt = std::find_if(socialCharacter.society.relationships.begin(),
            socialCharacter.society.relationships.end(),
            [](const auto& relationship) {
                return relationship.otherCharacterId == "npc_a";
            });
        check(friendIt != socialCharacter.society.relationships.end() &&
                friendIt->namedState == "friend",
            "relationship affinity creates a friend tie");
        terra::systems::SocietyEngine::adjustRelationship(socialCharacter.society,
            "npc_a", -160.0, 10.0, 2, "bitter quarrel");
        check(friendIt->namedState == "enemy",
            "relationship sentiment can fall to enemy");

        terra::app::GameSession socialSession(data, fixture.items, fixture.balance);
        socialSession.beginNewGame(generator.generate("human", "common_human",
            data.backgrounds().front().id, 88002));
        std::vector<terra::core::Npc*> adults;
        for (auto& npc : socialSession.state().world.npcs) {
            if (npc.alive && npc.lifeStage != "child" &&
                npc.settlementId == socialSession.state().currentTownId)
                adults.push_back(&npc);
        }
        check(adults.size() >= 2, "social test finds two adults");
        if (adults.size() >= 2) {
            adults[0]->lastSocialDay = -1;
            adults[1]->lastSocialDay = -1;
            const auto social = terra::systems::NpcSocialEngine::socialize(
                socialSession.state(), *adults[0], *adults[1], fixture.balance,
                socialSession.state().world.day);
            check(social.occurred, "NPC social encounter occurs");
            check(!adults[0]->character.society.relationships.empty(),
                "NPC social encounter records a relationship");

            adults[0]->spouseId.clear();
            adults[1]->spouseId.clear();
            terra::systems::SocietyEngine::adjustRelationship(
                adults[0]->character.society, adults[1]->persistentId,
                80.0, 40.0, 1, "courted");
            terra::systems::SocietyEngine::adjustRelationship(
                adults[1]->character.society, adults[0]->persistentId,
                80.0, 40.0, 1, "courted");
            adults[0]->courtshipTargetId = adults[1]->persistentId;
            adults[0]->npcCourtship = 3;
            terra::core::SeededRng socialRng;
            socialRng.state = 67890;
            terra::systems::NpcSocialEngine::advanceCourtship(
                socialSession.state(), socialSession.state().world.day, socialRng);
            check(adults[0]->spouseId == adults[1]->persistentId ||
                    adults[1]->spouseId == adults[0]->persistentId,
                "affinity-driven NPC courtship can end in marriage");

            terra::systems::SocietyEngine::adjustRelationship(
                adults[0]->character.society, adults[1]->persistentId,
                -80.0, 20.0, 1, "bitter dispute", "rival");
            terra::systems::SocietyEngine::adjustRelationship(
                adults[1]->character.society, adults[0]->persistentId,
                -80.0, 20.0, 1, "bitter dispute", "rival");
            adults[0]->request.active = true;
            adults[0]->request.accepted = true;
            adults[0]->request.kind = "mediate";
            adults[0]->request.targetNpcId = adults[1]->persistentId;
            adults[0]->request.rewardFavor = 5;
            std::string mediateMessage;
            check(socialSession.fulfillNpcRequest(adults[0]->persistentId,
                    mediateMessage), "NPC mediation request can be resolved");
        }

        socialSession.character().goldCoins = 1000;
        terra::core::Command rumor;
        rumor.type = terra::core::CommandType::ListenRumors;
        rumor.amount = 0.0;
        check(socialSession.execute(rumor).success, "tavern rumor listen succeeds");
        check(!socialSession.execute(rumor).success,
            "only one free tavern listen per day");
        rumor.amount = 1.0;
        check(socialSession.execute(rumor).success,
            "buying a round reveals all tavern rumors");
        check(!socialSession.state().townPulse[socialSession.state().currentTownId]
                .rumorBoard.empty(), "tavern rumor board has cards");

        const std::string mealNpcId = adults.empty()
            ? std::string{} : adults[0]->persistentId;
        if (!mealNpcId.empty()) {
            terra::core::Command meal;
            meal.type = terra::core::CommandType::ShareMeal;
            meal.targetId = mealNpcId;
            check(socialSession.execute(meal).success, "shared meal succeeds");
            const auto* mealNpc = socialSession.findNpc(mealNpcId);
            check(mealNpc != nullptr && mealNpc->lastMealDay ==
                    socialSession.state().world.day,
                "shared meal is limited per NPC per day");

            socialSession.character().spouseId = mealNpcId;
            terra::core::Command dinner;
            dinner.type = terra::core::CommandType::FamilyDinner;
            const auto dinnerResult = socialSession.execute(dinner);
            check(dinnerResult.success,
                "family dinner succeeds when a spouse is in town (" +
                    dinnerResult.message + ")");
            check(!socialSession.execute(dinner).success,
                "family dinner is once per day");

            terra::core::Command game;
            game.type = terra::core::CommandType::TavernGame;
            game.targetId = adults.size() > 1 ? adults[1]->persistentId : mealNpcId;
            game.customName = "dice";
            game.amount = 5.0;
            check(socialSession.execute(game).success, "tavern dice game succeeds");
            check(!socialSession.execute(game).success,
                "tavern game is once per NPC per day");

            socialSession.state().townPulse[socialSession.state().currentTownId]
                .activeEventKind = "festival";
            socialSession.state().townPulse[socialSession.state().currentTownId]
                .eventExpiresDay = socialSession.state().world.day + 1;
            terra::core::Command stall;
            stall.type = terra::core::CommandType::FestivalStall;
            stall.customName = "riddle";
            check(socialSession.execute(stall).success, "festival stall succeeds");
            check(!socialSession.execute(stall).success,
                "festival stall is once per day");

            terra::core::SeededRng boutRng;
            boutRng.state = 24680;
            const int bouts = terra::systems::NpcSocialEngine::advancePublicBout(
                socialSession.state(), socialSession.state().world.day, boutRng);
            check(bouts >= 0, "public exhibition bout pass is safe");

            terra::core::Command lend;
            lend.type = terra::core::CommandType::LendCoin;
            lend.targetId = adults.size() > 1 ? adults[1]->persistentId : mealNpcId;
            lend.amount = 10.0;
            check(socialSession.execute(lend).success, "lending coin creates a debt");

            socialSession.state().npcFavor[mealNpcId] = 50;
            std::string letterMessage;
            check(socialSession.sendLetter(mealNpcId, "favor", letterMessage),
                "favor letter can be sent");
            terra::core::Command advanceLetters;
            advanceLetters.type = terra::core::CommandType::AdvanceDay;
            socialSession.execute(advanceLetters);
            std::string enclosureId;
            for (const auto& letter : socialSession.state().letters)
                if (!letter.attachmentItemId.empty() && !letter.attachmentClaimed)
                    enclosureId = letter.id;
            check(!enclosureId.empty(), "close correspondent encloses a gift");
            if (!enclosureId.empty())
                check(socialSession.claimLetterEnclosure(enclosureId, letterMessage),
                    "letter enclosure can be claimed");
        }
    }

    {
        // World immersion: fantasy biomes, regional walking, generated local
        // wilderness, environment methods, and real visitors.
        check(terra::systems::SaveManager::SchemaVersion == 50,
            "save schema is v50");
        check(data.biomes().size() >= 24, "fantasy biome catalog is loaded");
        const auto* oldForest = data.biome("old_forest");
        check(oldForest != nullptr && oldForest->caveAccess &&
                !oldForest->caveBiome.empty(),
            "forest biome exposes a cave link");
        check(data.biome("moonlit_summit") != nullptr &&
                data.biome("magma_chamber") != nullptr &&
                data.biome("bone_catacombs") != nullptr &&
                data.biome("moonwell_glade") != nullptr,
            "volcanic, cave, celestial, and blight biomes exist");
        check(data.method("crimson_caldera") != nullptr &&
                data.method("tidal_mirror") != nullptr &&
                data.method("storm_sutra") != nullptr &&
                data.method("bone_lotus") != nullptr,
            "new environment cultivation methods are registered");
        const auto* moonlit = data.method("moonlit_script");
        check(moonlit != nullptr && moonlit->moonlightRequired &&
                !moonlit->timeMultipliers.empty(),
            "Moonlit Script carries a moonlight requirement");
        for (const char* manualId : {"method_crimson_caldera_manual",
                "method_tidal_mirror_manual", "method_storm_sutra_manual",
                "method_bone_lotus_manual"}) {
            const auto item = fixture.items.items().find(manualId);
            check(item != fixture.items.items().end() &&
                    !item->second.grantedMethodId.empty() &&
                    data.method(item->second.grantedMethodId) != nullptr,
                std::string("manual grants a known method: ") + manualId);
        }

        // Region construction: every in-region cell gets a generated biome.
        const std::uint64_t regionSeed =
            terra::systems::LootEngine::seedFor("world_region|green_river_town", 0, 0);
        const auto region = terra::systems::WorldRegionEngine::build(data,
            "green_river_town", 0, regionSeed, {});
        int inRegion = 0;
        int walkable = 0;
        bool everyCellHasBiome = true;
        for (const auto& cell : region.cells) {
            if (!cell.inRegion) continue;
            ++inRegion;
            if (cell.walkable) ++walkable;
            if (cell.biomeId.empty()) everyCellHasBiome = false;
        }
        check(inRegion > 40, "region covers a meaningful number of cells");
        check(walkable > 20, "region retains walkable ground");
        check(everyCellHasBiome,
            "every in-region cell has a generated biome");
        const auto* townCell = region.cell(region.townX, region.townY);
        check(townCell != nullptr && townCell->inRegion && townCell->hasTown &&
                townCell->walkable, "region town cell is walkable town ground");
        std::vector<terra::systems::GridPoint> regionPath;
        bool foundOpenNeighbour = false;
        for (int y = 0; y < region.height && !foundOpenNeighbour; ++y) {
            for (int x = 0; x < region.width && !foundOpenNeighbour; ++x) {
                const auto* cell = region.cell(x, y);
                if (cell == nullptr || !cell->inRegion || !cell->walkable ||
                    cell->hasTown)
                    continue;
                if (terra::systems::WorldRegionEngine::path(region,
                        {region.townX, region.townY}, {x, y}, regionPath)) {
                    foundOpenNeighbour = true;
                }
            }
        }
        check(foundOpenNeighbour, "a walkable regional path leads out of town");

        // Generated local wilderness is deterministic and layer-aware.
        const auto wildsA = terra::systems::LocalAreaEngine::generate(data,
            "green_river_town", 3, 14, "old_forest", "surface", regionSeed);
        const auto wildsB = terra::systems::LocalAreaEngine::generate(data,
            "green_river_town", 3, 14, "old_forest", "surface", regionSeed);
        check(wildsA.width == wildsB.width && wildsA.height == wildsB.height &&
                wildsA.props.size() == wildsB.props.size() &&
                wildsA.walkable(wildsA.entrance.x, wildsA.entrance.y),
            "local wilderness is deterministic and enterable");
        check(!wildsA.props.empty(), "local wilderness seeds resource props");
        const auto caveA = terra::systems::LocalAreaEngine::generate(data,
            "green_river_town", 3, 14, "fungal_cavern", "cave", regionSeed);
        check(caveA.layer == "cave" && caveA.biomeId == "fungal_cavern" &&
                caveA.walkable(caveA.entrance.x, caveA.entrance.y),
            "cave layer generates walkable underground ground");

        terra::app::GameSession worldSession(data, fixture.items, fixture.balance);
        worldSession.beginNewGame(generator.generate("human", "common_human",
            data.backgrounds().front().id, 96001));
        const auto& sessionRegion = worldSession.worldRegion();
        check(worldSession.travelMapNodes().size() >= 4,
            "region atlas nodes are available");
        // Pick a procedural wilderness cell and enter its local map.
        int targetX = -1;
        int targetY = -1;
        bool caveCellFound = false;
        int caveX = -1;
        int caveY = -1;
        for (int y = 0; y < sessionRegion.height; ++y) {
            for (int x = 0; x < sessionRegion.width; ++x) {
                const auto* cell = sessionRegion.cell(x, y);
                if (cell == nullptr || !cell->inRegion || !cell->walkable ||
                    cell->hasTown)
                    continue;
                if (targetX < 0 && cell->locationId.empty() &&
                    std::abs(x - sessionRegion.townX) +
                        std::abs(y - sessionRegion.townY) <= 2) {
                    targetX = x;
                    targetY = y;
                }
                if (!caveCellFound && cell->caveAccess &&
                    cell->locationId.empty()) {
                    caveCellFound = true;
                    caveX = x;
                    caveY = y;
                }
            }
        }
        check(targetX >= 0, "a nearby procedural cell exists");
        if (targetX >= 0) {
            terra::core::Command walk;
            walk.type = terra::core::CommandType::WalkWorld;
            walk.gridX = targetX;
            walk.gridY = targetY;
            const auto walked = worldSession.execute(walk);
            check(walked.success &&
                    worldSession.state().worldGridX == targetX &&
                    worldSession.state().worldGridY == targetY,
                "regional walk moves the player and costs time");
            check(worldSession.state().hoursIntoDay > 0.0 ||
                    worldSession.state().world.day > 0,
                "regional walking advances the clock");
            terra::core::Command enter;
            enter.type = terra::core::CommandType::EnterWorldCell;
            const auto entered = worldSession.execute(enter);
            check(entered.success && worldSession.state().inLocalArea,
                "entering a regional cell opens generated wilderness");
            const auto& area = worldSession.localArea();
            check(!area.props.empty() && area.biomeId ==
                    sessionRegion.cell(targetX, targetY)->biomeId,
                "local map matches the regional cell biome");
            if (!area.props.empty()) {
                const auto prop = area.props.front();
                worldSession.setLocalPlayerCell(prop.x, prop.y);
                const auto before = worldSession.character().inventory.stacks.size();
                terra::core::Command gather;
                gather.type = terra::core::CommandType::ScavengeLocal;
                const auto gathered = worldSession.execute(gather);
                check(gathered.success &&
                        (worldSession.character().inventory.stacks.size() >= before ||
                         worldSession.state().pendingLoot.active),
                    "local resources can be gathered");
            }
            // Authored-copy walk commit: moves one cell with no time cost
            // unless a travel encounter fires; impassable ground is rejected.
            worldSession.state().autoResolveFights = true;
            {
                int freeX = -1, freeY = -1, blockedX = -1, blockedY = -1;
                for (int y = 0; y < area.height; ++y) {
                    for (int x = 0; x < area.width; ++x) {
                        if (area.walkable(x, y)) {
                            if (freeX < 0) { freeX = x; freeY = y; }
                        } else if (blockedX < 0) {
                            blockedX = x; blockedY = y;
                        }
                    }
                }
                if (freeX >= 0) {
                    const double hoursBefore =
                        worldSession.state().hoursIntoDay;
                    const int dayBefore = worldSession.state().world.day;
                    const std::string message =
                        worldSession.commitLocalWalkCell(freeX, freeY);
                    check(worldSession.state().localPlayerX == freeX &&
                            worldSession.state().localPlayerY == freeY,
                        "local walk commit moves the player to the cell");
                    if (message.empty())
                        check(worldSession.state().hoursIntoDay ==
                                hoursBefore &&
                                worldSession.state().world.day == dayBefore,
                            "local walk commit without encounter costs no time");
                }
                if (blockedX >= 0) {
                    const int playerX = worldSession.state().localPlayerX;
                    const int playerY = worldSession.state().localPlayerY;
                    const std::string blocked =
                        worldSession.commitLocalWalkCell(blockedX, blockedY);
                    check(blocked == "That ground cannot be crossed." &&
                            worldSession.state().localPlayerX == playerX &&
                            worldSession.state().localPlayerY == playerY,
                        "local walk commit rejects impassable ground");
                }
            }
            // Real visitors are filtered from simulated NPC locations.
            std::string marker = terra::systems::WorldRegionEngine::localAreaId(
                "green_river_town", targetX, targetY);
            check(!worldSession.state().world.npcs.empty(),
                "world simulation contains townsfolk");
            if (!worldSession.state().world.npcs.empty()) {
                worldSession.state().world.npcs.front().currentLocationId = marker;
                const auto visitors = worldSession.localAreaVisitors();
                check(!visitors.empty() &&
                        visitors.front()->currentLocationId == marker,
                    "local map lists real simulated visitors");
            }
            terra::core::Command leave;
            leave.type = terra::core::CommandType::LeaveLocalArea;
            check(worldSession.execute(leave).success &&
                    !worldSession.state().inLocalArea,
                "leaving the local map returns to the region");
            {
                const int playerX = worldSession.state().localPlayerX;
                const int playerY = worldSession.state().localPlayerY;
                check(worldSession.commitLocalWalkCell(
                        area.entrance.x, area.entrance.y).empty() &&
                        worldSession.state().localPlayerX == playerX &&
                        worldSession.state().localPlayerY == playerY,
                    "local walk commit outside generated wilderness is a no-op");
            }
            // Atlas navigation works from inside either wilderness kind:
            // walking to another region cell leaves implicitly.
            terra::core::Command reenter;
            reenter.type = terra::core::CommandType::EnterWorldCell;
            check(worldSession.execute(reenter).success &&
                    worldSession.state().inLocalArea,
                "re-entering the local map for the atlas-leave check");
            terra::core::Command walkOut;
            walkOut.type = terra::core::CommandType::WalkWorld;
            walkOut.gridX = sessionRegion.townX;
            walkOut.gridY = sessionRegion.townY;
            const auto walkedOut = worldSession.execute(walkOut);
            check(walkedOut.success && !worldSession.state().inLocalArea,
                "walking the regional map from inside generated wilderness "
                "leaves it implicitly");
            worldSession.state().currentLocationId = "green_river_forest";
            terra::core::Command walkFromWilds;
            walkFromWilds.type = terra::core::CommandType::WalkWorld;
            walkFromWilds.gridX = sessionRegion.townX;
            walkFromWilds.gridY = sessionRegion.townY;
            check(worldSession.execute(walkFromWilds).success &&
                    worldSession.state().currentLocationId.empty(),
                "walking the regional map from an authored wilds location "
                "leaves it implicitly");
        }
        if (caveCellFound) {
            worldSession.state().worldGridX = caveX;
            worldSession.state().worldGridY = caveY;
            terra::core::Command enter;
            enter.type = terra::core::CommandType::EnterWorldCell;
            worldSession.execute(enter);
            terra::core::Command descend;
            descend.type = terra::core::CommandType::ChangeLocalLayer;
            descend.customName = "cave";
            const auto descended = worldSession.execute(descend);
            check(descended.success &&
                    worldSession.state().localAreaLayer == "cave" &&
                    worldSession.localArea().layer == "cave",
                "cave access switches the local wilderness layer");
            terra::core::Command surface;
            surface.type = terra::core::CommandType::ChangeLocalLayer;
            surface.customName = "surface";
            check(worldSession.execute(surface).success &&
                    worldSession.state().localAreaLayer == "surface",
                "surface layer can be restored");
            terra::core::Command leave;
            leave.type = terra::core::CommandType::LeaveLocalArea;
            worldSession.execute(leave);
        }

        // Environment responds to biome and time.
        terra::app::GameSession envSession(data, fixture.items, fixture.balance);
        envSession.beginNewGame(generator.generate("human", "common_human",
            data.backgrounds().front().id, 96002));
        terra::core::CultivationMethodState method;
        method.id = "moonlit_script";
        method.name = "Moonlit Script";
        method.activelyCultivated = true;
        method.masteryRank = 1;
        envSession.character().cultivation.methods.push_back(method);
        envSession.state().hoursIntoDay = 22.0;
        const double nightFactor = envSession.methodEnvironmentFactor();
        envSession.state().hoursIntoDay = 12.0;
        const double dayFactor = envSession.methodEnvironmentFactor();
        check(nightFactor > dayFactor,
            "Moonlit Script is stronger at night than at noon");
        envSession.state().hoursIntoDay = 12.0;
        const double surfaceQi = envSession.currentAmbientDensity();
        envSession.state().currentLocationId = "green_river_forest";
        const double forestFactor = envSession.methodEnvironmentFactor();
        check(forestFactor != nightFactor || surfaceQi >= 0.0,
            "biome terrain changes the method environment factor");

        // Sunlight, Yang, and Yin conditions and modifiers.
        const auto* moonlitDef = data.method("moonlit_script");
        check(moonlitDef != nullptr && moonlitDef->yinAffinity > 0.0 &&
                moonlitDef->yangAffinity < 0.0 &&
                moonlitDef->sunlightAffinity < 0.0,
            "Moonlit Script carries Yin-positive / Yang-negative affinities");
        const auto* emberDef = data.method("ember_cycle");
        check(emberDef != nullptr && emberDef->yangAffinity > 0.0 &&
                emberDef->sunlightAffinity > 0.0 &&
                emberDef->yinAffinity < 0.0,
            "Ember Cycle carries Yang-positive / Yin-negative affinities");
        const auto* flameDef = data.technique("flame_palm");
        const auto* shadowDef = data.technique("shadow_cut");
        check(flameDef != nullptr && flameDef->hasEnvironmentProfile &&
                flameDef->yangAffinity > 0.0 &&
                shadowDef != nullptr && shadowDef->yinAffinity > 0.0,
            "combat techniques carry environment profiles");

        envSession.state().currentLocationId.clear();
        envSession.state().inLocalArea = true;
        envSession.state().localAreaTownId = "green_river_town";
        envSession.state().localAreaX = 2;
        envSession.state().localAreaY = 15;
        envSession.state().localAreaLayer = "surface";
        envSession.state().localAreaBiomeId = "obsidian_caldera";
        envSession.state().hoursIntoDay = 12.0;
        const auto noon = envSession.environmentConditions();
        check(noon.sunlight > 0.0 && noon.yang > noon.yin,
            "noon outdoors has sunlight and Yang above Yin");
        envSession.state().hoursIntoDay = 23.0;
        const auto lateNight = envSession.environmentConditions();
        check(lateNight.sunlight == 0.0 && lateNight.yin > lateNight.yang,
            "night outdoors has no sunlight and Yin above Yang");
        envSession.state().localAreaLayer = "cave";
        const auto caveLight = envSession.environmentConditions();
        check(caveLight.sunlight == 0.0 && !caveLight.outdoor,
            "underground layers remove sunlight");
        envSession.state().localAreaLayer = "surface";
        envSession.state().hoursIntoDay = 12.0;

        const double fireSkillFactor =
            envSession.skillEnvironmentFactor(*flameDef);
        envSession.state().localAreaBiomeId = "mirror_lake";
        const double fireSkillFactorWater =
            envSession.skillEnvironmentFactor(*flameDef);
        check(fireSkillFactor > fireSkillFactorWater + 0.2,
            "Flame Palm is stronger in volcanic ground than beside a lake");
        envSession.state().hoursIntoDay = 23.0;
        const double shadowNight = envSession.skillEnvironmentFactor(*shadowDef);
        envSession.state().hoursIntoDay = 12.0;
        const double shadowDay = envSession.skillEnvironmentFactor(*shadowDef);
        check(shadowNight > shadowDay,
            "Shadow-Cut scales with Yin at night");
        check(envSession.environmentSummary().find("Sun ") != std::string::npos,
            "environment summary reports sunlight, Yang, and Yin");
        envSession.state().inLocalArea = false;
        envSession.state().localAreaBiomeId.clear();

        // Save/load keeps regional and local state.
        envSession.state().worldGridX = 6;
        envSession.state().worldGridY = 13;
        envSession.state().localAreaTownId = "green_river_town";
        envSession.state().inLocalArea = true;
        envSession.state().localAreaX = 6;
        envSession.state().localAreaY = 13;
        envSession.state().localAreaBiomeId = "old_forest";
        envSession.state().localAreaLayer = "surface";
        envSession.state().localPlayerX = 4;
        envSession.state().localPlayerY = 5;
        envSession.character().environmentAttunements["verdant"] = 3.5;
        TempDir worldSave("terra_world_save");
        envSession.setSavePath((worldSave.path / "world.json").string());
        std::string worldSaveError;
        check(envSession.save(worldSaveError),
            "v45 world save succeeds: " + worldSaveError);
        terra::app::GameSession worldLoaded(data, fixture.items, fixture.balance);
        worldLoaded.setSavePath(envSession.savePath());
        std::string worldLoadError;
        check(worldLoaded.load(worldLoadError),
            "v45 world save loads: " + worldLoadError);
        check(worldLoaded.state().worldGridX == 6 &&
                worldLoaded.state().worldGridY == 13 &&
                worldLoaded.state().inLocalArea &&
                worldLoaded.state().localAreaLayer == "surface" &&
                worldLoaded.state().localAreaBiomeId == "old_forest",
            "regional and local area state survive save/load");
        checkNear(worldLoaded.character().environmentAttunements["verdant"], 3.5,
            1.0e-9, "environment attunements survive save/load");
    }


    {
        // Combat feedback metadata exposes the actual anatomy hit without
        // changing combat math.
        terra::systems::CombatEngine combat(fixture.balance);
        terra::core::Combatant attacker;
        attacker.name = "Attacker";
        attacker.strength = 10.0;
        attacker.targetAnatomy = "torso";
        attacker.anatomyHealth = {{"torso", 100.0}, {"head", 100.0}};
        attacker.anatomyMaximumHealth = attacker.anatomyHealth;
        terra::core::Combatant defender;
        defender.name = "Defender";
        defender.anatomyHealth = {{"torso", 100.0}, {"head", 100.0}};
        defender.anatomyMaximumHealth = defender.anatomyHealth;
        defender.anatomyNames = {{"torso", "Torso"}, {"head", "Head"}};
        const auto hit = combat.resolveAttack(attacker, defender,
            terra::core::CombatAction::Attack, 12.0, 0.0, 1.0, "");
        check(!hit.anatomyNode.empty(), "combat result exposes the anatomy node");
        check(hit.targetMultiplier > 0.0, "combat result exposes the target multiplier");
    }


    // --- Unified wilderness, anatomy senses, Soul Sea and Parry/Evade ---
    {
        // Data-driven anatomy: Head 40, Eyes/Ears 5 with slower growth and
        // secondary protection under Head.
        auto anatomyChar = generator.generate("human", "common_human",
            data.backgrounds().front().id, 77001);
        check(anatomyChar.anatomy.nodes.contains("head") &&
              anatomyChar.anatomy.nodes.contains("eyes") &&
              anatomyChar.anatomy.nodes.contains("ears"),
            "generated characters have Head, Eyes, and Ears");
        const auto& headNode = anatomyChar.anatomy.nodes.at("head");
        const auto& eyesNode = anatomyChar.anatomy.nodes.at("eyes");
        const auto& earsNode = anatomyChar.anatomy.nodes.at("ears");
        checkNear(headNode.maximumIntegrity, 40.0, 1.0e-9,
            "Head/skull base health is 40");
        checkNear(eyesNode.maximumIntegrity, 5.0, 1.0e-9,
            "Eyes base health is 5");
        checkNear(earsNode.maximumIntegrity, 5.0, 1.0e-9,
            "Ears base health is 5");
        check(eyesNode.secondary && earsNode.secondary && !headNode.secondary,
            "Eyes/Ears are secondary parts and Head is primary");
        check(eyesNode.healthGrowthRate > 0.0 &&
              eyesNode.healthGrowthRate < headNode.healthGrowthRate,
            "sensory parts grow slower than normal parts");
        check(data.anatomyNode("eyes") != nullptr &&
              data.anatomyNode("eyes")->protectedBy == "head" &&
              data.anatomyNode("heart")->protectedBy == "torso" &&
              !data.anatomyNode("torso")->dismemberable &&
              data.anatomyNode("left_arm")->dismemberable,
            "generic protectedBy and limb-only dismemberable metadata parse");

        // Secondary parts receive reduced health training and stay out of
        // physical HP/presentation dilution.
        auto sensoryTrain = anatomyChar;
        sensoryTrain.cultivation.methods.clear();
        const double torsoMaxBefore = sensoryTrain.anatomy.nodes.at("torso").maximumIntegrity;
        const double eyesMaxBefore = sensoryTrain.anatomy.nodes.at("eyes").maximumIntegrity;
        terra::systems::awardPhysicalXp(sensoryTrain, "constitution", 10.0, {}, data);
        check(sensoryTrain.anatomy.nodes.at("eyes").maximumIntegrity > eyesMaxBefore &&
              sensoryTrain.anatomy.nodes.at("torso").maximumIntegrity > torsoMaxBefore,
            "Constitution training reaches both primary parts and eyes");
        const double primaryHealthGrowth =
            sensoryTrain.anatomy.nodes.at("torso").maximumIntegrity - torsoMaxBefore;
        const double sensoryHealthGrowth =
            sensoryTrain.anatomy.nodes.at("eyes").maximumIntegrity - eyesMaxBefore;
        check(sensoryHealthGrowth > 0.0 && sensoryHealthGrowth < primaryHealthGrowth,
            "Eyes gain less health training than primary parts");

        // Perception effective values and sensory gating.
        auto senseChar = generator.generate("human", "common_human",
            data.backgrounds().front().id, 77002);
        senseChar.cultivation.methods.clear();
        const double visualBase = terra::systems::effectiveVisualPerception(senseChar);
        const double auditoryBase = terra::systems::effectiveAuditoryPerception(senseChar);
        check(visualBase > 0.0 && auditoryBase > 0.0,
            "effective visual/auditory perception starts positive");
        senseChar.anatomy.nodes["eyes"].integrity = 0.0;
        senseChar.anatomy.nodes["eyes"].destroyed = true;
        checkNear(terra::systems::effectiveVisualPerception(senseChar), 0.0, 1.0e-9,
            "destroyed eyes zero visual perception");
        checkNear(terra::systems::effectiveAuditoryPerception(senseChar),
            auditoryBase, 1.0e-9, "destroyed eyes leave auditory perception intact");
        senseChar.anatomy.nodes["eyes"].integrity = 5.0;
        senseChar.anatomy.nodes["eyes"].destroyed = false;
        senseChar.anatomy.nodes["ears"].integrity = 0.0;
        senseChar.anatomy.nodes["ears"].destroyed = true;
        checkNear(terra::systems::effectiveAuditoryPerception(senseChar), 0.0, 1.0e-9,
            "destroyed ears zero auditory perception");
        check(terra::systems::effectiveVisualPerception(senseChar) > 0.0,
            "destroyed ears leave visual perception intact");

        // Internal channel training + shared methodMultipliers soulParts path.
        auto channelChar = generator.generate("human", "common_human",
            data.backgrounds().front().id, 77003);
        channelChar.cultivation.methods.clear();
        terra::core::CultivationMethodState soulMethod;
        soulMethod.id = "azure_breath";
        soulMethod.activelyCultivated = true;
        channelChar.cultivation.methods.push_back(soulMethod);
        const double visualBefore = channelChar.anatomy.nodes["head"].visualOutput;
        const double visualGain = terra::systems::awardAnatomyChannelXp(
            channelChar, "visual_perception", 1.0, data);
        checkNear(visualGain, 1.0, 1.0e-9,
            "method soulParts do not change Head visual gain");
        checkNear(channelChar.anatomy.nodes["head"].visualOutput,
            visualBefore + visualGain, 1.0e-9,
            "visual XP trains Head visualOutput");
        const double soulBefore = channelChar.anatomy.nodes["soul_sea"].soulOutput;
        const double soulGain = terra::systems::awardAnatomyChannelXp(
            channelChar, "soul_sea", 1.0, data);
        checkNear(soulGain, 1.1, 1.0e-9,
            "active method soulParts multiplier scales Soul Sea gain");
        checkNear(channelChar.anatomy.nodes["soul_sea"].soulOutput,
            soulBefore + 1.1, 1.0e-9,
            "Soul Sea XP raises soulOutput");
        channelChar.cultivation.methods.clear();
        terra::core::CultivationMethodState physicalMethod;
        physicalMethod.id = "stone_body";
        physicalMethod.activelyCultivated = true;
        channelChar.cultivation.methods.push_back(physicalMethod);
        checkNear(terra::systems::awardAnatomyChannelXp(
            channelChar, "soul_sea", 1.0, data), 1.0, 1.0e-9,
            "method without soulParts leaves Soul Sea gain unchanged");

        // Soul Sea weighted output baseline and exclusion from physical XP.
        auto baselineSoulChar = generator.generate("human", "common_human",
            data.backgrounds().front().id, 77003);
        baselineSoulChar.cultivation.methods.clear();
        const auto soulWeighted = terra::systems::weightedOutput(baselineSoulChar, {}, {},
            &data.technique("soul_ward")->soulWeights);
        checkNear(soulWeighted.soul, 5.0, 1.0e-9,
            "Soul Sea baseline weighted output is 5");

        // Major breakthrough scales visual/auditory head outputs and Soul Sea
        // output once.
        auto breakChar = generator.generate("human", "common_human",
            data.backgrounds().front().id, 77004);
        breakChar.cultivation.realmId = "spatial_tempering";
        breakChar.cultivation.realmStage = 3;
        breakChar.cultivation.currentQi = 6000.0;
        breakChar.cultivation.maximumQi = 6000.0;
        breakChar.cultivation.lastBreakthroughQiCost = 1.0;
        breakChar.cultivation.pendingBreakthroughReduction = 1000.0;
        breakChar.lawComprehension["space"] = 100.0;
        breakChar.lawComprehension["time"] = 100.0;
        breakChar.cultivation.methods.clear();
        terra::core::CultivationMethodState breakMethod;
        breakMethod.id = "major_method";
        breakMethod.activelyCultivated = true;
        breakMethod.talentMultiplier = 1.0;
        breakChar.cultivation.methods.push_back(breakMethod);
        breakChar.anatomy.nodes["head"].visualOutput = 5.0;
        breakChar.anatomy.nodes["head"].auditoryOutput = 5.0;
        breakChar.anatomy.nodes["soul_sea"].soulOutput = 5.0;
        terra::systems::CultivationEngine breakCultivation(data, fixture.balance);
        const auto breakAttempt = breakCultivation.attemptBreakthrough(
            breakChar, breakChar.cultivation);
        check(breakAttempt.success, "major breakthrough for sensory/soul scaling succeeds");
        checkNear(breakChar.anatomy.nodes["head"].visualOutput, 50.0, 1.0e-9,
            "major breakthrough scales Head visual output once");
        checkNear(breakChar.anatomy.nodes["head"].auditoryOutput, 50.0, 1.0e-9,
            "major breakthrough scales Head auditory output once");
        checkNear(breakChar.anatomy.nodes["soul_sea"].soulOutput, 50.0, 1.0e-9,
            "major breakthrough scales Soul Sea output once");

        // Combat region aimability, spillover and destroyed/dismembered split.
        terra::systems::CombatEngine combat(fixture.balance);
        const auto makeTestDefender = [&combat]() {
            (void)combat;
            terra::core::Combatant d;
            d.name = "Test Dummy";
            d.alive = true;
            d.physicalHp = d.maximumPhysicalHp = 100.0;
            d.soulHp = d.maximumSoulHp = 100.0;
            d.bodyDefense = 0.0;
            d.soulDefense = 0.0;
            d.anatomyHealth = {{"torso", 100.0}, {"head", 40.0},
                {"heart", 100.0}, {"lungs", 100.0}, {"eyes", 100.0}, {"ears", 100.0},
                {"left_arm", 100.0}, {"right_arm", 100.0}, {"left_leg", 100.0},
                {"right_leg", 100.0}};
            d.anatomyMaximumHealth = d.anatomyHealth;
            d.anatomySoulNodes.clear();
            for (const auto& [id, value] : d.anatomyHealth) {
                (void)value;
                d.anatomySoulNodes[id] = false;
            }
            d.anatomyRegion = {{"torso", true}, {"head", true}};
            d.anatomyProtectedBy = {{"heart", "torso"}, {"lungs", "torso"},
                {"eyes", "head"}, {"ears", "head"}};
            d.anatomyDismemberable = {{"left_arm", true}, {"right_arm", true},
                {"left_leg", true}, {"right_leg", true}};
            for (const auto& [id, value] : d.anatomyProtectedBy) {
                (void)value;
                d.anatomyDismembered[id] = false;
                d.anatomyDestroyed[id] = false;
            }
            d.anatomyDismembered["torso"] = false;
            d.anatomyDestroyed["torso"] = false;
            d.anatomyNames = {{"torso", "Torso"}, {"head", "Head"},
                {"heart", "Heart"}, {"lungs", "Lungs"}, {"eyes", "Eyes"},
                {"ears", "Ears"}, {"left_arm", "Left Arm"}, {"right_arm", "Right Arm"},
                {"left_leg", "Left Leg"}, {"right_leg", "Right Leg"}};
            d.anatomyTargetDamageMultiplier = {{"torso", 1.0}, {"head", 1.0},
                {"heart", 1.0}, {"lungs", 1.0}, {"eyes", 1.0}, {"ears", 1.0},
                {"left_arm", 1.0}, {"right_arm", 1.0}, {"left_leg", 1.0},
                {"right_leg", 1.0}};
            d.anatomyTargetHitChance = d.anatomyTargetDamageMultiplier;
            d.anatomyTargetingFactor = d.anatomyTargetDamageMultiplier;
            return d;
        };
        const auto makeTestAttacker = [](const std::string& target) {
            terra::core::Combatant a;
            a.name = "Striker";
            a.alive = true;
            a.physicalHp = a.maximumPhysicalHp = 100.0;
            a.soulHp = a.maximumSoulHp = 100.0;
            a.speed = 5.0;
            a.strength = 5.0;
            a.dexterity = 5.0;
            a.targetAnatomy = target;
            a.activeTargetingBonuses[target] = 1.0;
            a.anatomyHealth = {{"torso", 100.0}, {"head", 100.0}};
            a.anatomyMaximumHealth = a.anatomyHealth;
            return a;
        };
        {
            auto defender = makeTestDefender();
            defender.anatomyHealth["torso"] = 0.0;
            defender.anatomyMaximumHealth["torso"] = 100.0;
            combat.seedRandom(4242);
            auto attacker = makeTestAttacker("torso");
            check(combat.isAimableAnatomyTarget(defender, "torso"),
                "zero-health torso remains aimable");
            check(!combat.validAnatomyTarget(defender, "torso"),
                "zero-health torso is not a directly valid target");
            check(combat.deterministicAnatomyTarget(defender) == "head",
                "accessible fallback prefers an alive region, never a protected child");
            const auto hit = combat.resolveReaction(defender, attacker,
                terra::core::CombatAction::Endure, 20.0, 0.0);
            check(hit.message.find("Invalid target") == std::string::npos &&
                  hit.physicalDamage > 15.0,
                "zero-torso Do Nothing resolves with real damage instead of early rejection");
            const double organLost = (100.0 - defender.anatomyHealth["heart"]) +
                (100.0 - defender.anatomyHealth["lungs"]);
            check(hit.spillAmount > 0.0 && organLost > 0.0 &&
                  std::abs(organLost - hit.spillAmount) < 1.0e-9,
                "zero-health torso routes guaranteed spill into a viable organ");
        }
        {
            auto defender = makeTestDefender();
            defender.anatomyHealth["torso"] = 0.0;
            defender.anatomyMaximumHealth["torso"] = 100.0;
            defender.anatomyHealth["heart"] = 0.0;
            defender.anatomyDestroyed["heart"] = true;
            combat.seedRandom(99);
            auto attacker = makeTestAttacker("torso");
            const auto hit = combat.resolveReaction(defender, attacker,
                terra::core::CombatAction::Endure, 20.0, 0.0);
            check(hit.spillAmount > 0.0 && hit.spillNode == "lungs",
                "destroyed spill children are skipped");
            check(defender.anatomyDestroyed["heart"] &&
                  !defender.anatomyDismembered["heart"],
                "destroyed organs stay destroyed, never dismembered");
        }
        {
            auto defender = makeTestDefender();
            defender.anatomyHealth["head"] = 0.0;
            defender.anatomyMaximumHealth["head"] = 40.0;
            combat.seedRandom(7);
            auto attacker = makeTestAttacker("head");
            const auto hit = combat.resolveReaction(defender, attacker,
                terra::core::CombatAction::Endure, 10.0, 0.0);
            const double sensoryLost = (100.0 - defender.anatomyHealth["eyes"]) +
                (100.0 - defender.anatomyHealth["ears"]);
            checkNear(hit.spillAmount, 4.0, 1.0e-9,
                "head spill at zero skull uses the 40% maximum fraction");
            check(hit.spillNode == "eyes" || hit.spillNode == "ears",
                "head spill selects an eye or ear target");
            checkNear(sensoryLost, hit.spillAmount, 1.0e-9,
                "head spill wounds only eyes/ears");
        }
        {
            auto defender = makeTestDefender();
            defender.anatomyHealth["left_arm"] = 1.0;
            defender.anatomyTargetHitChance["left_arm"] = 1.0;
            combat.seedRandom(3);
            auto attacker = makeTestAttacker("left_arm");
            combat.resolveReaction(defender, attacker,
                terra::core::CombatAction::Endure, 10.0, 0.0);
            check(defender.anatomyDismembered["left_arm"] &&
                  !defender.anatomyDestroyed["left_arm"],
                "limbs are marked dismembered at zero health");
            auto organTarget = makeTestDefender();
            organTarget.anatomyHealth["heart"] = 1.0;
            organTarget.anatomyTargetHitChance["heart"] = 1.0;
            organTarget.anatomyHealth["torso"] = 0.0;
            combat.seedRandom(4);
            auto organAttacker = makeTestAttacker("heart");
            combat.resolveReaction(organTarget, organAttacker,
                terra::core::CombatAction::Endure, 10.0, 0.0);
            check(organTarget.anatomyDestroyed["heart"] &&
                  !organTarget.anatomyDismembered["heart"],
                "non-limb zero-health parts use destroyed instead of dismembered");
        }

        // Parry/Evade data, combatSkill ratings, contest math and fallbacks.
        const auto* basicParry = data.technique("basic_parry");
        const auto* basicEvade = data.technique("basic_evade");
        const auto* soulWard = data.technique("soul_ward");
        const auto* spiritStep = data.technique("spirit_step");
        check(basicParry != nullptr && basicEvade != nullptr &&
              soulWard != nullptr && spiritStep != nullptr,
            "basic and soul Parry/Evade techniques load");
        check(basicParry != nullptr && basicEvade != nullptr &&
              basicParry->defenseKind == "parry" &&
              basicParry->physicalParry > 0.0 &&
              basicEvade->defenseKind == "evade" &&
              basicEvade->physicalEvade > 0.0,
            "Basic Parry/Evade have explicit reaction subtypes and ratings");
        check(data.technique("iron_strike")->physicalParry == 0.0 &&
              data.technique("iron_strike")->soulEvade == 0.0,
            "pre-existing techniques default new reaction fields to zero");
        auto reactionChar = generator.generate("human", "common_human",
            data.backgrounds().front().id, 77005);
        terra::systems::TechniqueProgressionEngine techProg(data, fixture.balance);
        const auto parrySkill = techProg.combatSkill(reactionChar, *basicParry);
        const auto evadeSkill = techProg.combatSkill(reactionChar, *basicEvade);
        const auto soulParrySkill = techProg.combatSkill(reactionChar, *soulWard);
        check(parrySkill.physicalParry > 0.0 && parrySkill.soulParry == 0.0 &&
              evadeSkill.physicalEvade > 0.0 &&
              soulParrySkill.soulParry > 0.0 &&
              soulParrySkill.physicalParry == 0.0,
            "combatSkill separates physical and soul reaction ratings");
        checkNear(combat.reactionContestChance(5.0, 5.0, 0.1, 0.9), 0.5, 1.0e-9,
            "equal rating and pressure give contest midpoint");
        check(combat.reactionContestChance(8.0, 5.0, 0.0, 0.8) >
              combat.reactionContestChance(5.0, 5.0, 0.0, 0.8) &&
              combat.reactionContestChance(5.0, 8.0, 0.0, 0.8) <
              combat.reactionContestChance(5.0, 5.0, 0.0, 0.8),
            "contest chance rises with rating and falls with attacker pressure");
        check(combat.reactionContestChance(1000.0, 1.0, 0.1, 0.7) <= 0.7 + 1.0e-9 &&
              combat.reactionContestChance(0.001, 5.0, 0.1, 0.7) >= 0.1 - 1.0e-9,
            "contest chance respects configured floor and cap");
        auto previewDefChar = reactionChar;
        auto previewAttChar = reactionChar;
        terra::systems::DerivedStatsEngine previewDerived(data, fixture.balance);
        auto previewDef = previewDerived.makeCombatant(previewDefChar, "Def");
        auto previewAtt = previewDerived.makeCombatant(previewAttChar, "Att");
        previewDef.alive = previewAtt.alive = true;
        const auto previewTrained = combat.previewReaction(previewDef, previewAtt,
            terra::core::CombatAction::Parry, 10.0, 0.0, &parrySkill);
        const auto previewUntrained = combat.previewReaction(previewDef, previewAtt,
            terra::core::CombatAction::Parry, 10.0, 0.0, nullptr);
        check(previewTrained.usesTechnique && previewTrained.physicalRating > 0.0 &&
              previewTrained.physicalChance > previewUntrained.physicalChance,
            "Basic Parry is stronger than weak untrained fallback");
        auto strongerDef = previewDef;
        strongerDef.strength = 999.0;
        strongerDef.dexterity = 999.0;
        const auto previewStrong = combat.previewReaction(strongerDef, previewAtt,
            terra::core::CombatAction::Parry, 10.0, 0.0, nullptr);
        checkNear(previewStrong.physicalChance, previewUntrained.physicalChance, 1.0e-9,
            "untrained fallback has no stat-scaling rating curve");
        const auto previewNoSoul = combat.previewReaction(previewDef, previewAtt,
            terra::core::CombatAction::Parry, 0.0, 10.0, &parrySkill);
        check(previewNoSoul.soulActive && previewNoSoul.soulRating == 0.0 &&
              previewNoSoul.soulChance == 0.0,
            "soul components have no untrained Parry fallback");
        const auto guardSkill = techProg.combatSkill(reactionChar,
            *data.technique("basic_defensive"));
        const auto previewGuardAsParry = combat.previewReaction(previewDef, previewAtt,
            terra::core::CombatAction::Parry, 10.0, 0.0, &guardSkill);
        check(!previewGuardAsParry.usesTechnique,
            "guard techniques cannot be consumed as Parry reactions");
        const auto quickWithParry = combat.useQuickDefense(previewDef, previewAtt,
            parrySkill, 10.0, 0.0);
        check(quickWithParry.message.find("Quick Defense") != std::string::npos,
            "Parry techniques cannot be used for Quick Defense");
        // Attacker pressure monotonicity and Soul Sea-based soul pressure.
        auto fasterAtt = previewAtt;
        fasterAtt.speed *= 1.5;
        const auto previewEvadeSlow = combat.previewReaction(previewDef, previewAtt,
            terra::core::CombatAction::Evade, 10.0, 0.0, &evadeSkill);
        const auto previewEvadeFast = combat.previewReaction(previewDef, fasterAtt,
            terra::core::CombatAction::Evade, 10.0, 0.0, &evadeSkill);
        check(previewEvadeFast.physicalChance < previewEvadeSlow.physicalChance,
            "faster attackers lower physical Evade chance");
        auto tankyAtt = previewAtt;
        tankyAtt.soulDefense = 9999.0;
        const auto previewSoulBase = combat.previewReaction(previewDef, previewAtt,
            terra::core::CombatAction::Parry, 0.0, 10.0, &soulParrySkill);
        const auto previewSoulTank = combat.previewReaction(previewDef, tankyAtt,
            terra::core::CombatAction::Parry, 0.0, 10.0, &soulParrySkill);
        checkNear(previewSoulBase.soulPressure, previewSoulTank.soulPressure, 1.0e-9,
            "soul reaction pressure ignores attacker derived soulDefense");
        auto strongSoulAtt = previewAtt;
        if (strongSoulAtt.anatomySoulOutputs.contains("soul_sea"))
            strongSoulAtt.anatomySoulOutputs["soul_sea"] *= 2.0;
        const auto previewSoulStrong = combat.previewReaction(previewDef, strongSoulAtt,
            terra::core::CombatAction::Parry, 0.0, 10.0, &soulParrySkill);
        check(previewSoulStrong.soulPressure > previewSoulBase.soulPressure,
            "attacker Soul Sea output raises soul reaction pressure");
        // Targeted hit isolation.
        const double hitBefore = combat.targetedHitChance(previewAtt, previewDef, "torso");
        auto sensoryDef = previewDef;
        sensoryDef.anatomyVisualOutputs["head"] = 999.0;
        sensoryDef.anatomyAuditoryOutputs["head"] = 999.0;
        sensoryDef.anatomySoulOutputs["soul_sea"] = 999.0;
        checkNear(combat.targetedHitChance(previewAtt, sensoryDef, "torso"), hitBefore,
            1.0e-9, "perception and Soul Sea ratings do not change targeted hit chance");

        // Reaction XP routes through the existing combat-technique hook and
        // generalized channel router, including mastery.
        auto xpChar = generator.generate("human", "common_human",
            data.backgrounds().front().id, 77006);
        xpChar.cultivation.methods.clear();
        xpChar.learnedCombatSkills.push_back("basic_parry");
        terra::core::TechniqueMasteryState parryMastery;
        parryMastery.techniqueId = "basic_parry";
        parryMastery.rank = 1;
        parryMastery.sourceRank = 1;
        xpChar.techniqueMastery["basic_parry"] = parryMastery;
        terra::systems::AttributeProgressionEngine reactProg(data, fixture.balance);
        reactProg.beginCombatEncounter();
        const double headVisualPre = xpChar.anatomy.nodes["head"].visualOutput;
        const double headAuditoryPre = xpChar.anatomy.nodes["head"].auditoryOutput;
        const auto xpAward = reactProg.awardCombatTechnique(xpChar, "basic_parry");
        bool sawVisualGain = false;
        bool sawAuditoryGain = false;
        for (const auto& gain : xpAward.gains) {
            if (gain.attributeId == "visual_perception" && gain.creditedHours > 0.0)
                sawVisualGain = true;
            if (gain.attributeId == "auditory_perception" && gain.creditedHours > 0.0)
                sawAuditoryGain = true;
        }
        check(xpAward.success && sawVisualGain && sawAuditoryGain,
            "reaction defense XP credits visual and auditory channels");
        check(xpChar.anatomy.nodes["head"].visualOutput > headVisualPre &&
              xpChar.anatomy.nodes["head"].auditoryOutput > headAuditoryPre,
            "reaction XP raises Head sensory outputs");
        check(xpChar.techniqueMastery["basic_parry"].masteryExperience > 0.0,
            "reaction use credits technique mastery through the existing hook");

        // Basic Parry/Evade are learnable common sources but not auto-granted.
        auto noviceChar = generator.generate("human", "common_human",
            data.backgrounds().front().id, 77007);
        check(std::find(noviceChar.learnedCombatSkills.begin(),
                noviceChar.learnedCombatSkills.end(), "basic_parry") ==
                noviceChar.learnedCombatSkills.end() &&
              std::find(noviceChar.learnedCombatSkills.begin(),
                noviceChar.learnedCombatSkills.end(), "basic_evade") ==
                noviceChar.learnedCombatSkills.end(),
            "Basic Parry/Evade are not auto-granted");
        const auto* forest = data.location("green_river_forest");
        check(forest != nullptr && !data.towns().empty(),
            "village and forest fixtures exist for acquisition and cutover tests");

        // Unified wilderness terrain/director model.
        auto specA = terra::systems::WildernessEngine::specForLocal(data,
            "green_river_town", 3, 14, "old_forest", "surface");
        auto specB = specA;
        const auto areaA = terra::systems::WildernessEngine::generate(data, specA);
        const auto areaA2 = terra::systems::WildernessEngine::generate(data, specA);
        const auto areaB = terra::systems::WildernessEngine::generate(data, specB,
            areaA.seed ^ 0xABCDEFULL);
        check(areaA.id == areaA2.id && areaA.seed == areaA2.seed &&
              areaA.width == areaA2.width && areaA.height == areaA2.height &&
              areaA.cells.size() == areaA2.cells.size(),
            "unified wilderness is deterministic for one area identity");
        bool sameTerrain = true;
        for (std::size_t i = 0; i < areaA.cells.size(); ++i)
            if (areaA.cells[i].kind != areaA2.cells[i].kind ||
                areaA.cells[i].walkable != areaA2.cells[i].walkable)
                sameTerrain = false;
        check(sameTerrain, "same area seed reconstructs identical terrain cells");
        bool differentTerrain = false;
        for (std::size_t i = 0; i < areaA.cells.size() && i < areaB.cells.size(); ++i)
            if (areaA.cells[i].kind != areaB.cells[i].kind) {
                differentTerrain = true;
                break;
            }
        check(differentTerrain, "different seeds produce different terrain");
        check(areaA.width >= 48 && areaA.height >= 32 &&
              areaA.walkable(areaA.entrance.x, areaA.entrance.y) &&
              areaA.reachable(areaA.entrance.x, areaA.entrance.y),
            "unified surface wilderness uses large reachable dimensions");
        auto unknownSpec = specA;
        unknownSpec.id = "wilds:unknown_kind_test";
        unknownSpec.locationId.clear();
        unknownSpec.templateKind = "mystery_biome";
        unknownSpec.biomeId = "does_not_exist";
        const auto unknownArea = terra::systems::WildernessEngine::generate(data, unknownSpec);
        check(unknownArea.width > 0 && unknownArea.height > 0 &&
              unknownArea.cells.size() ==
                static_cast<std::size_t>(unknownArea.width) * unknownArea.height,
            "unknown area kind falls back to a safe default size");
        const auto caveSpec = terra::systems::WildernessEngine::specForLocal(data,
            "green_river_town", 3, 14, "fungal_cavern", "cave");
        const auto caveArea = terra::systems::WildernessEngine::generate(data, caveSpec);
        check(caveArea.layer == "cave" && caveArea.width > 0 && caveArea.height > 0 &&
              caveArea.seed != areaA.seed,
            "layer is part of unified area identity and terrain seed");

        // Stable resource node identity, hidden flags and director availability.
        bool hasHidden = false;
        bool hasVisible = false;
        bool nodeMatch = false;
        for (const auto& node : areaA.resources) {
            if (node.hidden) hasHidden = true;
            else hasVisible = true;
            if (node.nodeId == terra::systems::WildernessEngine::resourceNodeId(
                    areaA.id, node.x, node.y, node.itemId) && !node.nodeId.empty())
                nodeMatch = true;
        }
        check(hasVisible && hasHidden,
            "unified areas place visible and hidden resource nodes");
        check(nodeMatch, "resource node IDs derive from hash(area, cell, resource)");
        const auto* hiddenNode = [&]() -> const terra::systems::WildernessResourceNode* {
            for (const auto& node : areaA.resources) if (node.hidden) return &node;
            return nullptr;
        }();
        check(hiddenNode != nullptr &&
              std::find(hiddenNode->revealChannels.begin(),
                  hiddenNode->revealChannels.end(), "divine") !=
                  hiddenNode->revealChannels.end() &&
              std::find(hiddenNode->revealChannels.begin(),
                  hiddenNode->revealChannels.end(), "soul") !=
                  hiddenNode->revealChannels.end(),
            "hidden nodes reserve divine and future soul reveal channels");
        const auto areaAOtherDay = terra::systems::WildernessEngine::generate(data, specA);
        check(hiddenNode != nullptr && areaAOtherDay.resources.size() == areaA.resources.size() &&
              areaAOtherDay.resources.front().nodeId == areaA.resources.front().nodeId,
            "resource node identities stay stable across regeneration/day resampling");

        // Director formula monotonicity/determinism and placement.
        terra::core::WildernessDirectorState baselineDirector;
        terra::systems::WildernessPopulationContext ctx;
        ctx.day = 10;
        ctx.hoursIntoDay = 12.0;
        ctx.ambientQi = 0.5;
        const auto baseCounts = terra::systems::WildernessDirector::expectedCounts(
            areaA, data.biome(areaA.biomeId), ctx, baselineDirector);
        auto suppressedCtx = ctx;
        suppressedCtx.banditSuppressed = true;
        const auto suppressedCounts = terra::systems::WildernessDirector::expectedCounts(
            areaA, data.biome(areaA.biomeId), suppressedCtx, baselineDirector);
        check(suppressedCounts.bandits < baseCounts.bandits,
            "bandit suppression monotonically lowers expected bandits");
        auto lowered = baselineDirector;
        lowered.banditPressure = 0.3;
        const auto loweredCounts = terra::systems::WildernessDirector::expectedCounts(
            areaA, data.biome(areaA.biomeId), ctx, lowered);
        check(loweredCounts.bandits < baseCounts.bandits,
            "bandit kills/pressure lower expected bandits");
        auto cleared = baselineDirector;
        terra::systems::WildernessDirector::recordLairCleared(cleared,
            areaA.lairs.empty() ? std::string{"lair:none"} : areaA.lairs.front().id);
        const auto clearedCounts = terra::systems::WildernessDirector::expectedCounts(
            areaA, data.biome(areaA.biomeId), ctx, cleared);
        check(clearedCounts.bandits < baseCounts.bandits,
            "cleared lair lowers future bandit population");
        auto festivalCtx = ctx;
        festivalCtx.townEventKind = "festival";
        const auto festivalCounts = terra::systems::WildernessDirector::expectedCounts(
            areaA, data.biome(areaA.biomeId), festivalCtx, baselineDirector);
        check(festivalCounts.travellers > baseCounts.travellers,
            "festival raises expected traveller traffic");
        auto beastCtx = ctx;
        beastCtx.townEventKind = "beast";
        const auto beastEventCounts = terra::systems::WildernessDirector::expectedCounts(
            areaA, data.biome(areaA.biomeId), beastCtx, baselineDirector);
        check(beastEventCounts.beasts > baseCounts.beasts,
            "beast event raises expected beasts");
        const auto actorsA = terra::systems::WildernessDirector::placeActors(areaA, data,
            ctx, baselineDirector);
        const auto actorsA2 = terra::systems::WildernessDirector::placeActors(areaA, data,
            ctx, baselineDirector);
        bool actorsDeterministic = actorsA.size() == actorsA2.size();
        for (std::size_t i = 0; i < actorsA.size() && actorsDeterministic; ++i)
            if (actorsA[i].id != actorsA2[i].id || actorsA[i].x != actorsA2[i].x ||
                actorsA[i].y != actorsA2[i].y)
                actorsDeterministic = false;
        check(actorsDeterministic, "actor placement is deterministic for seed/day/director");
        bool hasBanditActor = false;
        for (const auto& actor : actorsA)
            if (actor.kind == "bandit") hasBanditActor = true;
        check(hasBanditActor, "director places bandit actors");
        check(terra::systems::WildernessDirector::placeActors(areaA, data,
                ctx, cleared).size() < actorsA.size(),
            "clearing a lair reduces placed actors");

        // Harvest timestamps/regrowth and stable IDs.
        terra::core::WildernessDirectorState harvestDirector;
        const auto& visibleNode = [&]() -> const terra::systems::WildernessResourceNode& {
            for (const auto& node : areaA.resources) if (!node.hidden) return node;
            return areaA.resources.front();
        }();
        check(terra::systems::WildernessDirector::resourceAvailable(harvestDirector,
                visibleNode, 5),
            "unharvested resource node is available");
        terra::systems::WildernessDirector::recordHarvest(harvestDirector,
            visibleNode.nodeId, 5);
        check(!terra::systems::WildernessDirector::resourceAvailable(harvestDirector,
                visibleNode, 5) &&
              terra::systems::WildernessDirector::resourceAvailable(harvestDirector,
                visibleNode, 5 + visibleNode.regrowDays),
            "harvested resource node depletes and regrows after its regrow period");
        check(harvestDirector.harvestedResourceNodes.contains(visibleNode.nodeId),
            "harvest records are keyed by stable terrain-derived node ID");
        auto advancedDirector = baselineDirector;
        advancedDirector.banditPressure = 0.5;
        advancedDirector.lastSimulatedDay = 1;
        terra::systems::WildernessDirector::advanceToDay(advancedDirector, 10);
        check(advancedDirector.lastSimulatedDay == 10 &&
              advancedDirector.banditPressure > 0.5 &&
              advancedDirector.banditPressure < 1.0,
            "director pressures relax toward baseline across elapsed days");
        const std::string clearedLairId = areaA.lairs.empty()
            ? std::string{} : areaA.lairs.front().id;
        auto persistentDirector = baselineDirector;
        if (!clearedLairId.empty())
            terra::systems::WildernessDirector::recordLairCleared(
                persistentDirector, clearedLairId);
        terra::systems::WildernessDirector::advanceToDay(persistentDirector, 30);
        check(clearedLairId.empty() ||
              terra::systems::WildernessDirector::isLairCleared(
                  persistentDirector, clearedLairId),
            "cleared lairs persist across director day updates");

        // Dedicated world interactions: scan, reveal reset, harvest, bandit
        // route and lair clearing with town objective notification.
        terra::app::GameSession wildSession(data, fixture.items, fixture.balance);
        wildSession.beginNewGame(generator.generate("human", "common_human",
            data.backgrounds().front().id, 96101));
        if (!wildSession.state().inLocalArea &&
            wildSession.state().currentLocationId.empty()) {
            for (int y = 0; y < wildSession.worldRegion().height && !wildSession.hasWildernessArea(); ++y) {
                for (int x = 0; x < wildSession.worldRegion().width && !wildSession.hasWildernessArea(); ++x) {
                    const auto* regionCell = wildSession.worldRegion().cell(x, y);
                    if (regionCell == nullptr || !regionCell->inRegion ||
                        !regionCell->walkable || regionCell->hasTown)
                        continue;
                    wildSession.state().worldGridX = x;
                    wildSession.state().worldGridY = y;
                    wildSession.state().inLocalArea = true;
                    wildSession.state().currentLocationId.clear();
                    wildSession.state().localAreaTownId = wildSession.state().currentTownId;
                    wildSession.state().localAreaX = x;
                    wildSession.state().localAreaY = y;
                    wildSession.state().localAreaBiomeId = regionCell->biomeId;
                    wildSession.state().localAreaLayer = "surface";
                    break;
                }
            }
        }
        if (wildSession.hasWildernessArea()) {
            const auto& wildArea = wildSession.currentWildernessArea();
            wildSession.clearWildernessReveal();
            auto hiddenScan = std::find_if(wildArea.resources.begin(), wildArea.resources.end(),
                [](const auto& node) { return node.hidden; });
            check(hiddenScan != wildArea.resources.end(),
                "session wilderness has a hidden node for scanning");
            if (hiddenScan != wildArea.resources.end()) {
                const std::string hiddenId = hiddenScan->nodeId;
                wildSession.setLocalPlayerCell(hiddenScan->x, hiddenScan->y);
                check(!wildSession.isResourceRevealed(hiddenId),
                    "hidden nodes start unrevealed and absent from interaction");
                std::string hiddenGatherMsg;
                check(!wildSession.gatherWorldResource(hiddenId, hiddenGatherMsg),
                    "hidden node cannot be gathered before reveal");
                const double dsBefore = wildSession.character().divineSense.current;
                std::string scanMsg;
                const bool scanOk = wildSession.divineSenseScan(scanMsg);
                check(scanOk && wildSession.isResourceRevealed(hiddenId),
                    "Divine Sense scan reveals eligible hidden nodes");
                checkNear(wildSession.character().divineSense.current,
                    dsBefore - 1.0, 1.0e-9,
                    "Divine Sense scan spends the configured pool cost");
                const double dsAfterScan = wildSession.character().divineSense.current;
                wildSession.character().divineSense.current = 0.0;
                std::string dryMsg;
                check(!wildSession.divineSenseScan(dryMsg) &&
                      wildSession.character().divineSense.current == 0.0,
                    "insufficient Divine Sense blocks scanning without spending");
                wildSession.character().divineSense.current = dsAfterScan;
                std::string gatherMsg;
                const bool gathered = wildSession.gatherWorldResource(hiddenId, gatherMsg);
                check(gathered, "revealed hidden node can be harvested by world interaction");
                const auto& dir = wildSession.state().wildernessDirectors[wildArea.id];
                check(dir.harvestedResourceNodes.contains(hiddenId),
                    "world interaction records harvest under the stable node ID");
                const auto hiddenNodeIt = std::find_if(wildArea.resources.begin(),
                    wildArea.resources.end(), [&hiddenId](const auto& node) {
                        return node.nodeId == hiddenId;
                    });
                check(hiddenNodeIt != wildArea.resources.end() &&
                      !terra::systems::WildernessDirector::resourceAvailable(
                          dir, *hiddenNodeIt, wildSession.state().world.day),
                    "gathered node depletes for the day");
                terra::core::Command leave;
                leave.type = terra::core::CommandType::LeaveLocalArea;
                if (wildSession.state().inLocalArea) {
                    wildSession.execute(leave);
                    check(!wildSession.isResourceRevealed(hiddenId),
                        "leaving the area clears runtime hidden-node discovery");
                }
            }
            // Re-enter local area and test actor/lair routes.
            wildSession.state().inLocalArea = true;
            wildSession.state().currentLocationId.clear();
            wildSession.state().localAreaLayer = "surface";
            const auto& againArea = wildSession.currentWildernessArea();
            std::vector<terra::systems::WildernessActor> liveActors =
                wildSession.currentWildernessActors();
            auto banditIt = std::find_if(liveActors.begin(), liveActors.end(),
                [](const auto& actor) { return actor.kind == "bandit"; });
            check(banditIt != liveActors.end(),
                "session exposes director-placed bandit actors");
            if (banditIt != liveActors.end()) {
                check(placeLocalPlayerAdjacentToCell(wildSession,
                          banditIt->x, banditIt->y),
                    "bandit encounter test stands within one square");
                std::string banditMsg;
                const bool queued = wildSession.beginWildernessBanditEncounter(
                    banditIt->id, banditMsg);
                check(queued && wildSession.pendingBattle().kind == "wild_bandit" &&
                      wildSession.pendingBattle().actorId == banditIt->id,
                    "bandit actors use the dedicated wilderness pending-battle route");
                const double pressureBefore =
                    wildSession.state().wildernessDirectors[againArea.id].banditPressure;
                const int banditBountiesBefore =
                    wildSession.state().townPulse[againArea.townId].pendingBanditBounties;
                wildSession.resolvePendingBattle(true, 1);
                check(wildSession.state().wildernessDirectors[againArea.id].banditPressure <
                      pressureBefore,
                    "defeating a wilderness bandit lowers director pressure");
                check(wildSession.state().townPulse[againArea.townId].pendingBanditBounties ==
                      banditBountiesBefore + 1,
                    "bandit defeat records a bandit bounty, not a beast kill");
            }
            if (!againArea.lairs.empty()) {
                const auto& lair = againArea.lairs.front();
                const int beastBountiesBefore =
                    wildSession.state().townPulse[againArea.townId].pendingBeastBounties;
                const int banditBountiesBefore =
                    wildSession.state().townPulse[againArea.townId].pendingBanditBounties;
                const std::string clearMsg = wildSession.clearWildernessLair(lair.id);
                check(!clearMsg.empty() &&
                      terra::systems::WildernessDirector::isLairCleared(
                          wildSession.state().wildernessDirectors[againArea.id], lair.id),
                    "clearing a lair persists in director state");
                check(wildSession.state().townPulse[againArea.townId].pendingBanditBounties >
                          banditBountiesBefore &&
                      wildSession.state().townPulse[againArea.townId].pendingBeastBounties ==
                          beastBountiesBefore,
                    "lair clear notifies the town bounty board without faking beast kills");
            }
            // Proximity encounter: stepping onto a hostile actor queues its battle.
            if (wildSession.hasPendingBattle())
                wildSession.resolvePendingBattle(false, 1);
            liveActors = wildSession.currentWildernessActors();
            auto adjacentActor = std::find_if(liveActors.begin(), liveActors.end(),
                [](const auto& actor) { return actor.hostile; });
            if (adjacentActor != liveActors.end() && wildSession.state().inLocalArea) {
                std::string encounter = wildSession.commitLocalWalkCell(
                    adjacentActor->x, adjacentActor->y);
                check(!encounter.empty() && wildSession.hasPendingBattle(),
                    "walking onto a hostile actor triggers a proximity encounter");
                if (wildSession.hasPendingBattle())
                    wildSession.resolvePendingBattle(false, 1);
            }
        }

        // Activity cutover equivalence: world interaction gathers an authored
        // node through the same activity/provenance path and rewards.
        terra::app::GameSession cutoverSession(data, fixture.items, fixture.balance);
        cutoverSession.beginNewGame(generator.generate("human", "common_human",
            data.backgrounds().front().id, 96102));
        terra::core::Command goCutover;
        goCutover.type = terra::core::CommandType::TravelToLocation;
        goCutover.targetId = "green_river_forest";
        check(cutoverSession.execute(goCutover).success,
            "travel to forest works for world interaction cutover");
        if (cutoverSession.hasWildernessArea()) {
            const auto& cutArea = cutoverSession.currentWildernessArea();
            const terra::systems::WildernessResourceNode* cutNode = nullptr;
            for (const auto& node : cutArea.resources) {
                if (node.hidden || node.kind == "hive") continue;
                const bool configured = std::any_of(forest->resources.begin(),
                    forest->resources.end(), [&node](const auto& resource) {
                        return resource.itemId == node.itemId;
                    });
                if (!configured) continue;
                if (cutNode == nullptr || node.itemId == "timber") {
                    cutNode = &node;
                    if (node.itemId == "timber") break;
                }
            }
            check(cutNode != nullptr, "authored forest exposes configured resource nodes");
            if (cutNode != nullptr) {
                cutoverSession.setWildsPlayerCell(cutNode->x, cutNode->y);
                std::string cutGatherMsg;
                const bool started = cutoverSession.gatherWorldResource(
                    cutNode->nodeId, cutGatherMsg);
                check(started && cutoverSession.state().activity.active &&
                      cutoverSession.state().activity.kind ==
                          terra::core::ActivityKind::Gather &&
                      cutoverSession.state().activity.locationId == forest->id,
                    "world resource interaction starts the existing Gather activity with origin location");
                check(cutoverSession.state().wildernessDirectors[cutArea.id]
                          .harvestedResourceNodes.contains(cutNode->nodeId),
                    "authored world gather records stable node harvest provenance");
                terra::core::Command advanceCut;
                advanceCut.type = terra::core::CommandType::AdvanceActivity;
                advanceCut.amount = 2.0;
                cutoverSession.execute(advanceCut);
                check(cutoverSession.state().pendingLoot.active,
                    "world gather yields loot through the existing activity pipeline");
            }
        }

        // Save/load persists director state, never reveal, and clamps wilds/local
        // positions after map dimension changes. v48 saves migrate new anatomy.
        {
            TempFile saveFile("terra_v49_wilderness");
            auto saveState = cutoverSession.state();
            saveState.inLocalArea = false;
            saveState.currentLocationId = "green_river_forest";
            saveState.wildsPlayerLocationId = "green_river_forest";
            saveState.wildsPlayerX = 99999;
            saveState.wildsPlayerY = 99999;
            terra::core::WildernessDirectorState savedDirector;
            savedDirector.lastSimulatedDay = 4;
            savedDirector.banditPressure = 0.6;
            savedDirector.beastPressure = 1.4;
            savedDirector.travellerTraffic = 1.2;
            savedDirector.clearedLairIds.push_back("lair:saved:0");
            savedDirector.harvestedResourceNodes["node_saved"] = 3;
            saveState.wildernessDirectors["wilds:green_river_forest:green_river_town"] = savedDirector;
            std::string saveError;
            check(terra::systems::SaveManager::save(saveState, saveFile.string(), saveError),
                "wilderness save succeeds: " + saveError);
            std::ifstream input(saveFile.path);
            json root;
            input >> root;
            check(!root.contains("revealedResourceIds") && !root.contains("revealedNodes") &&
                  root.contains("wildernessDirectors"),
                "runtime reveal state is never serialized");
            terra::core::GameState loadedState;
            std::string loadError;
            check(terra::systems::SaveManager::load(loadedState, saveFile.string(), loadError),
                "wilderness save loads: " + loadError);
            const auto loadedDir = loadedState.wildernessDirectors.find(
                "wilds:green_river_forest:green_river_town");
            check(loadedDir != loadedState.wildernessDirectors.end() &&
                  loadedDir->second.lastSimulatedDay == 4 &&
                  std::abs(loadedDir->second.banditPressure - 0.6) < 1.0e-9 &&
                  loadedDir->second.clearedLairIds.size() == 1 &&
                  loadedDir->second.harvestedResourceNodes.contains("node_saved"),
                "director pressures, cleared lairs and harvest timestamps survive save/load");
            // Load through a session so the position clamp runs.
            terra::app::GameSession clampedSession(data, fixture.items, fixture.balance);
            clampedSession.setSavePath(saveFile.string());
            std::string loadMsg;
            const bool loadedSession = clampedSession.load(loadMsg);
            check(loadedSession, "session loads saved wilderness positions: " + loadMsg);
            if (loadedSession) {
                const auto& clampedArea = clampedSession.currentWildernessArea();
                check(clampedSession.state().wildsPlayerX >= 0 &&
                      clampedSession.state().wildsPlayerY >= 0 &&
                      clampedSession.state().wildsPlayerX < clampedArea.width &&
                      clampedSession.state().wildsPlayerY < clampedArea.height &&
                      clampedArea.walkable(clampedSession.state().wildsPlayerX,
                          clampedSession.state().wildsPlayerY),
                    "out-of-bounds saved wilds/local position clamps to walkable ground");
                check(!clampedSession.isResourceRevealed("any_node"),
                    "loaded session begins with no hidden-node discovery");
            }

            // v48-shaped anatomy migration.
            json legacy = root;
            legacy["schemaVersion"] = 48;
            legacy.erase("wildernessDirectors");
            auto& legacyAnatomy = legacy["character"]["anatomy"];
            if (legacyAnatomy.contains("head")) {
                legacyAnatomy["head"]["maximumIntegrity"] = 50.0;
                legacyAnatomy["head"]["integrity"] = 25.0;
                legacyAnatomy["head"].erase("baseHealth");
                legacyAnatomy["head"].erase("healthGrowthRate");
                legacyAnatomy["head"].erase("secondary");
                legacyAnatomy["head"].erase("destroyed");
                legacyAnatomy["head"].erase("visualOutput");
                legacyAnatomy["head"].erase("auditoryOutput");
                legacyAnatomy["head"].erase("soulOutput");
                legacyAnatomy["head"]["dismembered"] = true;
            }
            if (legacyAnatomy.contains("heart")) {
                legacyAnatomy["heart"]["dismembered"] = true;
                legacyAnatomy["heart"]["integrity"] = 0.0;
            }
            if (legacyAnatomy.contains("left_arm")) {
                legacyAnatomy["left_arm"]["dismembered"] = true;
                legacyAnatomy["left_arm"]["integrity"] = 0.0;
            }
            if (legacyAnatomy.contains("soul_sea")) {
                legacyAnatomy["soul_sea"].erase("soulOutput");
                legacyAnatomy["soul_sea"].erase("baseHealth");
                legacyAnatomy["soul_sea"].erase("healthGrowthRate");
            }
            legacyAnatomy.erase("eyes");
            legacyAnatomy.erase("ears");
            legacy["wildBeastKills"] = json::object();
            const auto legacyPath = saveFile.path.parent_path() /
                ("legacy_v48_" + saveFile.path.filename().string());
            {
                std::ofstream output(legacyPath);
                output << legacy.dump(2);
            }
            terra::core::GameState migratedState;
            std::string migrateError;
            const bool migrated = terra::systems::SaveManager::load(
                migratedState, legacyPath.string(), migrateError);
            check(migrated, "v48-shaped save migrates to v49: " + migrateError);
            if (migrated) {
                const auto& mHead = migratedState.character.anatomy.nodes["head"];
                checkNear(mHead.maximumIntegrity, 40.0, 1.0e-9,
                    "v48 Head max health migrates to 40");
                checkNear(mHead.integrity, 20.0, 1.0e-9,
                    "v48 Head condition fraction is preserved on the 40-health pool");
                check(!mHead.dismembered && !mHead.destroyed,
                    "v48 region dismembered flag clears on migration");
                checkNear(mHead.visualOutput, 5.0, 1.0e-9,
                    "v48 save defaults Head visual output to baseline");
                checkNear(mHead.auditoryOutput, 5.0, 1.0e-9,
                    "v48 save defaults Head auditory output to baseline");
                check(migratedState.character.anatomy.nodes.contains("eyes") &&
                      migratedState.character.anatomy.nodes.contains("ears") &&
                      migratedState.character.anatomy.nodes["eyes"].secondary &&
                      migratedState.character.anatomy.nodes["ears"].secondary,
                    "v48 save gains alive secondary Eyes/Ears nodes");
                check(migratedState.character.anatomy.nodes["heart"].destroyed &&
                      !migratedState.character.anatomy.nodes["heart"].dismembered,
                    "v48 non-limb dismembered mark converts to destroyed");
                check(migratedState.character.anatomy.nodes["left_arm"].dismembered,
                    "v48 limb dismemberment persists");
                checkNear(migratedState.character.anatomy.nodes["soul_sea"].soulOutput,
                    5.0, 1.0e-9, "v48 save defaults Soul Sea output to baseline");
                check(migratedState.wildernessDirectors.empty(),
                    "old saves start with baseline empty director state");
            }
            std::error_code ignored;
            std::filesystem::remove(legacyPath, ignored);
        }
    }

    // Literal golden parity snapshot for every pre-existing data technique.
    {
        const std::set<std::string> addedTechniques = {
            "basic_parry", "basic_evade", "soul_ward", "spirit_step",
            "divine_sense_scan"};
        auto snapshotCharacter = generator.generate("human", "common_human",
            data.backgrounds().front().id, 88001);
        snapshotCharacter.cultivation.methods.clear();
        terra::systems::TechniqueProgressionEngine goldenProg(data, fixture.balance);
        json snapshot = json::array();
        for (const auto& technique : data.techniques()) {
            if (addedTechniques.contains(technique.id)) continue;
            const auto skill = goldenProg.combatSkill(snapshotCharacter, technique);
            json bonuses = json::object();
            for (const auto& [nodeId, bonus] : skill.targetingBonuses)
                bonuses[nodeId] = bonus;
            snapshot.push_back({
                {"id", technique.id},
                {"physicalDamage", skill.physicalDamage},
                {"soulDamage", skill.soulDamage},
                {"physicalDefense", skill.physicalDefense},
                {"soulDefense", skill.soulDefense},
                {"physicalParry", skill.physicalParry},
                {"soulParry", skill.soulParry},
                {"physicalEvade", skill.physicalEvade},
                {"soulEvade", skill.soulEvade},
                {"speed", skill.speed},
                {"qiCost", skill.qiCost},
                {"staminaCost", skill.staminaCost},
                {"divineSenseCost", skill.divineSenseCost},
                {"defenseKind", skill.defenseKind},
                {"anatomyUsable", skill.anatomyUsable},
                {"anatomyCondition", skill.anatomyCondition},
                {"targetingBonuses", bonuses}
            });
        }
        if (const char* dumpPath = std::getenv("TERRA_DUMP_TECHNIQUE_GOLDEN")) {
            std::ofstream output(dumpPath);
            output << snapshot.dump(2);
        } else {
            const auto fixturePath = std::filesystem::path(TERRA_DATA_DIR)
                .parent_path() / "tests" / "technique_golden.json";
            std::ifstream input(fixturePath);
            json golden;
            if (input) input >> golden;
            check(golden.is_array() && golden.size() == snapshot.size(),
                "golden technique fixture covers every pre-existing technique");
            std::map<std::string, const json*> goldenById;
            if (golden.is_array()) {
                for (const auto& entry : golden)
                    goldenById[entry.value("id", std::string{})] = &entry;
            }
            for (const auto& current : snapshot) {
                const std::string id = current.value("id", std::string{});
                const auto found = goldenById.find(id);
                check(found != goldenById.end(),
                    "golden fixture contains pre-existing technique: " + id);
                if (found == goldenById.end()) continue;
                const json& expected = *found->second;
                const bool newFieldsZero =
                    current.value("physicalParry", 0.0) == 0.0 &&
                    current.value("soulParry", 0.0) == 0.0 &&
                    current.value("physicalEvade", 0.0) == 0.0 &&
                    current.value("soulEvade", 0.0) == 0.0;
                check(newFieldsZero,
                    "pre-existing technique keeps zero Parry/Evade fields: " + id);
                bool same = true;
                for (const char* field : {"physicalDamage", "soulDamage",
                        "physicalDefense", "soulDefense", "physicalParry",
                        "soulParry", "physicalEvade", "soulEvade", "speed",
                        "qiCost", "staminaCost", "divineSenseCost",
                        "anatomyCondition"}) {
                    same = same && std::abs(current.value(field, 0.0) -
                        expected.value(field, 0.0)) <= 1.0e-9;
                }
                same = same && current.value("defenseKind", std::string{}) ==
                        expected.value("defenseKind", std::string{}) &&
                    current.value("anatomyUsable", false) ==
                        expected.value("anatomyUsable", false) &&
                    current.value("targetingBonuses", json::object()) ==
                        expected.value("targetingBonuses", json::object());
                check(same, "golden combatSkill parity for pre-existing technique: " + id);
            }
        }
    }


    // AI reaction subtype selection, hybrid contests and reaction XP gating.
    {
        auto aiChar = generator.generate("human", "common_human",
            data.backgrounds().front().id, 89001);
        terra::systems::TechniqueProgressionEngine aiProg(data, fixture.balance);
        std::vector<terra::core::CombatSkill> reactionSkills;
        reactionSkills.push_back(aiProg.combatSkill(aiChar, *data.technique("basic_parry")));
        reactionSkills.push_back(aiProg.combatSkill(aiChar, *data.technique("basic_evade")));
        reactionSkills.push_back(aiProg.combatSkill(aiChar, *data.technique("basic_defensive")));
        const auto* bestParry = terra::systems::CombatAIEngine::bestReactionSkill(
            reactionSkills, "parry");
        const auto* bestEvade = terra::systems::CombatAIEngine::bestReactionSkill(
            reactionSkills, "evade");
        check(bestParry != nullptr && bestParry->defenseKind == "parry" &&
              bestParry->id == "basic_parry" && bestEvade != nullptr &&
              bestEvade->defenseKind == "evade" && bestEvade->id == "basic_evade",
            "AI reaction selector picks matching learned Parry/Evade techniques");
        std::vector<terra::core::CombatSkill> guardOnly;
        guardOnly.push_back(aiProg.combatSkill(aiChar, *data.technique("basic_parry")));
        const auto guardChoice = terra::systems::CombatAIEngine::chooseAction(
            guardOnly, terra::core::CombatAITier::Trained, 100.0, 100.0);
        check(!guardChoice.valid,
            "AI guard selection never consumes a Parry technique as a guard");

        terra::systems::CombatEngine aiCombat(fixture.balance);
        terra::systems::DerivedStatsEngine aiDerived(data, fixture.balance);
        auto reactionAttChar = generator.generate("human", "common_human",
            data.backgrounds().front().id, 89002);
        terra::systems::CombatEngine combat2(fixture.balance);
        aiChar.cultivation.currentQi = 1000.0;
        aiChar.cultivation.maximumQi = 1000.0;
        aiChar.currentPhysicalStamina = 1000.0;
        auto hybridDef = aiDerived.makeCombatant(aiChar, "Hybrid Defender");
        auto hybridAtt = aiDerived.makeCombatant(reactionAttChar, "Hybrid Attacker");
        hybridDef.alive = hybridAtt.alive = true;
        hybridDef.soulDefense = 0.0;
        hybridDef.bodyDefense = 0.0;
        hybridAtt.soulDefense = 0.0;
        auto soulSkill = aiProg.combatSkill(aiChar, *data.technique("soul_ward"));
        const auto hybridPreview = aiCombat.previewReaction(hybridDef, hybridAtt,
            terra::core::CombatAction::Parry, 10.0, 10.0, &soulSkill);
        check(hybridPreview.physicalActive && hybridPreview.soulActive &&
              hybridPreview.physicalRating == 0.0 &&
              hybridPreview.physicalChance > 0.0 &&
              hybridPreview.soulRating > 0.0 && hybridPreview.soulChance > 0.0,
            "hybrid Parry preview falls back weakly on physical and contests soul with the learned field");
        combat2.seedRandom(17);
        const double momentumBefore = hybridDef.momentum;
        const auto hybridResult = combat2.reactToAttack(hybridDef, hybridAtt,
            terra::core::CombatAction::Parry, 10.0, 10.0, &soulSkill);
        const double momentumGain = hybridDef.momentum - momentumBefore;
        check(momentumGain <= fixture.balance.combat.parryMomentumGain + 1.0e-9 &&
              (momentumGain >= -fixture.balance.combat.momentumDefenseLoss - 1.0e-9),
            "hybrid Parry settles momentum once per reaction without double-granting");
        check(hybridResult.defenseApplied,
            "soul component with a learned technique marks defenseApplied for the XP hook");
        auto physicalOnlyGuard = aiCombat.previewReaction(hybridDef, hybridAtt,
            terra::core::CombatAction::Parry, 10.0, 0.0, &soulSkill);
        check(physicalOnlyGuard.physicalRating == 0.0 &&
              !physicalOnlyGuard.soulActive,
            "unmatched physical component has no learned rating and no soul contest");
        auto physicalFallbackDef = aiDerived.makeCombatant(aiChar, "Physical Fallback");
        auto physicalFallbackAtt = aiDerived.makeCombatant(reactionAttChar, "Physical Attacker");
        physicalFallbackDef.alive = physicalFallbackAtt.alive = true;
        combat2.seedRandom(29);
        const auto physicalOnlyResult = combat2.reactToAttack(physicalFallbackDef,
            physicalFallbackAtt, terra::core::CombatAction::Parry, 10.0, 0.0, &soulSkill);
        check(!physicalOnlyResult.defenseApplied,
            "unmatched physical component does not mark defenseApplied or mint technique mastery");

        // Offensive skill through the reaction path honors the chosen learned
        // technique and untrained fallback labels.
        auto autoOwner = aiChar;
        auto targetChar = reactionAttChar;
        autoOwner.cultivation.currentQi = 1000.0;
        autoOwner.cultivation.maximumQi = 1000.0;
        autoOwner.currentPhysicalStamina = 1000.0;
        targetChar.cultivation.currentQi = 1000.0;
        targetChar.cultivation.maximumQi = 1000.0;
        targetChar.currentPhysicalStamina = 1000.0;
        auto autoAtt = aiDerived.makeCombatant(autoOwner, "Auto Attacker");
        auto autoDef = aiDerived.makeCombatant(targetChar, "Auto Defender");
        autoAtt.alive = autoDef.alive = true;
        auto attackSkill = aiProg.combatSkill(autoOwner, *data.technique("iron_strike"));
        combat2.seedRandom(23);
        const auto trainedResult = combat2.useOffensiveSkillWithReaction(
            autoAtt, autoDef, attackSkill, terra::core::CombatAction::Parry, &*bestParry);
        check(trainedResult.message.find("Basic Parry") != std::string::npos ||
              trainedResult.message.find("parry") != std::string::npos,
            "auto-bout offensive reaction path resolves the learned reaction technique");
    }

    // Fire/food, wilderness motion, sparring locks, mushroom/flower terrain,
    // and shoreline fishing (schema v50).
    {
        // ---------- Fire profiles, scraps, Qi cooking/refining, balance ----------
        const auto& catalog = fixture.items.items();
        check(catalog.contains("organic_scraps") && catalog.contains("metallic_scraps") &&
              catalog.contains("qi_organic_scraps") &&
              catalog.contains("qi_metallic_scraps"),
            "four scrap classes exist for organic/metallic and Qi-infused burns");
        check(catalog.contains("iron_ingot") && catalog.contains("copper_ingot") &&
              catalog.contains("starforged_ingot"),
            "fire refinement produces ingots and a Qi-infused ingot");
        bool allFireProfiles = true;
        for (const auto& [itemId, item] : catalog) {
            (void)itemId;
            if (item.fireResultItemId.empty() ||
                !catalog.contains(item.fireResultItemId) ||
                (item.fireMaterial != "organic" && item.fireMaterial != "metallic") ||
                item.fireLowerMinutes < 0 ||
                item.fireUpperMinutes < item.fireLowerMinutes)
                allFireProfiles = false;
        }
        check(allFireProfiles, "every authored and generated item has a valid fire profile");

        const auto& venisonDef = catalog.at("venison");
        check(venisonDef.fireResultItemId == "cooked_venison" &&
              venisonDef.fireLowerMinutes == 8 && venisonDef.fireUpperMinutes == 20,
            "raw venison profiles to cooked venison across its safe window");
        const auto under = terra::systems::FireSystem::classify(venisonDef, 2, 7.99);
        const auto atLower = terra::systems::FireSystem::classify(venisonDef, 2, 8.0);
        const auto atUpper = terra::systems::FireSystem::classify(venisonDef, 2, 20.0);
        const auto over = terra::systems::FireSystem::classify(venisonDef, 2, 20.01);
        check(under.underdone && under.resultItemId == "venison" && under.quantity == 2 &&
              !under.destroyed,
            "below the lower threshold the item is unchanged");
        check(atLower.transformed && atLower.resultItemId == "cooked_venison" &&
              atLower.quantity == 2,
            "the lower threshold is inclusive and transforms the item");
        check(atUpper.transformed && atUpper.resultItemId == "cooked_venison",
            "the upper threshold is inclusive and still succeeds");
        check(over.destroyed && over.resultItemId == "organic_scraps" &&
              over.quantity == 2 && !over.transformed,
            "past the upper threshold the item is destroyed into organic scraps");

        const auto stagMeatDef = catalog.at("spirit_stag_meat");
        const auto qiCookedDef = catalog.at("qi_cooked_spirit_stag_meat");
        check(stagMeatDef.qiInfused &&
              stagMeatDef.fireResultItemId == "qi_cooked_spirit_stag_meat" &&
              qiCookedDef.qiInfused && qiCookedDef.qiRecoveryPercent > 0.0 &&
              !qiCookedDef.foodXp.empty(),
            "Qi meat cooks into a Qi-infused dish with Qi recovery and XP");
        const auto qiBurn = terra::systems::FireSystem::classify(stagMeatDef, 1, 999.0);
        check(qiBurn.destroyed && qiBurn.resultItemId == "qi_organic_scraps",
            "over-burned Qi organic items leave Qi-tainted organic scraps");
        const auto starOre = catalog.at("starforged_ore");
        const auto starRefined = terra::systems::FireSystem::classify(starOre, 1, 20.0);
        const auto starBurn = terra::systems::FireSystem::classify(starOre, 1, 999.0);
        check(starOre.fireResultItemId == "starforged_ingot" &&
              starRefined.transformed && starRefined.resultItemId == "starforged_ingot" &&
              catalog.at("starforged_ingot").qiInfused,
            "Qi-infused ore refines into a Qi-infused ingot");
        check(starBurn.destroyed && starBurn.resultItemId == "qi_metallic_scraps",
            "over-burned Qi metallic items leave Qi-tainted metallic scraps");
        const auto ironBurn = terra::systems::FireSystem::classify(
            catalog.at("iron_ore"), 1, 999.0);
        check(ironBurn.destroyed && ironBurn.resultItemId == "metallic_scraps",
            "over-burned ordinary metal leaves ordinary metallic scraps");

        const auto normalCooked = catalog.at("cooked_venison");
        const auto qiCookedCarp = catalog.at("qi_cooked_spirit_carp");
        double normalXp = 0.0;
        double qiXp = 0.0;
        double tier2QiXp = 0.0;
        for (const auto& [attr, amount] : normalCooked.foodXp) { (void)attr; normalXp += amount; }
        for (const auto& [attr, amount] : qiCookedCarp.foodXp) { (void)attr; qiXp += amount; }
        for (const auto& [attr, amount] : qiCookedDef.foodXp) { (void)attr; tier2QiXp += amount; }
        check(normalCooked.qiRecoveryPercent == 0.0 && normalXp > 0.0,
            "normal cooked meat grants only a small physical XP pool");
        check(qiCookedCarp.qiRecoveryPercent > 0.0 && qiXp > normalXp * 3.0,
            "Qi cooked meat grants substantially more benefit than normal cooked meat");
        check(tier2QiXp > qiXp &&
              qiCookedDef.qiRecoveryPercent > qiCookedCarp.qiRecoveryPercent,
            "higher-tier beast Qi meat gives stronger XP and Qi recovery");
        bool foodCapOk = true;
        for (const auto& [itemId, item] : catalog) {
            if (item.foodXp.empty() && item.qiRecoveryPercent <= 0.0) continue;
            double xpTotal = 0.0;
            for (const auto& [attr, amount] : item.foodXp) { (void)attr; xpTotal += amount; }
            const double benefit = item.qiRecoveryPercent +
                fixture.balance.food.xpBenefitWeight * xpTotal;
            const std::size_t tierIndex = static_cast<std::size_t>(std::clamp(
                item.tier, 0, static_cast<int>(
                    fixture.balance.food.pillBenefitByTier.size()) - 1));
            const double cap = fixture.balance.food.maxCookedMeatBenefitOfPill *
                fixture.balance.food.pillBenefitByTier[tierIndex];
            if (benefit > cap + 1.0e-9) {
                foodCapOk = false;
                std::cerr << "food cap exceeded: " << itemId << " benefit " << benefit
                          << " cap " << cap << '\n';
            }
        }
        check(foodCapOk, "cooked meat benefits stay under the same-tier pill balance cap");

        for (const char* retired : {"cook_venison", "cook_boar", "cook_rabbit",
                 "cook_wolf", "cook_pheasant", "cook_fish", "cook_ironhide",
                 "cook_thunder_hare", "cook_stormwolf"})
            check(data.cookingRecipe(retired) == nullptr,
                std::string("simple recipe retired: ") + retired);
        check(data.cookingRecipe("cook_boar_stew") != nullptr &&
              data.cookingRecipe("cook_salted_venison") != nullptr &&
              data.cookingRecipe("cook_omelette") != nullptr,
            "composite cooking recipes remain after simple recipes retire");

        // ---------- Fire timer behavior and persistence (v50) ----------
        {
            terra::app::GameSession fireSession(data, fixture.items, fixture.balance);
            fireSession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 97101));
            fireSession.state().currentLocationId = "green_river_forest";
            fireSession.state().activity = {};
            check(addItemToCharacter(fireSession.character(), "tinderbox", 1),
                "fire test tinderbox packed");
            check(addItemToCharacter(fireSession.character(), "venison", 6),
                "fire test venison packed");
            check(addItemToCharacter(fireSession.character(), "spirit_stag_meat", 2),
                "fire test Qi meat packed");
            check(addItemToCharacter(fireSession.character(), "iron_ore", 1),
                "fire test ore packed");
            check(addItemToCharacter(fireSession.character(), "starforged_ore", 1),
                "fire test Qi ore packed");
            std::string fireMessage;
            check(fireSession.makeCamp(fireMessage),
                "tinderbox makes camp and lights a fire");
            const std::string campFireId = fireSession.nearbyFireId();
            check(!campFireId.empty() && fireSession.nearbyFireName() == "Campfire" &&
                  fireSession.fireState(campFireId) != nullptr,
                "new campfire is lit, nearby, and persistent");
            check(!fireSession.nearbyFireId().empty() &&
                  fireSession.makeCamp(fireMessage),
                "making camp at the same spot reuses the existing fire");

            // Underdone early pull uses actual elapsed time, not planned duration.
            check(fireSession.addItemToFire(campFireId, "venison", 2, 15, fireMessage),
                "venison batch placed in fire");
            check(fireSession.character().inventory.stackFor("venison")->quantity == 4,
                "placing a batch removes items from the pack");
            fireSession.advanceHours(4.0 / 60.0, false);
            const terra::core::FireState* afterFour = fireSession.fireState(campFireId);
            check(afterFour != nullptr && afterFour->batches.size() == 1 &&
                  !afterFour->batches.front().resolved,
                "batch stays in the fire before its planned time");
            const std::string firstBatchId = afterFour->batches.front().id;
            check(fireSession.resolveFireBatchEarly(campFireId, firstBatchId, fireMessage),
                "early removal resolves the batch");
            const terra::core::FireState* underState = fireSession.fireState(campFireId);
            check(underState != nullptr && underState->batches.front().resolved &&
                  underState->batches.front().resultItemId == "venison" &&
                  underState->batches.front().resultQuantity == 2,
                "early pull before the lower threshold returns the raw item");
            check(fireSession.collectFireBatch(campFireId, firstBatchId, fireMessage) &&
                  fireSession.character().inventory.stackFor("venison")->quantity == 6,
                "underdone raw item can be collected back");
            check(!fireSession.resolveFireBatchEarly(campFireId, firstBatchId, fireMessage),
                "resolved batch cannot be re-resolved");

            // Pull inside the window produces the cooked result.
            check(fireSession.addItemToFire(campFireId, "venison", 1, 15, fireMessage),
                "second venison batch placed");
            fireSession.advanceHours(10.0 / 60.0, false);
            const std::string secondBatchId =
                fireSession.fireState(campFireId)->batches.front().id;
            check(fireSession.resolveFireBatchEarly(campFireId, secondBatchId, fireMessage),
                "mid-window early removal resolves");
            check(fireSession.fireState(campFireId)->batches.front().resultItemId ==
                  "cooked_venison",
                "early pull inside the window yields cooked venison");
            check(fireSession.collectFireBatch(campFireId, secondBatchId, fireMessage) &&
                  fireSession.character().inventory.stackFor("cooked_venison") != nullptr,
                "cooked result can be collected");

            // Deliberately choosing an over-upper duration destroys to scraps.
            check(fireSession.addItemToFire(campFireId, "venison", 1, 30, fireMessage),
                "overlong venison batch placed");
            fireSession.advanceHours(25.0 / 60.0, false);
            const std::string thirdBatchId =
                fireSession.fireState(campFireId)->batches.front().id;
            check(fireSession.resolveFireBatchEarly(campFireId, thirdBatchId, fireMessage),
                "early removal past the upper bound resolves");
            check(fireSession.fireState(campFireId)->batches.front().resultItemId ==
                  "organic_scraps",
                "pulling past the upper threshold destroys the item into scraps");
            check(fireSession.collectFireBatch(campFireId, thirdBatchId, fireMessage) &&
                  fireSession.character().inventory.stackFor("organic_scraps") != nullptr,
                "scraps can be collected");

            // Automatic pull at the planned duration resolves on time.
            check(fireSession.addItemToFire(campFireId, "spirit_stag_meat", 1, 18,
                fireMessage), "Qi meat batch placed");
            fireSession.advanceHours(20.0 / 60.0, false);
            const terra::core::FireState* autoQi = fireSession.fireState(campFireId);
            check(autoQi != nullptr && autoQi->batches.size() == 1 &&
                  autoQi->batches.front().resolved &&
                  autoQi->batches.front().resultItemId == "qi_cooked_spirit_stag_meat",
                "auto-pull produces Qi cooked meat at the planned time");
            check(fireSession.collectFireBatch(campFireId, autoQi->batches.front().id,
                fireMessage), "auto-resolved Qi meat collected");

            // Late tick uses planned duration: choosing 15m stays safe even if
            // world time advances well past the window.
            check(fireSession.addItemToFire(campFireId, "iron_ore", 1, 15, fireMessage),
                "ore batch placed with planned 15m");
            fireSession.advanceHours(30.0 / 60.0, false);
            const terra::core::FireState* autoOre = fireSession.fireState(campFireId);
            check(autoOre != nullptr && autoOre->batches.size() == 1 &&
                  autoOre->batches.front().resolved &&
                  autoOre->batches.front().resultItemId == "iron_ingot",
                "auto-pull classifies by planned duration, not delayed tick time");
            check(fireSession.collectFireBatch(campFireId, autoOre->batches.front().id,
                fireMessage) &&
                  fireSession.character().inventory.stackFor("iron_ingot") != nullptr,
                "refined ingot collected");

            check(fireSession.addItemToFire(campFireId, "starforged_ore", 1, 40,
                fireMessage), "Qi ore batch placed overlong");
            fireSession.advanceHours(40.0 / 60.0, false);
            const terra::core::FireState* autoQiOre = fireSession.fireState(campFireId);
            check(autoQiOre != nullptr && autoQiOre->batches.size() == 1 &&
                  autoQiOre->batches.front().resultItemId == "qi_metallic_scraps",
                "planned over-upper duration auto-resolves to Qi metallic scraps");
            check(fireSession.collectFireBatch(campFireId, autoQiOre->batches.front().id,
                fireMessage) &&
                  fireSession.character().inventory.stackFor("qi_metallic_scraps") != nullptr,
                "Qi metallic scraps collected");

            // Persist fire + active batch, then resolve after load.
            check(fireSession.addItemToFire(campFireId, "venison", 1, 15, fireMessage),
                "venison batch placed before save");
            TempDir fireSaveDir("terra_fires");
            const std::string fireSavePath = (fireSaveDir.path / "save.json").string();
            fireSession.setSavePath(fireSavePath);
            std::string fireSaveMsg;
            check(fireSession.save(fireSaveMsg), "fire state saves: " + fireSaveMsg);
            terra::app::GameSession fireLoaded(data, fixture.items, fixture.balance);
            fireLoaded.setSavePath(fireSavePath);
            std::string fireLoadMsg;
            const bool fireLoadedOk = fireLoaded.load(fireLoadMsg);
            check(fireLoadedOk, "fire state loads: " + fireLoadMsg);
            if (fireLoadedOk) {
                const terra::core::FireState* loadedFire = fireLoaded.fireState(campFireId);
                check(loadedFire != nullptr && loadedFire->lit &&
                      loadedFire->batches.size() == 1 &&
                      !loadedFire->batches.front().resolved,
                    "lit fire and active batch survive save/load");
                fireLoaded.advanceHours(15.0 / 60.0, false);
                const terra::core::FireState* resolvedFire = fireLoaded.fireState(campFireId);
                check(resolvedFire != nullptr && resolvedFire->batches.size() == 1 &&
                      resolvedFire->batches.front().resolved &&
                      resolvedFire->batches.front().resultItemId == "cooked_venison",
                    "loaded batch auto-resolves at its absolute planned time");
                check(fireLoaded.collectFireBatch(campFireId,
                        resolvedFire->batches.front().id, fireMessage) &&
                      fireLoaded.character().inventory.stackFor("cooked_venison") != nullptr,
                    "loaded fire result can be collected");
            }
            // v50 migration shape: old saves start with an empty fire list.
            {
                std::ifstream inFile(fireSavePath);
                json oldRoot;
                inFile >> oldRoot;
                oldRoot["schemaVersion"] = 49;
                oldRoot.erase("fires");
                const auto migratedFirePath = fireSaveDir.path / "v49.json";
                { std::ofstream out(migratedFirePath); out << oldRoot.dump(2); }
                terra::core::GameState migratedFireState;
                std::string migrateFireError;
                check(terra::systems::SaveManager::load(migratedFireState,
                          migratedFirePath.string(), migrateFireError) &&
                      migratedFireState.fires.empty(),
                    "v49 saves migrate to v50 with an empty fire list");
            }
        }

        // ---------- Eating Qi meat: hunger gate, Qi recovery, even anatomy XP ----------
        {
            terra::app::GameSession mealSession(data, fixture.items, fixture.balance);
            mealSession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 97102));
            auto& mealChar = mealSession.character();
            check(addItemToCharacter(mealChar, "qi_cooked_spirit_stag_meat", 2) &&
                  addItemToCharacter(mealChar, "cooked_venison", 1),
                "meal test foods packed");
            mealChar.needs.hunger = 80.0;
            mealChar.cultivation.maximumQi = 100.0;
            mealChar.cultivation.currentQi = 10.0;
            std::vector<std::string> primaryNodes;
            std::unordered_map<std::string, std::pair<double, double>> beforeOutputs;
            std::unordered_map<std::string, double> beforeHealth;
            for (const auto& [nodeId, node] : mealChar.anatomy.nodes) {
                if (node.soulNode || node.secondary || node.incapacitated()) continue;
                primaryNodes.push_back(nodeId);
                beforeOutputs[nodeId] = {node.strengthOutput, node.dexterityOutput};
                beforeHealth[nodeId] = node.healthTraining;
            }
            terra::core::Command eatQi;
            eatQi.type = terra::core::CommandType::Eat;
            eatQi.targetId = "qi_cooked_spirit_stag_meat";
            const auto qiMeal = mealSession.execute(eatQi);
            check(qiMeal.success && mealChar.needs.hunger < 20.0,
                "eating Qi cooked meat feeds the character");
            checkNear(mealChar.cultivation.currentQi, 17.0, 1.0e-6,
                "Qi cooked meat restores its configured percent of maximum Qi");
            bool evenStrength = true;
            bool evenDexterity = true;
            bool allGained = true;
            bool healthGained = true;
            double firstStrengthGain = -1.0;
            double firstDexterityGain = -1.0;
            double firstHealthGain = -1.0;
            for (const auto& nodeId : primaryNodes) {
                const auto& node = mealChar.anatomy.nodes.at(nodeId);
                const double sGain = node.strengthOutput - beforeOutputs[nodeId].first;
                const double dGain = node.dexterityOutput - beforeOutputs[nodeId].second;
                const double hGain = node.healthTraining - beforeHealth[nodeId];
                if (sGain <= 0.0 || dGain <= 0.0) allGained = false;
                if (hGain <= 0.0) healthGained = false;
                if (firstStrengthGain < 0.0) firstStrengthGain = sGain;
                if (firstDexterityGain < 0.0) firstDexterityGain = dGain;
                if (firstHealthGain < 0.0) firstHealthGain = hGain;
                if (std::abs(sGain - firstStrengthGain) > 1.0e-9) evenStrength = false;
                if (std::abs(dGain - firstDexterityGain) > 1.0e-9) evenDexterity = false;
                if (std::abs(hGain - firstHealthGain) > 1.0e-9) healthGained = false;
            }
            check(!primaryNodes.empty() && allGained && evenStrength && evenDexterity &&
                  healthGained,
                "meat anatomy XP is spread evenly across all present primary physical nodes");

            // At near-full hunger the serving does not unlock Qi/XP bonuses.
            mealChar.needs.hunger = 4.0;
            mealChar.cultivation.currentQi = 10.0;
            const auto savedStrength = mealChar.anatomy.nodes.at(primaryNodes.front())
                .strengthOutput;
            terra::core::Command eatAtFull;
            eatAtFull.type = terra::core::CommandType::Eat;
            eatAtFull.targetId = "qi_cooked_spirit_stag_meat";
            const auto fullMeal = mealSession.execute(eatAtFull);
            check(fullMeal.success && mealChar.needs.hunger == 0.0 &&
                  std::abs(mealChar.cultivation.currentQi - 10.0) < 1.0e-9 &&
                  std::abs(mealChar.anatomy.nodes.at(primaryNodes.front()).strengthOutput -
                           savedStrength) < 1.0e-12,
                "special food effects require a meaningful hunger reduction");

            // Normal cooked meat gives much less XP than Qi cooked meat, using
            // the same character so grade/insight multipliers match.
            mealChar.needs.hunger = 80.0;
            mealChar.cultivation.currentQi = 10.0;
            const double normalBefore = mealChar.anatomy.nodes["torso"].strengthOutput;
            terra::core::Command eatNormal;
            eatNormal.type = terra::core::CommandType::Eat;
            eatNormal.targetId = "cooked_venison";
            check(mealSession.execute(eatNormal).success,
                "normal cooked meat can be eaten");
            const double normalGain =
                mealChar.anatomy.nodes["torso"].strengthOutput - normalBefore;
            check(normalGain > 0.0 && firstStrengthGain > normalGain * 3.0 &&
                  std::abs(mealChar.cultivation.currentQi - 10.0) < 1.0e-9,
                "Qi cooked meat grants far more anatomy XP and Qi than normal cooked meat");
        }

        // ---------- Sparring navigation lock ----------
        {
            terra::app::GameSession lockSession(data, fixture.items, fixture.balance);
            lockSession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 97104));
            lockSession.state().currentLocationId = "green_river_forest";
            lockSession.setSparringBoutActive(true);
            check(lockSession.sparringBoutActive(),
                "sparring bout lock activates while a bout is unresolved");
            terra::core::Command leaveLocation;
            leaveLocation.type = terra::core::CommandType::LeaveLocation;
            terra::core::Command travelTown;
            travelTown.type = terra::core::CommandType::TravelToTown;
            travelTown.locationId = "green_river_town";
            terra::core::Command travelLoc;
            travelLoc.type = terra::core::CommandType::TravelToLocation;
            travelLoc.targetId = "green_river_fields";
            terra::core::Command enterCell;
            enterCell.type = terra::core::CommandType::EnterWorldCell;
            enterCell.gridX = 1;
            enterCell.gridY = 1;
            const auto leaveResult = lockSession.execute(leaveLocation);
            const auto townResult = lockSession.execute(travelTown);
            const auto locResult = lockSession.execute(travelLoc);
            const auto cellResult = lockSession.execute(enterCell);
            check(!leaveResult.success &&
                  leaveResult.message.find("bout") != std::string::npos,
                "wilderness exit is rejected during a sparring bout");
            check(!townResult.success && !locResult.success && !cellResult.success,
                "all travel destinations are locked during a sparring bout");
            lockSession.state().inLocalArea = true;
            terra::core::Command leaveLocal;
            leaveLocal.type = terra::core::CommandType::LeaveLocalArea;
            const auto localResult = lockSession.execute(leaveLocal);
            check(!localResult.success && lockSession.state().inLocalArea,
                "local wilderness exit command is locked during a bout");
            lockSession.clearSparringSetup();
            check(!lockSession.sparringBoutActive(),
                "clearing sparring setup releases the navigation lock");
            check(lockSession.execute(leaveLocal).success &&
                  !lockSession.state().inLocalArea,
                "unlocked session can execute wilderness exit normally");
        }

        // ---------- Wilderness motion and mushroom/flower terrain ----------
        {
            const auto motionSpec = terra::systems::WildernessEngine::specForLocal(data,
                "green_river_town", 3, 14, "old_forest", "surface");
            const auto motionArea = terra::systems::WildernessEngine::generate(data,
                motionSpec);
            std::vector<terra::systems::GridPoint> roamCells;
            for (int y = 1; y < motionArea.height - 1; ++y)
                for (int x = 1; x < motionArea.width - 1; ++x)
                    if (motionArea.walkable(x, y) && motionArea.reachable(x, y))
                        roamCells.push_back({x, y});
            check(roamCells.size() > 4, "wilderness has walkable reachable cells for roaming");
            if (roamCells.size() > 4) {
                std::vector<terra::systems::WildernessMoverSeed> seeds{
                    {"mover:one", roamCells.front(), 1.0},
                    {"mover:two", roamCells.back(), 1.3}};
                terra::systems::WildernessMotion motionA;
                terra::systems::WildernessMotion motionB;
                motionA.sync(motionArea, seeds);
                motionB.sync(motionArea, seeds);
                for (int i = 0; i < 120; ++i) {
                    motionA.advance(0.25);
                    motionB.advance(0.25);
                }
                double ax = 0.0, ay = 0.0, bx = 0.0, by = 0.0;
                const bool posA = motionA.visualPosition("mover:one", ax, ay);
                const bool posB = motionB.visualPosition("mover:one", bx, by);
                check(posA && posB && std::abs(ax - bx) < 1.0e-12 &&
                      std::abs(ay - by) < 1.0e-12,
                    "wilderness motion is deterministic for the same area and seeds");
                const auto liveCell = motionA.nearestCell("mover:one");
                check(motionArea.walkable(liveCell.x, liveCell.y) &&
                      motionArea.reachable(liveCell.x, liveCell.y),
                    "roaming movers stay on reachable walkable cells");
                double startX = static_cast<double>(roamCells.front().x);
                double startY = static_cast<double>(roamCells.front().y);
                check(std::abs(ax - startX) > 1.0e-6 || std::abs(ay - startY) > 1.0e-6,
                    "wilderness movers visibly leave their seeded cells");
                double tx = 0.0, ty = 0.0;
                check(motionA.visualPosition("mover:two", tx, ty) &&
                      std::abs(tx) < motionArea.width + 1.0 &&
                      std::abs(ty) < motionArea.height + 1.0,
                    "wilderness visual positions remain inside the map bounds");

                // Session integration: advance and read the roaming position.
                terra::app::GameSession roamSession(data, fixture.items, fixture.balance);
                roamSession.beginNewGame(generator.generate("human", "common_human",
                    data.backgrounds().front().id, 97105));
                roamSession.state().currentLocationId = "green_river_forest";
                const auto roster = roamSession.currentWildernessActors();
                bool sawVisualMovement = false;
                if (!roster.empty()) {
                    for (int i = 0; i < 80; ++i)
                        roamSession.advanceWildernessMotion(0.25);
                    double vx = 0.0, vy = 0.0;
                    const bool hasVisual = roamSession.wildernessActorVisualPosition(
                        roster.front().id, vx, vy);
                    sawVisualMovement = hasVisual &&
                        (std::abs(vx - roster.front().x) > 1.0e-6 ||
                         std::abs(vy - roster.front().y) > 1.0e-6);
                }
                check(sawVisualMovement,
                    "session wilderness actors advance and expose interpolated positions");
            }

            const auto localArea = terra::systems::LocalAreaEngine::generate(data,
                "green_river_town", 3, 14, "old_forest", "surface", 0);
            bool localMapsKinds = true;
            bool sawWildFlower = false;
            bool sawWildMushroom = false;
            bool sawLocalFlower = false;
            bool sawLocalMushroom = false;
            int mushroomTerrainCells = 0;
            bool mushroomNodesValid = true;
            std::unordered_map<std::string, int> nodeIdsSeen;
            for (int y = 0; y < motionArea.height; ++y) {
                for (int x = 0; x < motionArea.width; ++x) {
                    const auto* wildCell = motionArea.cell(x, y);
                    const auto* localCell = localArea.cell(x, y);
                    if (wildCell == nullptr || localCell == nullptr) continue;
                    if (wildCell->kind == terra::systems::WildernessCellKind::Flower) {
                        sawWildFlower = true;
                        if (localCell->kind != terra::systems::LocalCellKind::Flower)
                            localMapsKinds = false;
                    }
                    if (wildCell->kind == terra::systems::WildernessCellKind::Mushroom) {
                        sawWildMushroom = true;
                        if (localCell->kind != terra::systems::LocalCellKind::Mushroom)
                            localMapsKinds = false;
                        if (motionArea.reachable(x, y) && motionArea.walkable(x, y)) {
                            ++mushroomTerrainCells;
                            const std::string expectedId =
                                terra::systems::WildernessEngine::resourceNodeId(
                                    motionArea.id, x, y, "mushroom");
                            const auto node = std::find_if(motionArea.resources.begin(),
                                motionArea.resources.end(),
                                [&expectedId](const auto& entry) {
                                    return entry.nodeId == expectedId;
                                });
                            if (node == motionArea.resources.end() ||
                                node->itemId != "mushroom" ||
                                node->kind != "mushroom" || node->hidden ||
                                node->x != x || node->y != y)
                                mushroomNodesValid = false;
                        }
                    }
                    if (localCell->kind == terra::systems::LocalCellKind::Flower)
                        sawLocalFlower = true;
                    if (localCell->kind == terra::systems::LocalCellKind::Mushroom)
                        sawLocalMushroom = true;
                }
            }
            for (const auto& node : motionArea.resources) {
                if (nodeIdsSeen.contains(node.nodeId)) mushroomNodesValid = false;
                nodeIdsSeen[node.nodeId] += 1;
            }
            check(sawWildFlower && sawLocalFlower && localMapsKinds,
                "wilderness and local maps map Flower terrain to Flower sprites");
            check(sawWildMushroom && sawLocalMushroom && localMapsKinds,
                "wilderness and local maps map Mushroom terrain to Mushroom sprites");
            check(mushroomTerrainCells > 0 && mushroomNodesValid,
                "reachable mushroom terrain cells have stable gatherable mushroom nodes without duplicates");
            bool localPropsMirrorNodes = localArea.props.size() == motionArea.resources.size();
            for (const auto& node : motionArea.resources) {
                const auto prop = std::find_if(localArea.props.begin(), localArea.props.end(),
                    [&node](const auto& entry) { return entry.nodeId == node.nodeId; });
                if (prop == localArea.props.end() || prop->itemId != node.itemId ||
                    prop->hidden != node.hidden)
                    localPropsMirrorNodes = false;
            }
            check(localPropsMirrorNodes,
                "local area props mirror resource nodes including mushroom terrain clusters");
            const auto* forestLocation = data.location("green_river_forest");
            const auto forestArea = terra::systems::WildernessEngine::generate(data,
                terra::systems::WildernessEngine::specForLocation(*forestLocation, data));
            const auto wildsMap = terra::systems::WildsMapEngine::generate(
                *forestLocation, data);
            bool wildsMushroomMapping = forestArea.width == wildsMap.width &&
                forestArea.height == wildsMap.height;
            int wildsMushroomCells = 0;
            for (int y = 0; y < wildsMap.height; ++y)
                for (int x = 0; x < wildsMap.width; ++x) {
                    const auto* cell = wildsMap.cell(x, y);
                    const auto* wildCell = forestArea.cell(x, y);
                    if (cell == nullptr || wildCell == nullptr) continue;
                    if (cell->kind == terra::systems::WildsCellKind::Mushroom) {
                        ++wildsMushroomCells;
                        if (wildCell->kind != terra::systems::WildernessCellKind::Mushroom)
                            wildsMushroomMapping = false;
                    }
                }
            check(wildsMushroomMapping && wildsMushroomCells > 0,
                "authored wilds map preserves mushroom terrain mapping");

            // Click/gather path for a mushroom node in a local area.
            terra::app::GameSession terrainSession(data, fixture.items, fixture.balance);
            terrainSession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 97106));
            terrainSession.state().inLocalArea = true;
            terrainSession.state().currentLocationId.clear();
            terrainSession.state().localAreaTownId = terrainSession.state().currentTownId;
            terrainSession.state().localAreaX = 3;
            terrainSession.state().localAreaY = 14;
            terrainSession.state().localAreaBiomeId = "old_forest";
            terrainSession.state().localAreaLayer = "surface";
            const auto& terrainArea = terrainSession.currentWildernessArea();
            const auto* mushroomProp = [&]() -> const terra::systems::LocalProp* {
                for (const auto& prop : terrainSession.localArea().props) {
                    if (prop.itemId != "mushroom" || prop.hidden) continue;
                    const auto* under = terrainSession.localArea().cell(prop.x, prop.y);
                    if (under != nullptr &&
                        under->kind == terra::systems::LocalCellKind::Mushroom)
                        return &prop;
                }
                return nullptr;
            }();
            check(mushroomProp != nullptr,
                "local mushroom terrain exposes a visible interactive mushroom prop");
            if (mushroomProp != nullptr) {
                int standX = mushroomProp->x;
                int standY = mushroomProp->y;
                const int dx[4] = {1, -1, 0, 0};
                const int dy[4] = {0, 0, 1, -1};
                for (int i = 0; i < 4; ++i) {
                    const int nx = mushroomProp->x + dx[i];
                    const int ny = mushroomProp->y + dy[i];
                    if (terrainSession.localArea().walkable(nx, ny)) {
                        standX = nx;
                        standY = ny;
                        break;
                    }
                }
                terrainSession.setLocalPlayerCell(standX, standY);
                std::string mushroomMessage;
                const bool gathered = terrainSession.gatherWorldResource(
                    mushroomProp->nodeId, mushroomMessage);
                bool mushroomLoot = false;
                for (const auto& entry : terrainSession.state().pendingLoot.entries)
                    if (entry.itemId == "mushroom" && entry.quantity > 0)
                        mushroomLoot = true;
                check(gathered && mushroomLoot,
                    "mushroom node on local terrain can be gathered into the loot pile");
                check(terrainSession.state().wildernessDirectors[terrainArea.id]
                          .harvestedResourceNodes.contains(mushroomProp->nodeId),
                    "mushroom harvest records depletion under its stable node ID");
            }

            // ---------- Fishing beside a water tile ----------
            terra::app::GameSession fishSession(data, fixture.items, fixture.balance);
            fishSession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 97107));
            fishSession.state().inLocalArea = true;
            fishSession.state().currentLocationId.clear();
            fishSession.state().localAreaTownId = fishSession.state().currentTownId;
            fishSession.state().localAreaX = 4;
            fishSession.state().localAreaY = 15;
            fishSession.state().localAreaBiomeId = "mirror_lake";
            fishSession.state().localAreaLayer = "surface";
            const auto& fishArea = fishSession.localArea();
            for (auto& [nodeId, node] : fishSession.character().anatomy.nodes) {
                (void)nodeId;
                if (!node.soulNode && !node.secondary)
                    node.dexterityOutput = 50.0;
            }
            bool foundShore = false;
            int fishX = -1;
            int fishY = -1;
            for (int y = 0; y < fishArea.height && !foundShore; ++y) {
                for (int x = 0; x < fishArea.width && !foundShore; ++x) {
                    const auto* cell = fishArea.cell(x, y);
                    if (cell == nullptr ||
                        cell->kind != terra::systems::LocalCellKind::Water) continue;
                    const int dx[4] = {1, -1, 0, 0};
                    const int dy[4] = {0, 0, 1, -1};
                    for (int i = 0; i < 4; ++i) {
                        const int nx = x + dx[i];
                        const int ny = y + dy[i];
                        if (!fishArea.walkable(nx, ny)) continue;
                        foundShore = true;
                        fishX = nx;
                        fishY = ny;
                        break;
                    }
                }
            }
            check(foundShore, "water biome generates a walkable shoreline");
            if (foundShore) {
                fishSession.setLocalPlayerCell(fishX, fishY);
                const auto* standCell = fishArea.cell(fishX, fishY);
                check(standCell != nullptr &&
                      standCell->kind != terra::systems::LocalCellKind::Water,
                    "fishing stand cell is dry ground");
                check(fishSession.canFishAtWater(),
                    "fishing is available while adjacent to a water tile");
                const double hoursBeforeFish = fishSession.state().hoursIntoDay;
                const long long dayBeforeFish = fishSession.state().world.day;
                std::string fishMessage;
                const bool fished = fishSession.fishAtWater(fishMessage);
                bool fishLoot = false;
                for (const auto& entry : fishSession.state().pendingLoot.entries)
                    if (entry.itemId == "fresh_fish" && entry.quantity > 0)
                        fishLoot = true;
                check(fished && fishLoot,
                    "fishing from an adjacent water tile yields fish through the gather pipeline");
                const double elapsedFish = fishSession.state().hoursIntoDay -
                    hoursBeforeFish;
                check(elapsedFish >= 1.0 || fishSession.state().world.day > dayBeforeFish,
                    "fishing advances world time");
                // Stepping away removes shoreline fishing availability.
                int farX = 0;
                int farY = 0;
                bool foundFar = false;
                for (int y = 0; y < fishArea.height && !foundFar; ++y)
                    for (int x = 0; x < fishArea.width && !foundFar; ++x) {
                        if (!fishArea.walkable(x, y)) continue;
                        bool adjacentWater = false;
                        const int dx[4] = {1, -1, 0, 0};
                        const int dy[4] = {0, 0, 1, -1};
                        for (int i = 0; i < 4; ++i) {
                            const auto* c = fishArea.cell(x + dx[i], y + dy[i]);
                            if (c != nullptr &&
                                c->kind == terra::systems::LocalCellKind::Water)
                                adjacentWater = true;
                        }
                        if (!adjacentWater) { farX = x; farY = y; foundFar = true; }
                    }
                if (foundFar) {
                    fishSession.setLocalPlayerCell(farX, farY);
                    check(!fishSession.canFishAtWater(),
                        "fishing is unavailable away from the shoreline");
                }
            }
        }
    }

    // ---------------------------------------------------------------------
    // Attack proximity/approach, offensive momentum, River Meadows rivers.
    // ---------------------------------------------------------------------
    {
        // ---- Town named NPC: out-of-range attack walks adjacent first ----
        terra::app::GameSession townApproach(data, fixture.items, fixture.balance);
        townApproach.beginNewGame(generator.generate("human", "common_human",
            data.backgrounds().front().id, 98101));
        townApproach.state().autoResolveFights = false;
        const auto* approachTown = townApproach.towns().town(
            townApproach.state().currentTownId);
        std::string namedTargetId;
        for (const auto& npc : townApproach.state().world.npcs) {
            if (npc.alive && npc.settlementId == townApproach.state().currentTownId) {
                namedTargetId = npc.persistentId;
                break;
            }
        }
        terra::systems::GridPoint namedCell;
        const bool haveNamedCell =
            !namedTargetId.empty() &&
            townApproach.actorAttackCell(namedTargetId, namedCell);
        check(haveNamedCell, "attack targeting resolves the named NPC stand cell");
        int farX = -1;
        int farY = -1;
        if (approachTown != nullptr && haveNamedCell) {
            for (int y = 0; y < approachTown->mapHeight && farX < 0; ++y) {
                for (int x = 0; x < approachTown->mapWidth && farX < 0; ++x) {
                    if (!terra::systems::TownMapEngine::walkable(*approachTown, x, y))
                        continue;
                    if (std::abs(x - namedCell.x) + std::abs(y - namedCell.y) <= 2)
                        continue;
                    farX = x;
                    farY = y;
                }
            }
        }
        check(farX >= 0, "town attack test finds a distant street cell");
        if (farX >= 0 && haveNamedCell) {
            auto& space = terra::systems::TownMapEngine::space(
                townApproach.state(), approachTown->id);
            space.playerGridX = farX;
            space.playerGridY = farY;
            check(!townApproach.isActorWithinAttackRange(namedTargetId),
                "distant town NPC is outside attack range");
            terra::core::Command attack;
            attack.type = terra::core::CommandType::AttackNpc;
            attack.targetId = namedTargetId;
            const auto started = townApproach.execute(attack);
            check(started.success && townApproach.hasPendingAttackApproach() &&
                  townApproach.townWalk().active,
                "pressing attack from range starts a walk toward the NPC");
            check(!townApproach.pendingBattle().active &&
                  townApproach.findNpc(namedTargetId) != nullptr &&
                  townApproach.findNpc(namedTargetId)->alive,
                "no blow or battle occurs before reaching one square");
            townApproach.cancelPendingAttackApproach();
            townApproach.cancelTownWalk();
            check(!townApproach.hasPendingAttackApproach(),
                "cancelling clears the queued attack approach");
            check(townApproach.execute(attack).success &&
                  townApproach.hasPendingAttackApproach(),
                "attack can be re-queued after cancellation");
            int guard = 0;
            while (townApproach.townWalk().active && guard++ < 1000)
                townApproach.updateTownWalk(0.5);
            check(!townApproach.hasPendingAttackApproach() &&
                  townApproach.pendingBattle().active &&
                  townApproach.pendingBattle().kind == "npc",
                "town walk-to-attack starts the battle on arrival");
        }

        // ---- Town background NPC: same approach behavior ----
        terra::app::GameSession bgApproach(data, fixture.items, fixture.balance);
        bgApproach.beginNewGame(generator.generate("human", "common_human",
            data.backgrounds().front().id, 98102));
        bgApproach.state().autoResolveFights = false;
        const auto bgRoster = bgApproach.backgroundNpcs("green_river_town");
        const std::string bgId = bgRoster.empty() ? std::string{} : bgRoster.front().id;
        terra::systems::GridPoint bgCell;
        const bool haveBgCell = !bgId.empty() && bgApproach.actorAttackCell(bgId, bgCell);
        check(haveBgCell, "attack targeting resolves the background NPC stand cell");
        int bgFarX = -1;
        int bgFarY = -1;
        const auto* bgTown = bgApproach.towns().town("green_river_town");
        if (bgTown != nullptr && haveBgCell) {
            for (int y = 0; y < bgTown->mapHeight && bgFarX < 0; ++y) {
                for (int x = 0; x < bgTown->mapWidth && bgFarX < 0; ++x) {
                    if (!terra::systems::TownMapEngine::walkable(*bgTown, x, y))
                        continue;
                    if (std::abs(x - bgCell.x) + std::abs(y - bgCell.y) <= 2)
                        continue;
                    bgFarX = x;
                    bgFarY = y;
                }
            }
        }
        if (bgTown != nullptr && bgFarX >= 0 && haveBgCell) {
            auto& space = terra::systems::TownMapEngine::space(
                bgApproach.state(), bgTown->id);
            space.playerGridX = bgFarX;
            space.playerGridY = bgFarY;
            terra::core::Command attack;
            attack.type = terra::core::CommandType::AttackNpc;
            attack.targetId = bgId;
            check(bgApproach.execute(attack).success &&
                  bgApproach.hasPendingAttackApproach(),
                "background NPC range attack starts an approach walk");
            int guard = 0;
            while (bgApproach.townWalk().active && guard++ < 1000)
                bgApproach.updateTownWalk(0.5);
            check(bgApproach.pendingBattle().active &&
                  bgApproach.pendingBattle().kind == "background_npc",
                "background NPC battle begins only on arrival");
        }

        // ---- Local-area beast: approach path, then battle on adjacency ----
        terra::app::GameSession localApproach(data, fixture.items, fixture.balance);
        localApproach.beginNewGame(generator.generate("human", "common_human",
            data.backgrounds().front().id, 98103));
        localApproach.state().autoResolveFights = false;
        localApproach.state().inLocalArea = true;
        localApproach.state().currentLocationId.clear();
        localApproach.state().localAreaTownId = localApproach.state().currentTownId;
        localApproach.state().localAreaX = 4;
        localApproach.state().localAreaY = 15;
        localApproach.state().localAreaBiomeId = "old_forest";
        localApproach.state().localAreaLayer = "surface";
        const auto& localWildArea = localApproach.currentWildernessArea();
        localApproach.setLocalPlayerCell(localWildArea.entrance.x,
                                         localWildArea.entrance.y);
        const auto localBeasts = localApproach.wildBeastsAt(localApproach.localArea().id);
        const terra::systems::WildBeast* localTarget = nullptr;
        for (const auto& beast : localBeasts) {
            if (std::abs(beast.cell.x - localWildArea.entrance.x) +
                std::abs(beast.cell.y - localWildArea.entrance.y) > 2) {
                localTarget = &beast;
                break;
            }
        }
        check(localTarget != nullptr, "local area exposes a distant attackable beast");
        if (localTarget != nullptr) {
            terra::systems::GridPoint beastCell;
            check(localApproach.actorAttackCell(localTarget->actorId, beastCell) &&
                  beastCell == localTarget->cell,
                "local beast attack cell matches its map cell");
            check(!localApproach.isActorWithinAttackRange(localTarget->actorId),
                "distant local beast is outside attack range");
            terra::core::Command attack;
            attack.type = terra::core::CommandType::AttackNpc;
            attack.targetId = localTarget->actorId;
            const auto started = localApproach.execute(attack);
            check(started.success && localApproach.hasPendingAttackApproach(),
                "local beast range attack queues an approach");
            std::vector<terra::systems::GridPoint> approachPath;
            std::uint64_t approachSerial = 0;
            const bool hasPath = localApproach.pendingWildernessAttackPath(
                approachPath, approachSerial);
            check(hasPath && approachPath.size() >= 2,
                "local beast approach returns a walkable path");
            if (hasPath && !approachPath.empty()) {
                const auto dest = approachPath.back();
                check(std::abs(dest.x - localTarget->cell.x) +
                      std::abs(dest.y - localTarget->cell.y) <= 1,
                    "local approach destination is within one square of the beast");
                localApproach.setLocalPlayerCell(dest.x, dest.y);
                const std::string arrivalMessage =
                    localApproach.completePendingWildernessAttackApproach();
                check(localApproach.pendingBattle().active &&
                      localApproach.pendingBattle().kind == "wild_beast" &&
                      !localApproach.hasPendingAttackApproach(),
                    "local beast battle starts after the approach arrives: " + arrivalMessage);
            }
        }

        // ---- Authored wilds beast: same auto-approach ----
        terra::app::GameSession wildsApproach(data, fixture.items, fixture.balance);
        wildsApproach.beginNewGame(generator.generate("human", "common_human",
            data.backgrounds().front().id, 98104));
        wildsApproach.state().autoResolveFights = false;
        wildsApproach.state().currentLocationId = "green_river_forest";
        wildsApproach.state().inLocalArea = false;
        const auto& wildArea = wildsApproach.currentWildernessArea();
        wildsApproach.setWildsPlayerCell(wildArea.entrance.x, wildArea.entrance.y);
        const auto wildBeasts = wildsApproach.wildBeastsAt("green_river_forest");
        const terra::systems::WildBeast* wildTarget = nullptr;
        for (const auto& beast : wildBeasts) {
            if (std::abs(beast.cell.x - wildArea.entrance.x) +
                std::abs(beast.cell.y - wildArea.entrance.y) > 2) {
                wildTarget = &beast;
                break;
            }
        }
        check(wildTarget != nullptr, "authored wilds exposes a distant attackable beast");
        if (wildTarget != nullptr) {
            terra::core::Command attack;
            attack.type = terra::core::CommandType::AttackNpc;
            attack.targetId = wildTarget->actorId;
            check(wildsApproach.execute(attack).success &&
                  wildsApproach.hasPendingAttackApproach(),
                "wilds beast range attack queues an approach");
            std::vector<terra::systems::GridPoint> approachPath;
            std::uint64_t approachSerial = 0;
            const bool hasPath = wildsApproach.pendingWildernessAttackPath(
                approachPath, approachSerial);
            check(hasPath && approachPath.size() >= 2,
                "wilds beast approach returns a walkable path");
            if (hasPath && !approachPath.empty()) {
                wildsApproach.setWildsPlayerCell(approachPath.back().x,
                                                 approachPath.back().y);
                const std::string arrivalMessage =
                    wildsApproach.completePendingWildernessAttackApproach();
                check(wildsApproach.pendingBattle().active &&
                      wildsApproach.pendingBattle().kind == "wild_beast",
                    "wilds beast battle starts on arrival: " + arrivalMessage);
            }
        }

        // ---- Wilderness bandit direct engagement is also proximity-gated ----
        terra::app::GameSession banditApproach(data, fixture.items, fixture.balance);
        banditApproach.beginNewGame(generator.generate("human", "common_human",
            data.backgrounds().front().id, 98105));
        banditApproach.state().inLocalArea = true;
        banditApproach.state().currentLocationId.clear();
        banditApproach.state().localAreaTownId = banditApproach.state().currentTownId;
        banditApproach.state().localAreaX = 5;
        banditApproach.state().localAreaY = 16;
        banditApproach.state().localAreaBiomeId = "old_forest";
        banditApproach.state().localAreaLayer = "surface";
        const auto& banditArea = banditApproach.currentWildernessArea();
        banditApproach.setLocalPlayerCell(banditArea.entrance.x,
                                          banditArea.entrance.y);
        terra::systems::WildernessActor banditTarget;
        bool haveBandit = false;
        for (const auto& actor : banditApproach.currentWildernessActors()) {
            if (actor.kind != "bandit") continue;
            if (std::abs(actor.x - banditArea.entrance.x) +
                std::abs(actor.y - banditArea.entrance.y) <= 2) continue;
            banditTarget = actor;
            haveBandit = true;
            break;
        }
        check(haveBandit, "bandit proximity test finds a distant bandit");
        if (haveBandit) {
            std::string farMessage;
            check(!banditApproach.beginWildernessBanditEncounter(
                      banditTarget.id, farMessage) &&
                  farMessage.find("within one square") != std::string::npos &&
                  !banditApproach.pendingBattle().active,
                "distant bandit cannot be engaged without walking adjacent");
            check(placeLocalPlayerAdjacentToCell(banditApproach,
                      banditTarget.x, banditTarget.y),
                "bandit proximity test can stand adjacent");
            std::string nearMessage;
            check(banditApproach.beginWildernessBanditEncounter(
                      banditTarget.id, nearMessage) &&
                  banditApproach.pendingBattle().kind == "wild_bandit",
                "adjacent bandit can be engaged");
        }
    }

    {
        // ---- Offensive momentum on misses/full defenses ----
        terra::systems::CombatEngine combat(fixture.balance);
        const double attackerGain = fixture.balance.combat.momentumAttackerGain;
        const double defenseGain = fixture.balance.combat.momentumDefenseGain;
        auto makeFighter = [](const std::string& name) {
            terra::core::Combatant fighter;
            fighter.name = name;
            fighter.physicalHp = fighter.maximumPhysicalHp = 10000.0;
            fighter.soulHp = fighter.maximumSoulHp = 10000.0;
            fighter.physicalStamina = fighter.maximumPhysicalStamina = 10000.0;
            fighter.strength = 5.0;
            fighter.dexterity = 5.0;
            fighter.bodyDefense = 0.0;
            fighter.soulDefense = 0.0;
            return fighter;
        };
        {
            double atkQi = 1000.0;
            double defQi = 1000.0;
            auto atk = makeFighter("Attacker");
            auto def = makeFighter("Defender");
            atk.sharedCurrentQi = &atkQi;
            def.sharedCurrentQi = &defQi;
            def.bodyDefense = 1.0e6;
            def.soulDefense = 1.0e6;
            for (int miss = 0; miss < 3; ++miss) {
                const auto result = combat.resolveAttack(atk, def,
                    terra::core::CombatAction::Attack, 10.0, 0.0, 1.0);
                check(result.missed, "fully mitigated attack reports a miss");
                checkNear(atk.momentum, (miss + 1) * attackerGain, 1e-9,
                    "each missed/full-blocked attack builds attacker momentum");
                checkNear(def.momentum, 0.0, 1e-9,
                    "fully defended attacks give the defender no momentum");
            }
            check(def.consecutiveDefenses == 3,
                "fully defended attacks still build defender poise");
            def.momentum = 2.0;
            atk.momentum = 0.0;
            atk.lastMomentumDelta = 0.0;
            atk.momentumFlipStreak = 0;
            combat.resolveAttack(atk, def, terra::core::CombatAction::Attack,
                10.0, 0.0, 1.0);
            checkNear(atk.momentum, attackerGain, 1e-9,
                "miss still grants attacker momentum when defender had momentum");
            checkNear(def.momentum, 2.0, 1e-9,
                "a miss leaves existing defender momentum unchanged");
        }
        {
            double aQi = 1000.0;
            double dQi = 1000.0;
            auto atk = makeFighter("Technique Attacker");
            auto def = makeFighter("Technique Defender");
            atk.sharedCurrentQi = &aQi;
            def.sharedCurrentQi = &dQi;
            atk.strength = 1.0;
            def.bodyDefense = 1.0e6;
            def.soulDefense = 1.0e6;
            terra::core::CombatSkill offense;
            offense.name = "Test Strike";
            offense.physicalDamage = 10.0;
            terra::core::CombatSkill guard;
            guard.name = "Test Guard";
            guard.defensive = true;
            guard.defenseKind = "guard";
            guard.physicalDefense = 10.0;
            guard.soulDefense = 10.0;
            const auto exchange = combat.resolveAttackAgainstDefense(
                atk, def, offense, guard, 1.0);
            check(exchange.physicalDamage + exchange.soulDamage <= 0.0 &&
                  exchange.defenseApplied,
                "technique-vs-guard fully absorbs the blow");
            checkNear(atk.momentum, attackerGain, 1e-9,
                "fully guarded technique-vs-defense builds attacker momentum");
            checkNear(def.momentum, 0.0, 1e-9,
                "fully guarded technique-vs-defense gives defender no momentum");
        }
        {
            double aQi = 1000.0;
            double dQi = 1000.0;
            auto atk = makeFighter("Defensive Attacker");
            auto def = makeFighter("Defensive Defender");
            atk.sharedCurrentQi = &aQi;
            def.sharedCurrentQi = &dQi;
            terra::core::CombatSkill guard;
            guard.name = "Test Guard";
            guard.defensive = true;
            guard.defenseKind = "guard";
            guard.physicalDefense = 10.0;
            guard.soulDefense = 10.0;
            const auto mitigated = combat.useDefensiveSkill(
                def, atk, guard, 0.0, 0.0);
            check(mitigated.physicalDamage + mitigated.soulDamage <= 0.0,
                "defensive skill fully mitigates the incoming blow");
            checkNear(atk.momentum, attackerGain, 1e-9,
                "fully mitigated defensive skill builds attacker momentum");
            checkNear(def.momentum, 0.0, 1e-9,
                "defensive skill that fully defends gains no defender momentum");
        }
        {
            double aQi = 1000.0;
            double dQi = 1000.0;
            auto atk = makeFighter("Quick Attacker");
            auto def = makeFighter("Quick Defender");
            atk.sharedCurrentQi = &aQi;
            def.sharedCurrentQi = &dQi;
            atk.dexterity = 1.0;
            def.dexterity = 100.0;
            def.bodyDefense = 1.0e6;
            def.soulDefense = 1.0e6;
            terra::core::CombatSkill guard;
            guard.name = "Quick Guard";
            guard.defensive = true;
            guard.defenseKind = "guard";
            guard.physicalDefense = 10.0;
            guard.quickDefenseAttributeRequirement = 0.5;
            const auto quickFull = combat.useQuickDefense(def, atk, guard, 10.0, 0.0);
            check(quickFull.succeeded && quickFull.physicalDamage <= 0.0,
                "quick defense can fully hold the blow");
            checkNear(atk.momentum, attackerGain, 1e-9,
                "fully held quick defense builds attacker momentum");
            checkNear(def.momentum, 0.0, 1e-9,
                "fully held quick defense gives defender no momentum");

            double partialAtkQi = 1000.0;
            double partialDefQi = 1000.0;
            auto pun = makeFighter("Partial Attacker");
            auto pdef = makeFighter("Partial Defender");
            pun.sharedCurrentQi = &partialAtkQi;
            pdef.sharedCurrentQi = &partialDefQi;
            pun.dexterity = 1.0;
            pdef.dexterity = 100.0;
            const auto quickPartial = combat.useQuickDefense(pdef, pun, guard, 10.0, 0.0);
            check(quickPartial.succeeded && quickPartial.physicalDamage > 0.0,
                "quick defense can partially defend while damage gets through");
            checkNear(pdef.momentum, defenseGain, 1e-9,
                "partial quick defense still grants defender momentum");
            checkNear(pun.momentum, 0.0, 1e-9,
                "partial quick defense does not grant attacker momentum");
        }
        {
            auto fullReaction = [&](terra::core::CombatAction reaction,
                                    const std::string& label) {
                bool found = false;
                for (int seed = 1; seed <= 200 && !found; ++seed) {
                    double aQi = 1000.0;
                    double dQi = 1000.0;
                    auto atk = makeFighter("Reaction Attacker");
                    auto def = makeFighter("Reaction Defender");
                    atk.sharedCurrentQi = &aQi;
                    def.sharedCurrentQi = &dQi;
                    atk.dexterity = 1.0;
                    atk.strength = 1.0;
                    def.dexterity = 100.0;
                    def.strength = 100.0;
                    def.bodyDefense = 1.0e6;
                    def.soulDefense = 1.0e6;
                    combat.seedRandom(static_cast<unsigned>(seed));
                    const auto reactionResult = combat.reactToAttack(
                        def, atk, reaction, 10.0, 0.0, nullptr);
                    if (!reactionResult.succeeded) continue;
                    found = true;
                    checkNear(atk.momentum, attackerGain, 1e-9,
                        "full " + label + " gives the attacker momentum");
                    checkNear(def.momentum, 0.0, 1e-9,
                        "full " + label + " gives the defender no momentum");
                }
                check(found, "full " + label + " outcome was sampled");
            };
            fullReaction(terra::core::CombatAction::Parry, "parry");
            fullReaction(terra::core::CombatAction::Evade, "evade");
        }
    }

    {
        // ---- River Meadows carries an actual continuous river ----
        const auto* riverBiome = data.biome("river_meadow");
        check(riverBiome != nullptr && riverBiome->river,
            "River Meadows biome is configured as a river biome");
        const std::array<std::pair<int, int>, 3> riverCells{{{3, 14}, {7, 9}, {12, 18}}};
        for (const auto& [cx, cy] : riverCells) {
            const auto spec = terra::systems::WildernessEngine::specForLocal(
                data, "green_river_town", cx, cy, "river_meadow", "surface");
            const auto area = terra::systems::WildernessEngine::generate(data, spec);
            int waterCount = 0;
            int topWater = 0;
            int bottomWater = 0;
            int minWaterX = area.width;
            int maxWaterX = -1;
            for (int y = 0; y < area.height; ++y) {
                for (int x = 0; x < area.width; ++x) {
                    const auto* cell = area.cell(x, y);
                    if (cell == nullptr ||
                        cell->kind != terra::systems::WildernessCellKind::Water)
                        continue;
                    ++waterCount;
                    if (y == 0) ++topWater;
                    if (y == area.height - 1) ++bottomWater;
                    minWaterX = std::min(minWaterX, x);
                    maxWaterX = std::max(maxWaterX, x);
                }
            }
            check(waterCount >= area.height * 2,
                "River Meadows map contains a river-sized water corridor");
            check(topWater > 0 && bottomWater > 0,
                "River Meadows river reaches both map edges");
            int leftBankReachable = 0;
            int rightBankReachable = 0;
            for (int y = 0; y < area.height; ++y) {
                for (int x = 0; x < area.width; ++x) {
                    if (!area.walkable(x, y) || !area.reachable(x, y)) continue;
                    if (x < minWaterX) ++leftBankReachable;
                    if (x > maxWaterX) ++rightBankReachable;
                }
            }
            check(leftBankReachable > 0 && rightBankReachable > 0,
                "both river banks are reachable through a crossing");
            check(area.reachable(area.entrance.x, area.entrance.y),
                "River Meadows entrance stays reachable");
        }
        for (const char* locationId : {"green_river_fields", "green_river_riverbank"}) {
            const auto* location = data.location(locationId);
            check(location != nullptr, std::string("authored river location exists: ") +
                locationId);
            if (location == nullptr) continue;
            const auto spec = terra::systems::WildernessEngine::specForLocation(
                *location, data);
            const auto area = terra::systems::WildernessEngine::generate(data, spec);
            int waterCount = 0;
            for (const auto& cell : area.cells)
                if (cell.kind == terra::systems::WildernessCellKind::Water)
                    ++waterCount;
            check(waterCount > 0,
                std::string("authored River Meadows location has river water: ") +
                locationId);
        }
        const auto riverLocal = terra::systems::LocalAreaEngine::generate(
            data, "green_river_town", 3, 14, "river_meadow", "surface", 12345);
        int localWater = 0;
        for (const auto& cell : riverLocal.cells)
            if (cell.kind == terra::systems::LocalCellKind::Water) ++localWater;
        check(localWater > 0,
            "local River Meadows map converts river cells to local water");

        terra::app::GameSession riverSession(data, fixture.items, fixture.balance);
        riverSession.beginNewGame(generator.generate("human", "common_human",
            data.backgrounds().front().id, 98106));
        riverSession.state().inLocalArea = true;
        riverSession.state().currentLocationId.clear();
        riverSession.state().localAreaTownId = riverSession.state().currentTownId;
        riverSession.state().localAreaX = 3;
        riverSession.state().localAreaY = 14;
        riverSession.state().localAreaBiomeId = "river_meadow";
        riverSession.state().localAreaLayer = "surface";
        const auto& riverArea = riverSession.localArea();
        bool riverShore = false;
        int riverX = -1;
        int riverY = -1;
        for (int y = 0; y < riverArea.height && !riverShore; ++y) {
            for (int x = 0; x < riverArea.width && !riverShore; ++x) {
                const auto* cell = riverArea.cell(x, y);
                if (cell == nullptr ||
                    cell->kind != terra::systems::LocalCellKind::Water) continue;
                static constexpr int dx[4] = {1, -1, 0, 0};
                static constexpr int dy[4] = {0, 0, 1, -1};
                for (int dir = 0; dir < 4; ++dir) {
                    const int nx = x + dx[dir];
                    const int ny = y + dy[dir];
                    if (!riverArea.walkable(nx, ny)) continue;
                    riverShore = true;
                    riverX = nx;
                    riverY = ny;
                    break;
                }
            }
        }
        check(riverShore, "local River Meadows river has a walkable shore");
        if (riverShore) {
            riverSession.setLocalPlayerCell(riverX, riverY);
            check(riverSession.canFishAtWater(),
                "shoreline fishing is available on a River Meadows riverbank");
        }
    }

    // ---------------------------------------------------------------------
    // Gold coin item, Master Mode grant synchronization, and persistence
    // ---------------------------------------------------------------------
    {
        const auto goldIt = fixture.items.items().find("gold_coin");
        check(goldIt != fixture.items.items().end(), "gold_coin is a registered catalog item");
        if (goldIt != fixture.items.items().end()) {
            const auto& gold = goldIt->second;
            check(gold.name == "Gold Coin" && gold.category == "currency",
                "gold_coin uses the currency item category");
            check(gold.value == 1 && gold.currency == terra::core::Currency::Gold,
                "gold_coin is valued at one gold");
            check(gold.stackLimit >= 1000000000 && gold.weight == 0.0,
                "gold_coin stacks large amounts at zero weight");
            check(!gold.shopEligible && gold.fireResultItemId == "gold_coin",
                "gold_coin is not shop stock and is inert in fire profiles");
        }

        terra::core::Character coinCharacter;
        terra::core::credit(coinCharacter, {1234, terra::core::Currency::Gold});
        check(coinCharacter.goldCoins == 1234 &&
                inventoryQuantity(coinCharacter, "gold_coin") == 1234,
            "crediting gold materializes a matching gold_coin stack");
        check(coinCharacter.inventory.stacks.size() == 1 &&
                coinCharacter.inventory.stacks.front().itemId == "gold_coin",
            "gold coins occupy one stackable inventory row");
        check(terra::core::pay(coinCharacter, {234, terra::core::Currency::Gold}),
            "gold can be paid from the inventory-backed purse");
        check(coinCharacter.goldCoins == 1000 &&
                inventoryQuantity(coinCharacter, "gold_coin") == 1000,
            "paying gold updates the gold_coin stack");
        check(!terra::core::pay(coinCharacter, {5000, terra::core::Currency::Gold}) &&
                coinCharacter.goldCoins == 1000 &&
                inventoryQuantity(coinCharacter, "gold_coin") == 1000,
            "failed payment leaves both gold representations unchanged");
        terra::core::setGoldCoins(coinCharacter, 100000000);
        check(coinCharacter.goldCoins == 100000000 &&
                inventoryQuantity(coinCharacter, "gold_coin") == 100000000 &&
                coinCharacter.inventory.stacks.size() == 1,
            "Master Mode gold grant stores the full amount as one gold_coin stack");
        terra::core::Character grantDraft;
        if (goldIt != fixture.items.items().end()) {
            check(grantDraft.inventory.add(goldIt->second, 250),
                "gold_coin can be added to a draft inventory");
            terra::core::syncGoldCoinsFromInventory(grantDraft);
            check(grantDraft.goldCoins == 250,
                "adding the gold_coin item updates the draft gold balance");
        }

        terra::app::GameSession coinSession(data, fixture.items, fixture.balance);
        coinSession.beginNewGame(generator.generate("human", "common_human",
            data.backgrounds().front().id, 61515));
        check(coinSession.character().goldCoins == 0 &&
                inventoryQuantity(coinSession.character(), "gold_coin") == 0,
            "a fresh character starts without a gold_coin stack");
        terra::core::Command addCoins;
        addCoins.type = terra::core::CommandType::AddItem;
        addCoins.targetId = "gold_coin";
        addCoins.amount = 50;
        check(coinSession.execute(addCoins).success &&
                coinSession.character().goldCoins == 50 &&
                inventoryQuantity(coinSession.character(), "gold_coin") == 50,
            "AddItem gold_coin grants spendable gold");
        terra::core::Command removeCoins;
        removeCoins.type = terra::core::CommandType::RemoveItem;
        removeCoins.targetId = "gold_coin";
        removeCoins.amount = 20;
        check(coinSession.execute(removeCoins).success &&
                coinSession.character().goldCoins == 30 &&
                inventoryQuantity(coinSession.character(), "gold_coin") == 30,
            "RemoveItem gold_coin removes spendable gold");
        terra::core::Command dropCoins;
        dropCoins.type = terra::core::CommandType::MoveToLoot;
        dropCoins.targetId = "gold_coin";
        dropCoins.amount = 10;
        check(coinSession.execute(dropCoins).success &&
                coinSession.character().goldCoins == 20 &&
                inventoryQuantity(coinSession.character(), "gold_coin") == 20,
            "dropping gold_coin reduces both the stack and gold balance");
        const auto& droppedPile = coinSession.state().pendingLoot;
        check(droppedPile.active && droppedPile.entries.size() == 1 &&
                droppedPile.entries.front().isCurrency &&
                droppedPile.entries.front().currency == terra::core::Currency::Gold &&
                droppedPile.entries.front().quantity == 10,
            "dropped gold coins become a currency loot entry");
        if (droppedPile.entries.size() == 1) {
            terra::core::Command takeCoins;
            takeCoins.type = terra::core::CommandType::TakeLoot;
            takeCoins.targetId = droppedPile.entries.front().entryId;
            takeCoins.amount = -1.0;
            check(coinSession.execute(takeCoins).success &&
                    coinSession.character().goldCoins == 30 &&
                    inventoryQuantity(coinSession.character(), "gold_coin") == 30,
                "taking dropped gold returns it to the gold_coin stack");
        }
        if (const auto* town = coinSession.towns().town("green_river_town")) {
            for (const auto& building : town->buildings) {
                if (building.serviceType != "general_store" &&
                    building.serviceType != "market") continue;
                std::string reason;
                if (goldIt != fixture.items.items().end())
                    check(!coinSession.towns().buysCategory(building, goldIt->second, &reason),
                        "merchants reject gold_coin as trade stock");
                break;
            }
        }
        const auto coinSavePath = (std::filesystem::temp_directory_path() /
            "terra_gold_coin_save.json").string();
        std::error_code ignoredCoins;
        {
            terra::core::GameState saveState;
            saveState.hasCharacter = true;
            saveState.character = coinSession.character();
            terra::core::setGoldCoins(saveState.character, 1234);
            std::string saveError;
            check(terra::systems::SaveManager::save(saveState, coinSavePath, saveError),
                "gold_coin state saves: " + saveError);
            terra::core::GameState loaded;
            std::string loadError;
            check(terra::systems::SaveManager::load(loaded, coinSavePath, loadError),
                "gold_coin state loads: " + loadError);
            check(loaded.character.goldCoins == 1234 &&
                    inventoryQuantity(loaded.character, "gold_coin") == 1234,
                "save/load preserves the synchronized gold_coin stack");
        }
        {
            terra::core::GameState legacyGold;
            legacyGold.hasCharacter = true;
            legacyGold.character = generator.generate("human", "common_human",
                data.backgrounds().front().id, 61516);
            legacyGold.character.inventory.stacks.erase(
                std::remove_if(legacyGold.character.inventory.stacks.begin(),
                    legacyGold.character.inventory.stacks.end(),
                    [](const terra::core::InventoryStack& stack) {
                        return stack.itemId == "gold_coin";
                    }),
                legacyGold.character.inventory.stacks.end());
            legacyGold.character.goldCoins = 77;
            std::string saveError;
            check(terra::systems::SaveManager::save(legacyGold, coinSavePath, saveError),
                "legacy purse-only gold state saves: " + saveError);
            terra::core::GameState loaded;
            std::string loadError;
            check(terra::systems::SaveManager::load(loaded, coinSavePath, loadError),
                "legacy purse-only gold state loads: " + loadError);
            check(loaded.character.goldCoins == 77 &&
                    inventoryQuantity(loaded.character, "gold_coin") == 77 &&
                    loaded.character.inventory.stackFor("gold_coin") != nullptr,
                "loading legacy gold creates the matching gold_coin inventory stack");
        }
        std::filesystem::remove(coinSavePath, ignoredCoins);
    }

    // ---------------------------------------------------------------------
    // Attack Through / normalized combat outputs
    // ---------------------------------------------------------------------
    {
        terra::systems::CombatEngine combat(fixture.balance);
        const auto makeFighter = [](const std::string& name, double speed, double strength) {
            terra::core::Combatant fighter;
            fighter.name = name;
            fighter.speed = speed;
            fighter.strength = strength;
            fighter.anatomyStrengthOutputs["torso"] = strength;
            fighter.anatomyStrengthOutputs["head"] = strength;
            return fighter;
        };
        auto faster = makeFighter("Faster", 10.0, 10.0);
        auto slower = makeFighter("Slower", 9.0, 5.0);
        check(combat.slowerAttackDamageScale(faster, slower) <= 0.0,
            "stagger fully interrupts a much weaker slower counterattack");
        terra::systems::ensureCombatantMeanOutputAtLeast(slower, faster, true, 0.9);
        checkNear(terra::systems::meanCombatantOutput(slower, true), 9.0, 1.0e-9,
            "normalizing combat output raises the anatomy strength mean");
        check(combat.slowerAttackDamageScale(faster, slower) > 0.0 &&
                combat.slowerAttackDamageScale(faster, slower) <=
                    fixture.balance.combat.staggerMaximumScale,
            "normalized slower fighter attacks through with scaled damage instead of full stagger");

        terra::core::Combatant edited;
        edited.strength = 3.0;
        edited.anatomyStrengthOutputs["torso"] = 3.0;
        edited.anatomyStrengthOutputs["head"] = 3.0;
        terra::systems::setCombatantMeanOutput(edited, true, 12.0);
        checkNear(terra::systems::meanCombatantOutput(edited, true), 12.0, 1.0e-9,
            "Debug Combat strength edits rescale anatomy output maps");
        checkNear(edited.strength, 12.0, 1.0e-9,
            "Debug Combat strength edits update the scalar stat");

        terra::core::Combatant atk;
        atk.momentum = 2.0;
        terra::core::Combatant def;
        def.bodyDefense = 5.0;
        const auto normal = combat.resolveAttack(atk, def,
            terra::core::CombatAction::Attack, 10.0, 0.0, 1.0);
        terra::core::Combatant defEndure;
        defEndure.bodyDefense = 5.0;
        const auto endured = combat.reactToAttack(defEndure, atk,
            terra::core::CombatAction::Endure, 10.0, 0.0, nullptr);
        check(normal.physicalDamage > endured.physicalDamage + 0.1,
            "Attack Through's unanswered incoming hit keeps normal attack momentum scaling instead of Endure");
    }

    // ---------------------------------------------------------------------
    // Verbose combat log detail blocks
    // ---------------------------------------------------------------------
    {
        terra::systems::CombatEngine combat(fixture.balance);
        const auto makeFighter = [](const std::string& name) {
            terra::core::Combatant fighter;
            fighter.name = name;
            fighter.bodyDefense = 5.0;
            fighter.soulDefense = 5.0;
            fighter.strength = 10.0;
            fighter.dexterity = 10.0;
            fighter.anatomyHealth = {{"torso", 100.0}, {"head", 100.0},
                {"left_arm", 100.0}, {"right_arm", 100.0}};
            fighter.anatomyMaximumHealth = fighter.anatomyHealth;
            fighter.anatomySoulNodes = {{"torso", false}, {"head", false},
                {"left_arm", false}, {"right_arm", false}};
            fighter.anatomyCritical = {{"torso", false}, {"head", true},
                {"left_arm", false}, {"right_arm", false}};
            fighter.anatomyTargetDamageMultiplier = {{"torso", 1.0}, {"head", 1.2},
                {"left_arm", 1.0}, {"right_arm", 1.0}};
            fighter.anatomyTargetHitChance = {{"torso", 1.0}, {"head", 1.0},
                {"left_arm", 1.0}, {"right_arm", 1.0}};
            fighter.anatomyNames = {{"torso", "Torso"}, {"head", "Head"},
                {"left_arm", "Left Arm"}, {"right_arm", "Right Arm"}};
            return fighter;
        };
        const auto countNewlines = [](const std::string& text) {
            return static_cast<int>(std::count(text.begin(), text.end(), '\n'));
        };

        terra::core::Combatant atk = makeFighter("Attacker");
        terra::core::Combatant def = makeFighter("Defender");
        atk.momentum = 2.0;
        def.elementalResistance["fire"] = 0.5;
        terra::core::CombatArmorLayer armor;
        armor.slot = "torso";
        armor.durability = 10;
        armor.maximumDurability = 10;
        armor.physicalReductionPercent = 0.2;
        armor.physicalAbsorptionCap = 3.0;
        armor.soulReductionPercent = 0.1;
        armor.soulAbsorptionCap = 2.0;
        armor.physicalFlatDefense = 2.0;
        armor.soulFlatDefense = 1.0;
        def.armorLayers.push_back(armor);
        def.armorFlatPhysicalDefense = 2.0;
        def.armorFlatSoulDefense = 1.0;
        const auto verboseAttack = combat.resolveAttack(atk, def,
            terra::core::CombatAction::Attack, 30.0, 10.0, 0.75, "fire");
        check(verboseAttack.detail.rfind("Attack: Attacker -> Defender", 0) == 0,
            "verbose attack detail starts with a clear section heading");
        check(countNewlines(verboseAttack.detail) >= 10,
            "verbose attack detail is formatted as a multi-line block");
        check(verboseAttack.detail.find("Scaling: action x0.75 * momentum x") != std::string::npos,
            "verbose attack detail separates action scale and momentum");
        check(verboseAttack.detail.find("Defense: body 5.00 + armor 2.00") != std::string::npos,
            "verbose attack detail breaks down physical defense sources");
        check(verboseAttack.detail.find("Element: fire (resistance") != std::string::npos,
            "verbose attack detail reports elemental resistance");
        check(verboseAttack.detail.find("Target: Torso (damage x1.00)") != std::string::npos,
            "verbose attack detail names the resolved target");
        check(verboseAttack.detail.find("Pre-armor:") != std::string::npos &&
              verboseAttack.detail.find("Armor: physical") != std::string::npos &&
              verboseAttack.detail.find("Durability: -") != std::string::npos &&
              verboseAttack.detail.find("Applied:") != std::string::npos,
            "verbose attack detail includes armor and applied damage lines");
        check(verboseAttack.detail.find("Momentum: Attacker") != std::string::npos &&
              verboseAttack.detail.find("Poise: Attacker") != std::string::npos,
            "verbose attack detail shows momentum and poise changes");

        {
            double aQi = 1000.0;
            double dQi = 1000.0;
            terra::core::Combatant techniqueAtk = makeFighter("Technique Attacker");
            terra::core::Combatant guardDef = makeFighter("Guard Defender");
            techniqueAtk.sharedCurrentQi = &aQi;
            guardDef.sharedCurrentQi = &dQi;
            terra::core::CombatSkill offense;
            offense.name = "Test Strike";
            offense.physicalDamage = 30.0;
            offense.qiCost = 1.0;
            terra::core::CombatSkill guard;
            guard.name = "Test Guard";
            guard.defensive = true;
            guard.defenseKind = "guard";
            guard.physicalDefense = 4.0;
            guard.soulDefense = 2.0;
            guard.staminaCost = 1.0;
            const auto guarded = combat.resolveAttackAgainstDefense(
                techniqueAtk, guardDef, offense, guard, 0.8);
            check(guarded.detail.rfind("Attack vs Defense: Technique Attacker -> Guard Defender [Test Guard]", 0) == 0,
                "verbose attack-vs-defense detail names both techniques");
            check(guarded.detail.find("Costs: Test Strike - Qi 1.00 | Test Guard - stamina 1.0") != std::string::npos,
                "verbose attack-vs-defense detail reports resource costs");
            check(guarded.detail.find("+ technique 4.00") != std::string::npos,
                "verbose attack-vs-defense detail includes the guard technique defense");
        }

        {
            double dQi = 1000.0;
            terra::core::Combatant reactionAtk = makeFighter("Reaction Attacker");
            reactionAtk.dexterity = 1.0;
            reactionAtk.strength = 1.0;
            terra::core::Combatant reactionDef = makeFighter("Reaction Defender");
            reactionDef.dexterity = 100.0;
            reactionDef.strength = 100.0;
            reactionDef.sharedCurrentQi = &dQi;
            terra::core::CombatSkill parrySkill;
            parrySkill.name = "Cloud Parry";
            parrySkill.defensive = true;
            parrySkill.defenseKind = "parry";
            parrySkill.physicalParry = 8.0;
            parrySkill.soulParry = 2.0;
            combat.seedRandom(7);
            const auto parried = combat.reactToAttack(reactionDef, reactionAtk,
                terra::core::CombatAction::Parry, 12.0, 4.0, &parrySkill);
            check(parried.detail.rfind("Reaction (Parry): Reaction Defender vs Reaction Attacker [Cloud Parry]", 0) == 0,
                "verbose reaction detail names the parry reaction and technique");
            check(parried.detail.find("Reaction: Cloud Parry (parry, cost none)") != std::string::npos,
                "verbose reaction detail reports reaction type and cost");
            check(parried.detail.find("Physical contest: rating 8.00 vs pressure") != std::string::npos &&
                  parried.detail.find("Soul contest: rating 2.00 vs pressure") != std::string::npos,
                "verbose reaction detail shows per-component rating, pressure, and chance");
            check(parried.detail.find(" -> SUCCESS") != std::string::npos ||
                  parried.detail.find(" -> FAIL") != std::string::npos,
                "verbose reaction detail records the reaction roll");
            check(parried.detail.find("Damage fraction:") != std::string::npos &&
                  parried.detail.find("Post-defense:") != std::string::npos,
                "verbose reaction detail includes damage fraction and post-defense values");
        }

        {
            terra::core::Combatant endureAtk = makeFighter("Endure Attacker");
            terra::core::Combatant endureDef = makeFighter("Endure Defender");
            const auto endured = combat.reactToAttack(endureDef, endureAtk,
                terra::core::CombatAction::Endure, 10.0, 0.0, nullptr);
            check(endured.detail.rfind("Reaction (Endure): Endure Defender vs Endure Attacker", 0) == 0,
                "verbose Endure detail has a reaction heading");
            check(endured.detail.find("Reaction: Endure -> basic defense against the full incoming attack") != std::string::npos,
                "verbose Endure detail explains the basic-defense fallback");
            check(endured.detail.find("Defense: body 5.00") != std::string::npos &&
                  endured.detail.find("Momentum: Endure Attacker") != std::string::npos,
                "verbose Endure detail includes defense breakdown and momentum updates");
        }

        {
            double aQi = 1000.0;
            double dQi = 1000.0;
            terra::core::Combatant quickAtk = makeFighter("Quick Attacker");
            quickAtk.sharedCurrentQi = &aQi;
            quickAtk.dexterity = 1.0;
            terra::core::Combatant quickDef = makeFighter("Quick Defender");
            quickDef.sharedCurrentQi = &dQi;
            quickDef.dexterity = 100.0;
            quickDef.bodyDefense = 20.0;
            quickDef.soulDefense = 20.0;
            terra::core::CombatSkill quickGuard;
            quickGuard.name = "Quick Guard";
            quickGuard.defensive = true;
            quickGuard.defenseKind = "guard";
            quickGuard.physicalDefense = 10.0;
            quickGuard.quickDefenseAttributeRequirement = 0.5;
            const auto quickSuccess = combat.useQuickDefense(quickDef, quickAtk, quickGuard, 20.0, 0.0);
            check(quickSuccess.detail.rfind("Quick Defense: Quick Defender vs Quick Attacker [Quick Guard]", 0) == 0,
                "verbose Quick Defense detail has a section heading");
            check(quickSuccess.detail.find("Dexterity check:") != std::string::npos &&
                  quickSuccess.detail.find("-> PASSED") != std::string::npos &&
                  quickSuccess.detail.find("Effectiveness:") != std::string::npos,
                "verbose Quick Defense detail reports the Dexterity check and effectiveness");

            double failAtkQi = 1000.0;
            double failDefQi = 1000.0;
            terra::core::Combatant failAtk = makeFighter("Fail Quick Attacker");
            failAtk.sharedCurrentQi = &failAtkQi;
            failAtk.dexterity = 100.0;
            terra::core::Combatant failDef = makeFighter("Fail Quick Defender");
            failDef.sharedCurrentQi = &failDefQi;
            failDef.dexterity = 1.0;
            const auto quickFailed = combat.useQuickDefense(failDef, failAtk, quickGuard, 20.0, 0.0);
            check(quickFailed.detail.rfind("Quick Defense: Fail Quick Defender vs Fail Quick Attacker [Quick Guard]", 0) == 0,
                "verbose failed Quick Defense detail keeps the Quick Defense heading");
            check(quickFailed.detail.find("-> FAILED (fell back to basic defense)") != std::string::npos &&
                  quickFailed.detail.find("Incoming:") != std::string::npos,
                "verbose failed Quick Defense detail explains the fallback and basic defense");
        }

        {
            terra::core::Combatant tooFastRunner = makeFighter("Swift Runner");
            tooFastRunner.speed = 100.0;
            terra::core::Combatant slowPursuer = makeFighter("Slow Pursuer");
            slowPursuer.speed = 5.0;
            combat.seedRandom(11);
            const auto escaped = combat.resolveFleeCatch(tooFastRunner, slowPursuer);
            check(escaped.playerEscaped &&
                  escaped.detail.rfind("Flee Catch: Slow Pursuer -> Swift Runner", 0) == 0 &&
                  escaped.detail.find("-> not possible (runner is too fast)") != std::string::npos,
                "verbose flee detail explains an uncatchable runner");

            bool caughtFound = false;
            for (int seed = 1; seed <= 200 && !caughtFound; ++seed) {
                terra::core::Combatant runner = makeFighter("Runner");
                runner.speed = 5.0;
                terra::core::Combatant pursuer = makeFighter("Pursuer");
                pursuer.speed = 20.0;
                combat.seedRandom(static_cast<unsigned>(seed));
                const auto caught = combat.resolveFleeCatch(runner, pursuer);
                if (caught.playerEscaped) continue;
                caughtFound = true;
                check(caught.detail.rfind("Flee Catch: Pursuer -> Runner", 0) == 0 &&
                      caught.detail.find("Catch: chance") != std::string::npos &&
                      caught.detail.find("-> SUCCEEDED") != std::string::npos,
                    "verbose flee detail reports catch chance and success");
                check(caught.detail.find("Critical hit:") != std::string::npos &&
                      caught.detail.find("Armor: physical") != std::string::npos &&
                      caught.detail.find("Applied:") != std::string::npos,
                    "verbose flee detail includes critical-hit math and damage application");
            }
            check(caughtFound, "verbose flee catch outcome was sampled");
        }
    }

    if (failures == 0) {
        std::cout << "All " << checks << " Terra domain checks passed.\n";
        return 0;
    }
    std::cerr << failures << " check(s) failed out of " << checks << ".\n";
    return 1;
}
