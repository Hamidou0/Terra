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
#include "ui/UiGalleryScreen.h"
#include "ui/shell/AppShell.h"
#include "ui/shell/UiState.h"
#include "ui/theme/Assets.h"
#include "ui/theme/Fonts.h"

#include <SDL3/SDL.h>
#include <SDL3_image/SDL_image.h>
#include <imgui.h>
#include <imgui_impl_sdl3.h>
#include <imgui_impl_sdlrenderer3.h>
#include <nlohmann/json.hpp>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>
#include <utility>
#include <vector>

namespace terra::render {
namespace {

struct PersistedSettings {
    int textScaleIndex{1};
    double clockSpeed{0.5};
    bool railCollapsed{false};
    bool travelMapExpanded{false};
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
        settings.railCollapsed = root.value("railCollapsed", false);
        settings.travelMapExpanded = root.value("travelMapExpanded", false);
    } catch (...) {
        return PersistedSettings{};
    }
    return settings;
}

void saveSettings(const PersistedSettings& settings) {
    std::ofstream output(settingsPath());
    if (!output) return;
    output << nlohmann::json{{"textScaleIndex", settings.textScaleIndex},
        {"clockSpeed", settings.clockSpeed},
        {"railCollapsed", settings.railCollapsed},
        {"travelMapExpanded", settings.travelMapExpanded}}.dump(2);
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
    {
        const char* driverName = SDL_GetRendererName(renderer);
        std::printf("[render] driver=%s\n",
            driverName != nullptr ? driverName : "?");
    }
    // Vsync caps presentation to the display refresh and stops the event
    // loop from busy-spinning a core at 100% (the loop polls without waiting).
    const bool vsyncEnabled = SDL_SetRenderVSync(renderer, 1);
    std::printf("[render] vsync %s (%s)\n", vsyncEnabled ? "enabled" : "unavailable",
        SDL_GetError());
    bool fpsOverlay = SDL_getenv("TERRA_FPS") != nullptr;
    int lastDrawCmds = 0;
    int lastVertices = 0;
    int lastIndices = 0;
    double frameMsSmoothed = 0.0;
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGui::StyleColorsDark();
    terra::ui::applyTerraTheme();
    ImGui_ImplSDL3_InitForSDLRenderer(window, renderer);
    ImGui_ImplSDLRenderer3_Init(renderer);

    app::GameSession session(data, items, balance);
    PersistedSettings settings = loadSettings();
    session.setWorldClockSpeedMultiplier(settings.clockSpeed);

    terra::ui::UiState uiState;
    uiState.textScaleIndex = settings.textScaleIndex;
    uiState.appliedTextScaleIndex = settings.textScaleIndex;
    uiState.railCollapsed = settings.railCollapsed;
    uiState.travelMapExpanded = settings.travelMapExpanded;
    const float textScaleValues[] = {0.85f, 1.0f, 1.15f, 1.30f, 1.50f};

    terra::ui::fonts::FontSet fontSet;
    bool customFonts = terra::ui::fonts::load(fontSet,
        textScaleValues[uiState.textScaleIndex]);
    const ImGuiStyle baseStyle = ImGui::GetStyle();
    ImGui::GetStyle().ScaleAllSizes(textScaleValues[uiState.textScaleIndex]);

    terra::ui::Assets assets;
    assets.load(renderer);
    terra::ui::AppShell shell;

    app::AppScreen screen = app::AppScreen::MainMenu;
    const bool smokeMode = SDL_getenv("TERRA_UI_SMOKE") != nullptr;
    if (smokeMode) {
        session.setSaveSlot(1);
        std::string message;
        if (session.load(message)) {
            std::printf("UI smoke: loaded slot 1 (%s)\n", message.c_str());
            screen = app::AppScreen::CharacterSheet;
        } else {
            std::printf("UI smoke: could not load slot 1 (%s)\n", message.c_str());
        }
    }
    ui::MainMenuScreen mainMenu;
    ui::CharacterCreationScreen characterCreation;
    ui::CharacterSheetScreen characterSheet;
    ui::InventoryScreen inventory;
    ui::CraftingScreen crafting;
    ui::CultivationScreen cultivation;
    ui::SparringScreen sparring;
    ui::WorldScreen world;
    ui::DebugCombatScreen debugCombat;
    ui::UiGalleryScreen uiGallery;

    bool running = true;
    Uint64 lastTicks = SDL_GetTicks();
    double worldClockAccumulator = 0.0;
    int smokeStage = 0;
    int smokeFrames = 0;
    static const app::AppScreen smokeScreens[] = {
        app::AppScreen::CharacterSheet,
        app::AppScreen::Inventory,
        app::AppScreen::Cultivation,
        app::AppScreen::World,
        app::AppScreen::Crafting,
        app::AppScreen::Sparring,
        app::AppScreen::DebugCombat,
        app::AppScreen::UiGallery,
        app::AppScreen::CharacterCreation,
        app::AppScreen::MainMenu,
        app::AppScreen::World,
    };
    constexpr int smokeScreenCount = static_cast<int>(sizeof(smokeScreens) / sizeof(smokeScreens[0]));
    while (running) {
        if (smokeMode) {
            if (smokeFrames == 0) {
                if (smokeStage >= smokeScreenCount) {
                    running = false;
                    continue;
                }
                if (smokeStage == smokeScreenCount - 1) {
                    // Regression: map in run one, Main Menu/New Game reset,
                    // then map again must not touch the previous run's caches.
                    auto previousCharacter = session.character();
                    session.resetForNewGame();
                    session.beginNewGame(std::move(previousCharacter));
                }
                screen = smokeScreens[smokeStage];
                uiState.textScaleIndex = smokeStage % 5;
                std::printf("UI smoke: %d/%d screen=%d textScale=%d\n", smokeStage + 1,
                    smokeScreenCount, static_cast<int>(screen), uiState.textScaleIndex);
            }
            ++smokeFrames;
            if (smokeFrames >= 12) {
                smokeFrames = 0;
                ++smokeStage;
            }
        }
        // Smoke fixture: render one real-time walk so the route, tween, and
        // map controls are exercised by the screenshot pass.
        static bool smokeWalkStarted = false;
        if (smokeMode && !smokeWalkStarted && screen == app::AppScreen::World &&
            session.hasCharacter() && session.townSpace().currentBuildingId.empty()) {
            smokeWalkStarted = true;
            if (const auto* town = session.towns().town(session.state().currentTownId)) {
                int bestX = -1;
                int bestY = -1;
                std::size_t bestLength = 0;
                for (int y = 0; y < town->mapHeight; ++y) {
                    for (int x = 0; x < town->mapWidth; ++x) {
                        std::vector<systems::GridPoint> path;
                        if (systems::TownMapEngine::walkingPath(*town,
                                session.townSpace().playerGridX,
                                session.townSpace().playerGridY, x, y, path) &&
                            path.size() > bestLength) {
                            bestLength = path.size();
                            bestX = x;
                            bestY = y;
                        }
                    }
                }
                if (bestX >= 0) {
                    core::Command walk;
                    walk.type = core::CommandType::WalkInTown;
                    walk.gridX = bestX;
                    walk.gridY = bestY;
                    session.execute(walk);
                }
            }
        }
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            ImGui_ImplSDL3_ProcessEvent(&event);
            if (event.type == SDL_EVENT_QUIT) running = false;
            if (event.type == SDL_EVENT_KEY_DOWN && event.key.key == SDLK_F3)
                fpsOverlay = !fpsOverlay;
        }
        const Uint64 nowTicks = SDL_GetTicks();
        const double elapsedSeconds = std::min(5.0,
            static_cast<double>(nowTicks - lastTicks) / 1000.0);
        lastTicks = nowTicks;
        if (uiState.textScaleIndex != uiState.appliedTextScaleIndex) {
            uiState.appliedTextScaleIndex = uiState.textScaleIndex;
            ImGui::GetStyle() = baseStyle;
            ImGui::GetStyle().ScaleAllSizes(textScaleValues[uiState.textScaleIndex]);
            if (customFonts) {
                terra::ui::fonts::unload();
                fontSet = {};
                customFonts = terra::ui::fonts::load(fontSet,
                    textScaleValues[uiState.textScaleIndex]);
            }
        }
        ImGui_ImplSDLRenderer3_NewFrame();
        ImGui_ImplSDL3_NewFrame();
        ImGui::NewFrame();
        ImGui::GetIO().FontGlobalScale = customFonts
            ? 1.0f : textScaleValues[uiState.textScaleIndex];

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
            // Cap catch-up work per frame: after a hitch the clock slips a
            // little instead of spiralling (each tick also carries hourly /
            // daily simulation bursts that would compound the stall).
            int ticksThisFrame = 0;
            while (worldClockAccumulator >= secondsPerTick && ticksThisFrame < 2) {
                ++ticksThisFrame;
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
            if (worldClockAccumulator >= secondsPerTick)
                worldClockAccumulator = secondsPerTick;
            // The avatar walks on the same real-time clock as the world; time
            // passes whether the player is moving or standing still.
            session.updateTownWalk(elapsedSeconds);
        }

        shell.begin(session, screen, uiState, assets);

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
                inventory.draw(session, screen, &assets);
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
                world.draw(session, screen, assets);
                break;
            case app::AppScreen::DebugCombat:
                debugCombat.draw(session, screen);
                break;
            case app::AppScreen::UiGallery:
                uiGallery.draw(session, screen);
                break;
        }

