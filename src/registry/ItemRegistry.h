#pragma once

#include "core/Inventory.h"

#include <string>
#include <unordered_map>

namespace terra::registry {

class ItemRegistry {
public:
    // Loads a single authored items file (legacy entry point).
    bool load(const std::string& path, std::string& error);
    // Loads every authored *.json file in a directory (sorted), then expands
    // item_templates.json deterministically. Authored ids always win.
    bool loadCatalog(const std::string& itemsDirectory, const std::string& templatesPath,
                     std::string& error);
    const std::unordered_map<std::string, terra::core::ItemDefinition>& items() const { return items_; }
    // Runtime insertion/override used by tools and tests (e.g. crafted or
    // synthetic catalog entries); classification is cache-free per definition.
    void addItem(const terra::core::ItemDefinition& item) { items_[item.id] = item; }
    int catalogVersion() const { return catalogVersion_; }
private:
    std::unordered_map<std::string, terra::core::ItemDefinition> items_;
    int catalogVersion_{1};
};

} // namespace terra::registry
