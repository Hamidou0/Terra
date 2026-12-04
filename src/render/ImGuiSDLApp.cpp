#include "ImGuiSDLApp.h"

#include "ui/CharacterCreationScreen.h"
#include "ui/CharacterSheetScreen.h"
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

namespace terra::render {

bool ImGuiSDLApp::run(const registry::GameDataRegistry& data, const registry::ItemRegistry& items,
                      const config::BalanceConfig& balance) {
    if (!SDL_Init(SDL_INIT_VIDEO)) return false;
    SDL_Window* window = nullptr;
    SDL_Renderer* renderer = nullptr;
    if (!SDL_CreateWindowAndRenderer("Terra — Xianxia RPG", 1280, 800, SDL_WINDOW_RESIZABLE, &window, &renderer)) {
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
    app::AppScreen screen = app::AppScreen::MainMenu;
    ui::MainMenuScreen mainMenu;
    ui::CharacterCreationScreen characterCreation;
    ui::CharacterSheetScreen characterSheet;
    ui::InventoryScreen inventory;
    ui::CultivationScreen cultivation;
    ui::SparringScreen sparring;
    ui::WorldScreen world;
    ui::DebugCombatScreen debugCombat;

    bool running = true;
    while (running) {
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            ImGui_ImplSDL3_ProcessEvent(&event);
            if (event.type == SDL_EVENT_QUIT) running = false;
        }
        ImGui_ImplSDLRenderer3_NewFrame();
        ImGui_ImplSDL3_NewFrame();
        ImGui::NewFrame();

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
