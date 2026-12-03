cmake_minimum_required(VERSION 3.25)

project(TerraRPG VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(SDL3 CONFIG REQUIRED)
find_package(imgui CONFIG REQUIRED)
find_package(nlohmann_json CONFIG REQUIRED)

add_executable(TerraRPG
    src/main.cpp
    src/registry/GameDataRegistry.cpp
    src/registry/ItemRegistry.cpp
    src/core/Inventory.cpp
    src/systems/CharacterGenerator.cpp
    src/systems/CultivationEngine.cpp
    src/systems/CombatEngine.cpp
    src/systems/CombatAIEngine.cpp
    src/systems/NpcSimulationEngine.cpp
    src/systems/SocietyEngine.cpp
    src/ui/CharacterCreationScreen.cpp
    src/render/ImGuiSDLApp.cpp
)

target_include_directories(TerraRPG PRIVATE src)
target_compile_definitions(TerraRPG PRIVATE
    TERRA_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data"
)
target_link_libraries(TerraRPG PRIVATE
    SDL3::SDL3
    imgui::imgui
    nlohmann_json::nlohmann_json
)

if(MSVC)
    target_compile_options(TerraRPG PRIVATE /W4 /permissive- /EHsc)
else()
    target_compile_options(TerraRPG PRIVATE -Wall -Wextra -Wpedantic)
endif()

add_custom_command(TARGET TerraRPG POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${CMAKE_CURRENT_SOURCE_DIR}/data"
        "$<TARGET_FILE_DIR:TerraRPG>/data"
)
