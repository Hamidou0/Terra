#include "registry/GameDataRegistry.h"
#include "render/ImGuiSDLApp.h"
#include "registry/ItemRegistry.h"

#include <SDL3/SDL.h>
#include <iostream>

int main() {
    terra::registry::GameDataRegistry data;
    std::string error;
    if (!data.load(TERRA_DATA_DIR, error)) {
        std::cerr << "Game data validation failed: " << error << '\n';
        return 1;
    }

    terra::registry::ItemRegistry items;
    if (!items.load(std::string(TERRA_DATA_DIR) + "/items.json", error)) {
        std::cerr << "Item data validation failed: " << error << '\n';
        return 1;
    }

    terra::render::ImGuiSDLApp app;
    if (!app.run(data, items)) {
        std::cerr << "Unable to initialize SDL3/ImGui: " << SDL_GetError() << '\n';
        return 1;
    }
    return 0;
}
