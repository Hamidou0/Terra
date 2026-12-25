#pragma once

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
#include "systems/MethodAlignment.h"
#include "systems/TerrainHazardEngine.h"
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
#include "systems/ItemCatalog.h"
#include "systems/IngredientPool.h"
#include "systems/KitSystem.h"
#include "systems/MarketEngine.h"
#include "systems/EncounterEngine.h"
#include "systems/QuestEngine.h"
#include "systems/GatheringResolver.h"
#include "systems/NpcLoadoutGenerator.h"
#include "systems/TownWalkController.h"
#include "systems/AnatomyOutput.h"
#include "systems/BloodEngine.h"
#include "systems/CharacterModifiers.h"
#include "systems/ConsumableEngine.h"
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
#ifdef _WIN32
#include <process.h>
#else
#include <unistd.h>
#endif

namespace terra::tests {
using json = nlohmann::json;

inline int failures = 0;
inline int checks = 0;

inline void check(bool condition, const std::string& label) {
    ++checks;
    if (std::getenv("TERRA_TEST_TRACE") != nullptr)
        std::cerr << "[trace] " << checks << ": " << label << std::endl;
    if (condition) return;
    ++failures;
    std::cerr << "FAIL: " << label << '\n';
}

inline void checkNear(double actual, double expected, double tolerance, const std::string& label) {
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
inline unsigned long processId() {
#ifdef _WIN32
    return static_cast<unsigned long>(_getpid());
#else
    return static_cast<unsigned long>(getpid());
#endif
}

// Unique temporary path per process for tests that pass a path string directly
// to SaveManager or GameSession. Existing cleanup calls still remove it.
inline std::string uniqueTempPath(const std::string& filename) {
    static int counter = 0;
    return (std::filesystem::temp_directory_path() /
        (filename + "_" + std::to_string(processId()) + "_" + std::to_string(++counter))).string();
}

struct TempDir {
    std::filesystem::path path;

    explicit TempDir(const std::string& prefix) {
        static int counter = 0;
        const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
        path = std::filesystem::temp_directory_path() /
            (prefix + "_" + std::to_string(stamp) + "_" + std::to_string(processId()) +
             "_" + std::to_string(++counter));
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
            (filename + "_" + std::to_string(stamp) + "_" + std::to_string(processId()) +
             "_" + std::to_string(++counter) + ".json");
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
 
inline bool copyCraftingData(const std::filesystem::path& destination, std::string& error) {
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
 
inline bool readJsonFile(const std::filesystem::path& path, json& result, std::string& error) {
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
 
inline bool writeJsonFile(const std::filesystem::path& path, const json& value, std::string& error) {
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
inline bool loadCraftingVariant(const std::string& fileName,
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
inline void expectCraftingRejected(const std::string& label, const std::string& fileName,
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
 
inline terra::core::Batch makeTestBatch(std::unordered_map<std::string, double> traits) {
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
 
inline int inventoryQuantity(const terra::core::Character& character, const std::string& itemId) {
    int total = 0;
    for (const auto& stack : character.inventory.stacks)
        if (stack.itemId == itemId) total += stack.quantity;
    return total;
}
 
inline const terra::core::InventoryStack* inventoryInstance(const terra::core::Character& character,
                                                     const std::string& instanceId) {
    for (const auto& stack : character.inventory.stacks)
        if (stack.instanceId == instanceId) return &stack;
    return nullptr;
}

inline auto makeAddItemToCharacterHelper(Fixture& fixture) {
    return [&fixture](terra::core::Character& character,
                      const std::string& itemId, int quantity) {
        const auto found = fixture.items.items().find(itemId);
        if (found == fixture.items.items().end()) return false;
        return character.inventory.add(found->second, quantity);
    };
}

inline auto makePlaceTownPlayerAdjacentToHelper() {
    return [](terra::app::GameSession& session, const std::string& actorId) {
        terra::systems::GridPoint target;
        if (!session.actorAttackCell(actorId, target)) return false;
        const auto* town = session.towns().town(session.state().currentTownId);
        if (town == nullptr) return false;
        auto& space = terra::systems::TownMapEngine::space(session.state(), town->id);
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
}

inline auto makePlaceWildernessPlayerAdjacentToHelper() {
    return [](terra::app::GameSession& session, const std::string& actorId) {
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
}

inline auto makePlaceLocalPlayerAdjacentToCellHelper() {
    return [](terra::app::GameSession& session, int targetX, int targetY) {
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
}

inline auto makeFinishTransitHelper() {
    return [](terra::app::GameSession& session) {
        for (int i = 0; i < 600; ++i) {
            if (session.state().transit.active) {
                if (session.state().activity.active) {
                    terra::core::Command advance;
                    advance.type = terra::core::CommandType::AdvanceActivity;
                    advance.amount = 24.0;
                    session.execute(advance);
                } else {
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
}

inline void resetCounters() {
    failures = 0;
    checks = 0;
}

inline int finishSuite(const char* suiteName) {
    if (failures == 0) {
        std::cout << "All " << checks << " Terra domain checks passed (" << suiteName << ").\n";
        return 0;
    }
    std::cerr << failures << " check(s) failed out of " << checks << " (" << suiteName << ").\n";
    return 1;
}

} // namespace terra::tests

