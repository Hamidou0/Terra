#pragma once

#include "app/GameSession.h"
#include "registry/GameDataRegistry.h"
#include "registry/ItemRegistry.h"

namespace terra::render {

class ImGuiSDLApp {
public:
    bool run(const registry::GameDataRegistry& data, const registry::ItemRegistry& items,
             const config::BalanceConfig& balance);
};

} // namespace terra::render
