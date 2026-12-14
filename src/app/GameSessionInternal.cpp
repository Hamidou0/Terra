#include "app/GameSessionInternal.h"

#include <algorithm>

namespace terra::app {

std::string defaultSavePath() {
#ifdef TERRA_SAVE_DIR
    return std::string(TERRA_SAVE_DIR) + "/slot1.json";
#else
    return "saves/slot1.json";
#endif
}

std::string formatDurationMinutes(int minutes) {
    if (minutes < 60) return std::to_string(minutes) + "m";
    const int hours = minutes / 60;
    const int rest = minutes % 60;
    return rest == 0 ? std::to_string(hours) + "h"
        : std::to_string(hours) + "h " + std::to_string(rest) + "m";
}

std::string realmIdForTier(const registry::GameDataRegistry& data, int tier) {
    if (data.realms().empty()) return "mortal_body_tempering";
    const int index = std::clamp(tier, 0, static_cast<int>(data.realms().size()) - 1);
    return data.realms()[static_cast<std::size_t>(index)].id;
}

} // namespace terra::app
