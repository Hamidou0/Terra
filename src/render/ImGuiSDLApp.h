#pragma once

#include "registry/GameDataRegistry.h"
#include "ui/CharacterCreationScreen.h"
#include "registry/ItemRegistry.h"

namespace terra::render {

class ImGuiSDLApp {
public:
    bool run(const registry::GameDataRegistry& data, const registry::ItemRegistry& items);
};

} // namespace terra::render