        shell.end(session, uiState);

        if (uiState.clockSpeedChanged) {
            settings.clockSpeed = session.worldClockSpeedMultiplier();
            saveSettings(settings);
            uiState.clockSpeedChanged = false;
        }
        if (settings.textScaleIndex != uiState.textScaleIndex) {
            settings.textScaleIndex = uiState.textScaleIndex;
            saveSettings(settings);
        }
        if (settings.railCollapsed != uiState.railCollapsed ||
            settings.travelMapExpanded != uiState.travelMapExpanded) {
            settings.railCollapsed = uiState.railCollapsed;
            settings.travelMapExpanded = uiState.travelMapExpanded;
            saveSettings(settings);
        }

        if (fpsOverlay) {
            const double frameMs = ImGui::GetIO().DeltaTime * 1000.0;
            frameMsSmoothed = frameMsSmoothed <= 0.0
                ? frameMs : frameMsSmoothed * 0.9 + frameMs * 0.1;
            ImGui::SetNextWindowPos(ImVec2(ImGui::GetIO().DisplaySize.x - 330.0f, 8.0f),
                ImGuiCond_Always);
            if (ImGui::Begin("Performance (F3)", nullptr,
                    ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize |
                        ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_AlwaysAutoResize)) {
                ImGui::Text("FPS %.1f  frame %.2f ms (avg %.2f ms)",
                    static_cast<double>(ImGui::GetIO().Framerate), frameMs,
                    frameMsSmoothed);
                ImGui::Text("Draw cmds %d  vertices %d  indices %d",
                    lastDrawCmds, lastVertices, lastIndices);
                ImGui::Text("Textures loaded %zu", assets.textureCount());
            }
            ImGui::End();
        }

        ImGui::Render();
        if (const ImDrawData* drawData = ImGui::GetDrawData()) {
            lastDrawCmds = 0;
            for (const ImDrawList* cmdList : drawData->CmdLists)
                lastDrawCmds += static_cast<int>(cmdList->CmdBuffer.size());
            lastVertices = drawData->TotalVtxCount;
            lastIndices = drawData->TotalIdxCount;
        }
        SDL_SetRenderDrawColor(renderer, 15, 15, 20, 255);
        SDL_RenderClear(renderer);
        ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), renderer);
        if (smokeMode && smokeFrames == 11) {
            if (SDL_Surface* shot = SDL_RenderReadPixels(renderer, nullptr)) {
                char path[160];
                std::snprintf(path, sizeof(path), "build/smoke_%02d_screen%d_scale%d.png",
                    smokeStage, static_cast<int>(screen), uiState.textScaleIndex);
                IMG_SavePNG(shot, path);
                SDL_DestroySurface(shot);
            }
        }
        SDL_RenderPresent(renderer);
    }

    assets.shutdown();
    ImGui_ImplSDLRenderer3_Shutdown();
    ImGui_ImplSDL3_Shutdown();
    ImGui::DestroyContext();
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return true;
}

} // namespace terra::render
