#include "ImGuiSDLApp.h"

#include <SDL3/SDL.h>
#include <imgui_impl_sdl3.h>
#include <imgui_impl_sdlrenderer3.h>
#include <imgui.h>

namespace terra::render {

bool ImGuiSDLApp::run(const registry::GameDataRegistry& data, const registry::ItemRegistry& items) {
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
    ImGui::GetStyle().Colors[ImGuiCol_WindowBg] = ImVec4(0.055F, 0.055F, 0.075F, 1.0F);
    ImGui::GetStyle().Colors[ImGuiCol_Border] = ImVec4(0.18F, 0.44F, 0.34F, 1.0F);
    ImGui::GetStyle().Colors[ImGuiCol_TitleBgActive] = ImVec4(0.42F, 0.30F, 0.12F, 1.0F);
    ImGui_ImplSDL3_InitForSDLRenderer(window, renderer);
    ImGui_ImplSDLRenderer3_Init(renderer);

    terra::ui::CharacterCreationScreen screen;
    terra::core::Character character;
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
        screen.draw(data, character, items);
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
