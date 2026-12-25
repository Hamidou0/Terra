cmake_minimum_required(VERSION 3.25)

project(TerraRPG VERSION 0.2.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

enable_testing()

find_package(SDL3 CONFIG REQUIRED)
find_package(SDL3_image CONFIG REQUIRED)
find_package(imgui CONFIG REQUIRED)
find_package(nlohmann_json CONFIG REQUIRED)

# Platform-independent simulation layer. No SDL, ImGui, or rendering headers
# may appear in this target.
add_library(TerraDomain STATIC
    src/config/BalanceConfig.cpp
    src/registry/GameDataRegistry.cpp
    src/registry/ItemRegistry.cpp
    src/registry/CraftingRegistry.cpp
    src/core/Economy.cpp
    src/core/Inventory.cpp
    src/systems/ActivityEngine.cpp
    src/systems/ItemPowerClassifier.cpp
    src/systems/ItemCatalog.cpp
    src/systems/IngredientPool.cpp
    src/systems/KitSystem.cpp
    src/systems/GatheringResolver.cpp
    src/systems/MarketEngine.cpp
    src/systems/EncounterEngine.cpp
    src/systems/NpcLoadoutGenerator.cpp
    src/systems/AffinityProgressionEngine.cpp
    src/systems/AncestryEngine.cpp
    src/systems/AttributeProgressionEngine.cpp
    src/systems/BodySpeed.cpp
    src/systems/CharacterGenerator.cpp
    src/systems/CombatAIEngine.cpp
    src/systems/CombatEngine.cpp
    src/systems/CombatSpeedRules.cpp
    src/systems/CombatStyleEngine.cpp
    src/systems/CraftingEngine.cpp
    src/systems/CraftingKnowledgeEngine.cpp
    src/systems/CraftingMinigames.cpp
    src/systems/CultivationEngine.cpp
    src/systems/DerivedStatsEngine.cpp
    src/systems/EquipmentEngine.cpp
    src/systems/FarmSystem.cpp
    src/systems/InjuryEngine.cpp
    src/systems/InformationEngine.cpp
    src/systems/IntentReadEngine.cpp
    src/systems/NeedsEngine.cpp
    src/systems/NpcSimulationEngine.cpp
    src/systems/PerceptionEngine.cpp
    src/systems/SaveManager.cpp
    src/systems/SocietyEngine.cpp
    src/systems/TechniqueProgressionEngine.cpp
    src/systems/TownEngine.cpp
    src/systems/PlaceLayout.cpp
    src/systems/PlacePopulation.cpp
    src/systems/AnatomyOutput.cpp
    src/systems/CharacterModifiers.cpp
    src/systems/BloodEngine.cpp
    src/systems/TerrainHazardEngine.cpp
    src/systems/ConsumableEngine.cpp
    src/systems/PopulaceEngine.cpp
    src/systems/WildlifeEngine.cpp
    src/systems/TownLayoutEngine.cpp
    src/systems/TownMapEngine.cpp
    src/systems/TownWalkController.cpp
    src/systems/WildsMapEngine.cpp
    src/systems/WorldRegionEngine.cpp
    src/systems/LocalAreaEngine.cpp
    src/systems/WildernessEngine.cpp
    src/systems/WildernessDirector.cpp
    src/systems/WildernessMotion.cpp
    src/systems/FireSystem.cpp
    src/systems/InfiltrationEngine.cpp
   src/systems/TownPulseEngine.cpp
    src/systems/UtilitySkillEngine.cpp
    src/systems/NpcMindEngine.cpp
   src/systems/QuestEngine.cpp
    src/systems/LootEngine.cpp
    src/systems/OrganizationSystem.cpp
    src/systems/NpcSocialEngine.cpp
)
target_include_directories(TerraDomain PUBLIC src)
target_compile_definitions(TerraDomain PUBLIC
    TERRA_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data"
    TERRA_SAVE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/saves"
)
target_link_libraries(TerraDomain PUBLIC nlohmann_json::nlohmann_json)

add_executable(TerraRPG
    src/main.cpp
    src/app/GameSession.cpp
    src/app/GameSessionOrganization.cpp
    src/app/GameSessionSocial.cpp
    src/app/GameSessionInternal.cpp
    src/app/GameSessionWorld.cpp
    src/app/GameSessionDaily.cpp
    src/ui/Theme.cpp
    src/ui/theme/Fonts.cpp
    src/ui/theme/Assets.cpp
    src/ui/visuals/Visuals.cpp
    src/ui/visuals/BiomeLook.cpp
    src/ui/shell/AppShell.cpp
    src/ui/components/Panel.cpp
    src/ui/components/Widgets.cpp
    src/ui/components/SplitPane.cpp
    src/ui/components/Modal.cpp
    src/ui/components/CombatWidgets.cpp
    src/ui/MainMenuScreen.cpp
    src/ui/CharacterCreationScreen.cpp
    src/ui/CharacterSheetScreen.cpp
    src/ui/CraftingScreen.cpp
    src/ui/InventoryScreen.cpp
    src/ui/ItemFilter.cpp
    src/ui/RecipePanel.cpp
    src/ui/ItemListWidget.cpp
    src/ui/CultivationScreen.cpp
    src/ui/SparringScreen.cpp
    src/ui/WorldScreen.cpp
    src/ui/WorldScreenInternal.cpp
    src/ui/WorldScreenNpc.cpp
    src/ui/TownMapPanel.cpp
    src/ui/FarmPanel.cpp
    src/ui/FirePanel.cpp
    src/ui/RealmMapPanel.cpp
    src/ui/LocalAreaPanel.cpp
    src/ui/WildsMapPanel.cpp
    src/ui/DebugCombatScreen.cpp
    src/ui/UiGalleryScreen.cpp
    src/render/ImGuiSDLApp.cpp
)
target_link_libraries(TerraRPG PRIVATE
    TerraDomain
    SDL3::SDL3
    $<IF:$<TARGET_EXISTS:SDL3_image::SDL3_image-shared>,SDL3_image::SDL3_image-shared,SDL3_image::SDL3_image-static>
    imgui::imgui
)
target_include_directories(TerraRPG PRIVATE src/ui)
target_compile_definitions(TerraRPG PRIVATE
    TERRA_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data"
    TERRA_ASSET_DIR="${CMAKE_CURRENT_SOURCE_DIR}/assets"
)

set(TERRA_TEST_GAME_SESSION_SOURCES
    src/app/GameSession.cpp
    src/app/GameSessionOrganization.cpp
    src/app/GameSessionSocial.cpp
    src/app/GameSessionInternal.cpp
    src/app/GameSessionWorld.cpp
    src/app/GameSessionDaily.cpp
)

function(terra_add_test_suite target_name source_file)
    add_executable(${target_name}
        ${source_file}
        ${TERRA_TEST_GAME_SESSION_SOURCES}
    )
    target_link_libraries(${target_name} PRIVATE TerraDomain)
    if(MSVC)
        # Registry loading nests several large frames in Debug; give the
        # executables headroom beyond the 1 MB default stack.
        target_link_options(${target_name} PRIVATE /STACK:8388608)
        target_compile_options(${target_name} PRIVATE /W4 /permissive- /EHsc /bigobj)
    else()
        target_compile_options(${target_name} PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    add_test(NAME ${target_name} COMMAND ${target_name})
    set_tests_properties(${target_name} PROPERTIES LABELS "domain")
endfunction()

terra_add_test_suite(TerraCoreTests tests/TerraCoreTests.cpp)
terra_add_test_suite(TerraCombatTests tests/TerraCombatTests.cpp)
terra_add_test_suite(TerraCultivationTests tests/TerraCultivationTests.cpp)
terra_add_test_suite(TerraWorldTests tests/TerraWorldTests.cpp)
# Build-only umbrella target preserving the historical `--target TerraTests` command.
add_custom_target(TerraTests DEPENDS
    TerraCoreTests
    TerraCombatTests
    TerraCultivationTests
    TerraWorldTests
)

if(MSVC)
    target_link_options(TerraRPG PRIVATE /STACK:8388608)
    target_compile_options(TerraDomain PRIVATE /W4 /permissive- /EHsc)
    target_compile_options(TerraRPG PRIVATE /W4 /permissive- /EHsc)
else()
    target_compile_options(TerraDomain PRIVATE -Wall -Wextra -Wpedantic)
    target_compile_options(TerraRPG PRIVATE -Wall -Wextra -Wpedantic)
endif()

add_custom_command(TARGET TerraRPG POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${CMAKE_CURRENT_SOURCE_DIR}/data"
        "$<TARGET_FILE_DIR:TerraRPG>/data"
)

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/assets")
    add_custom_command(TARGET TerraRPG POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${CMAKE_CURRENT_SOURCE_DIR}/assets"
            "$<TARGET_FILE_DIR:TerraRPG>/assets"
    )
endif()
