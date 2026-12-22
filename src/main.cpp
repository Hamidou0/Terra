#include "config/BalanceConfig.h"
#include "registry/GameDataRegistry.h"
#include "registry/ItemRegistry.h"
#include "render/ImGuiSDLApp.h"

#include <SDL3/SDL.h>
#include <iostream>
#include <string>

int main() {
    terra::registry::GameDataRegistry data;
    std::string error;
    if (!data.load(TERRA_DATA_DIR, error)) {
        std::cerr << "Game data validation failed: " << error << '\n';
        return 1;
    }

    terra::registry::ItemRegistry items;
    if (!items.loadCatalog(std::string(TERRA_DATA_DIR) + "/items",
            std::string(TERRA_DATA_DIR) + "/item_templates.json", error)) {
        std::cerr << "Item data validation failed: " << error << '\n';
        return 1;
    }

    terra::config::BalanceConfig balance;
    if (!balance.load(std::string(TERRA_DATA_DIR) + "/balance.json", error)) {
        std::cerr << "Balance config validation failed: " << error << '\n';
        return 1;
    }

    if (!data.validateItemReferences(items, error, &balance)) {
        std::cerr << "Cross-registry validation failed: " << error << '\n';
        return 1;
    }

    terra::render::ImGuiSDLApp app;
    if (!app.run(data, items, balance)) {
        std::cerr << "Unable to initialize SDL3/ImGui: " << SDL_GetError() << '\n';
        return 1;
    }
    return 0;
}
