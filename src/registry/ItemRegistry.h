#pragma once

#include "core/Inventory.h"

#include <string>
#include <unordered_map>

namespace terra::registry {

class ItemRegistry {
public:
    bool load(const std::string& path, std::string& error);
    const std::unordered_map<std::string, terra::core::ItemDefinition>& items() const { return items_; }
private:
    std::unordered_map<std::string, terra::core::ItemDefinition> items_;
};

} // namespace terra::registry
