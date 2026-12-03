#pragma once

#include "registry/GameDataRegistry.h"
#include "ui/CharacterCreationScreen.h"

namespace terra::render {

class ImGuiSDLApp {
public:
    bool run(const registry::GameDataRegistry& data);
};

} // namespace terra::render
