#include "ImGuiSDLApp.h"

#include "ui/CharacterCreationScreen.h"
#include "ui/CharacterSheetScreen.h"
#include "ui/CraftingScreen.h"
#include "ui/CultivationScreen.h"
#include "ui/DebugCombatScreen.h"
#include "ui/InventoryScreen.h"
#include "ui/MainMenuScreen.h"
#include "ui/SparringScreen.h"
#include "ui/Theme.h"
#include "ui/WorldScreen.h"

#include <SDL3/SDL.h>
#include <imgui.h>
#include <imgui_impl_sdl3.h>
#include <imgui_impl_sdlrenderer3.h>
#include <nlohmann/json.hpp>
#include <algorithm>
#include <cmath>
#include <fstream>
#include <string>

namespace terra::render {
namespace {

struct PersistedSettings {
    int textScaleIndex{1};
    double clockSpeed{0.5};
};

std::string settingsPath() {
#ifdef TERRA_SAVE_DIR
    return std::string(TERRA_SAVE_DIR) + "/settings.json";
#else
    return "saves/settings.json";
#endif
}

PersistedSettings loadSettings() {
    PersistedSettings settings;
    std::ifstream input(settingsPath());
    if (!input) return settings;
    try {
        nlohmann::json root;
        input >> root;
        settings.textScaleIndex = std::clamp(root.value("textScaleIndex", 1), 0, 4);
        settings.clockSpeed = std::clamp(root.value("clockSpeed", 0.5), 0.1, 4.0);
    } catch (...) {
        return PersistedSettings{};
    }
    return settings;
}

void saveSettings(const PersistedSettings& settings) {
    std::ofstream output(settingsPath());
    if (!output) return;
    output << nlohmann::json{{"textScaleIndex", settings.textScaleIndex},
        {"clockSpeed", settings.clockSpeed}}.dump(2);
}

} // namespace

bool ImGuiSDLApp::run(const registry::GameDataRegistry& data, const registry::ItemRegistry& items,
                      const config::BalanceConfig& balance) {
    if (!SDL_Init(SDL_INIT_VIDEO)) return false;
    SDL_Window* window = nullptr;
    SDL_Renderer* renderer = nullptr;
    if (!SDL_CreateWindowAndRenderer("Terra — Xianxia RPG", 1600, 1000, SDL_WINDOW_RESIZABLE, &window, &renderer)) {
        SDL_Quit();
        return false;
    }
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGui::StyleColorsDark();
    terra::ui::applyTerraTheme();
    ImGui_ImplSDL3_InitForSDLRenderer(window, renderer);
    ImGui_ImplSDLRenderer3_Init(renderer);

    app::GameSession session(data, items, balance);
    PersistedSettings settings = loadSettings();
    session.setWorldClockSpeedMultiplier(settings.clockSpeed);
    app::AppScreen screen = app::AppScreen::MainMenu;
    ui::MainMenuScreen mainMenu;
    ui::CharacterCreationScreen characterCreation;
    ui::CharacterSheetScreen characterSheet;
    ui::InventoryScreen inventory;
    ui::CraftingScreen crafting;
    ui::CultivationScreen cultivation;
    ui::SparringScreen sparring;
    ui::WorldScreen world;
    ui::DebugCombatScreen debugCombat;

    bool running = true;
    Uint64 lastTicks = SDL_GetTicks();
    double worldClockAccumulator = 0.0;
    const float textScaleValues[] = {0.85f, 1.0f, 1.15f, 1.30f, 1.50f};
    const char* textScaleLabels[] = {"0.85x", "1.0x", "1.15x", "1.30x", "1.50x"};
    int textScaleIndex = settings.textScaleIndex;
    while (running) {
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            ImGui_ImplSDL3_ProcessEvent(&event);
            if (event.type == SDL_EVENT_QUIT) running = false;
        }
        const Uint64 nowTicks = SDL_GetTicks();
        const double elapsedSeconds = std::min(5.0,
            static_cast<double>(nowTicks - lastTicks) / 1000.0);
        lastTicks = nowTicks;
        ImGui_ImplSDLRenderer3_NewFrame();
        ImGui_ImplSDL3_NewFrame();
        ImGui::NewFrame();
        ImGui::GetIO().FontGlobalScale = textScaleValues[textScaleIndex];

        if (session.hasCharacter() && screen != app::AppScreen::MainMenu &&
            screen != app::AppScreen::CharacterCreation &&
            !session.state().deathPending &&
            balance.world.realSecondsPerGameHour > 0.0) {
            worldClockAccumulator += elapsedSeconds;
            const double secondsPerHour = balance.world.realSecondsPerGameHour /
                std::max(0.1, session.worldClockSpeedMultiplier());
            double secondsPerTick = secondsPerHour / 6.0; // 10-minute ticks
            // Wilderness transit pace (Phase U3): walking the road runs the
            // clock faster in real time, capped per leg in GameSession.
            const bool transitMoving = session.inTransit() &&
                (!session.state().activity.active ||
                 session.state().activity.kind == core::ActivityKind::Wait);
            if (transitMoving) {
                const double pace = session.transitRealSecondsPerGameMinute();
                if (pace > 0.0) {
                    const double transitTick = pace * 10.0 /
                        std::max(0.1, session.worldClockSpeedMultiplier());
                    secondsPerTick = std::max(0.05, std::min(secondsPerTick, transitTick));
                }
            }
            while (worldClockAccumulator >= secondsPerTick) {
                worldClockAccumulator -= secondsPerTick;
                if (session.state().activity.active) {
                    core::Command advance;
                    advance.type = core::CommandType::AdvanceActivity;
                    advance.amount = 1.0 / 6.0;
                    session.execute(advance);
                } else {
                    session.advanceHours(1.0 / 6.0);
                }
            }
        }

        if (session.hasCharacter() && screen != app::AppScreen::MainMenu &&
            screen != app::AppScreen::CharacterCreation) {
            const auto& state = session.state();
            double hourValue = std::fmod(state.hoursIntoDay, 24.0);
            if (hourValue < 0.0) hourValue += 24.0;
            const int hour = static_cast<int>(std::floor(hourValue));
            const int minute = static_cast<int>((hourValue - hour) * 60.0);
            const char* phase = hour < 5 ? "Night" : hour < 8 ? "Dawn" :
                hour < 17 ? "Day" : hour < 20 ? "Dusk" : "Night";
            const ImGuiViewport* viewport = ImGui::GetMainViewport();
            ImGui::SetNextWindowPos(viewport->WorkPos, ImGuiCond_Always);
            ImGui::SetNextWindowSize(ImVec2(viewport->WorkSize.x, ui::GlobalHudHeight),
                ImGuiCond_Always);
            ImGui::Begin("##global-hud", nullptr,
                ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoSavedSettings |
                ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse |
                ImGuiWindowFlags_NoNav);
            ImGui::TextColored(ImVec4(0.82f, 0.65f, 0.29f, 1.0f),
                "Day %lld   %02d:%02d   %s", state.world.day, hour, minute, phase);
            ImGui::SameLine(0.0f, 24.0f);
            ImGui::TextUnformatted("Time speed");
            const double speeds[] = {0.25, 0.5, 1.0, 2.0, 4.0};
            const char* speedLabels[] = {"0.25x", "0.5x", "1x", "2x", "4x"};
            for (int index = 0; index < 5; ++index) {
                ImGui::SameLine();
                const bool selected =
                    std::abs(session.worldClockSpeedMultiplier() - speeds[index]) < 1.0e-6;
                if (ImGui::RadioButton((std::string(speedLabels[index]) + "##clock").c_str(),
                        selected)) {
                    session.setWorldClockSpeedMultiplier(speeds[index]);
                    settings.clockSpeed = speeds[index];
                    saveSettings(settings);
                }
            }
            ImGui::SameLine(0.0f, 24.0f);
            ImGui::TextUnformatted("Text scale");
            ImGui::SameLine();
            ImGui::SetNextItemWidth(90.0f);
            if (ImGui::Combo("##text-scale", &textScaleIndex, textScaleLabels,
                    IM_ARRAYSIZE(textScaleLabels))) {
                settings.textScaleIndex = textScaleIndex;
                saveSettings(settings);
            }
            if (state.activity.active) {
                ImGui::SameLine(0.0f, 24.0f);
                ImGui::TextDisabled("%s %d/%d h", core::activityKindId(state.activity.kind),
                    state.activity.completedHours, state.activity.totalHours);
            } else if (state.activity.kind != core::ActivityKind::None &&
                       state.activity.kind != core::ActivityKind::MaterialStudy &&
                       state.activity.totalHours > 0) {
                ImGui::SameLine(0.0f, 24.0f);
                if (ImGui::SmallButton("Repeat last activity")) {
                    core::Command repeat;
                    repeat.type = core::CommandType::BeginActivity;
                    repeat.activityKind = state.activity.kind;
                    repeat.targetId = state.activity.targetId;
                    repeat.locationId = state.activity.locationId;
                    repeat.buildingId = state.activity.buildingId;
                    repeat.actorId = state.activity.actorId;
                    repeat.amount = static_cast<double>(state.activity.totalHours);
                    const auto result = session.execute(repeat);
                    session.setStatus(result.message);
                }
            }
            {
                const auto& character = session.character();
                const auto* townDef = session.towns().town(state.currentTownId);
                const auto* here = session.playerLocation();
                const double limiting = character.needs.limitingFatigue();
                const char* condition = limiting > 70.0 ? "Fresh" :
                    limiting > 40.0 ? "Tired" : limiting > 15.0 ? "Exhausted" : "Collapse risk";
                const char* hungerWord = character.needs.hunger < 25.0 ? "Full" :
                    character.needs.hunger < 60.0 ? "Peckish" :
                    character.needs.hunger < 85.0 ? "Hungry" : "Starving";
                std::string weather;
                if (const auto pulseIt = state.townPulse.find(state.currentTownId);
                    pulseIt != state.townPulse.end() && !pulseIt->second.weatherKind.empty() &&
                    pulseIt->second.weatherKind != "clear")
                    weather = " | Weather: " + pulseIt->second.weatherKind;
                if (viewport->WorkSize.x >= 900.0f) {
                    ImGui::TextDisabled("%s%s | Gold %d | Stones %d | Pack %.1f/%.1f | %s, %s%s | Sense %.0f/%.0f",
                        townDef ? townDef->name.c_str() : state.currentTownId.c_str(),
                        here ? (" — " + here->name).c_str() : "",
                        character.goldCoins, character.spiritStones,
                        character.inventory.carriedWeight, character.inventory.maximumWeight,
                        condition, hungerWord, weather.c_str(),
                        character.divineSense.current, character.divineSense.maximum);
                } else {
                    ImGui::TextDisabled("%s | Gold %d | Stones %d",
                        townDef ? townDef->name.c_str() : state.currentTownId.c_str(),
                        character.goldCoins, character.spiritStones);
                }
                ImGui::SameLine();
                if (state.pendingLoot.active)
                    ImGui::TextColored(ImVec4(0.95f, 0.80f, 0.35f, 1.0f), "Loot waiting!");
                if (state.masterMode) {
                    ImGui::SameLine();
                    ImGui::TextColored(ImVec4(0.80f, 0.55f, 0.95f, 1.0f), "[Master Mode]");
                }
                if (state.hardcoreMode) {
                    ImGui::SameLine();
                    ImGui::TextColored(ImVec4(0.95f, 0.45f, 0.40f, 1.0f), "[Hardcore]");
                }
            }
            ImGui::End();
        }

        switch (screen) {
            case app::AppScreen::MainMenu:
                mainMenu.draw(session, screen, running, characterCreation);
                break;
            case app::AppScreen::CharacterCreation:
                characterCreation.draw(session, screen);
                break;
            case app::AppScreen::CharacterSheet:
                characterSheet.draw(session, screen);
                break;
            case app::AppScreen::Inventory:
                inventory.draw(session, screen);
                break;
            case app::AppScreen::Crafting:
                crafting.draw(session, screen);
                break;
            case app::AppScreen::Cultivation:
                cultivation.draw(session, screen);
                break;
            case app::AppScreen::Sparring:
                sparring.draw(session, screen);
                break;
            case app::AppScreen::World:
                world.draw(session, screen);
                break;
            case app::AppScreen::DebugCombat:
                debugCombat.draw(session, screen);
                break;
        }

        ImGui::Render();
        SDL_SetRenderDrawColor(renderer, 15, 15, 20, 255);
        SDL_RenderClear(renderer);
        ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), renderer);
        SDL_RenderPresent(renderer);
    }

    ImGui_ImplSDLRenderer3_Shutdown();
    ImGui_ImplSDL3_Shutdown();
    ImGui::DestroyContext();
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return true;
}

} // namespace terra::render
