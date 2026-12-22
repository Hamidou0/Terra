#include "FireSystem.h"

#include <algorithm>
#include <cmath>

namespace terra::systems {
namespace {

void applyOutcome(core::FireBatchState& batch, const FireOutcome& outcome) {
    batch.resolved = true;
    batch.resultItemId = outcome.resultItemId;
    batch.resultQuantity = outcome.quantity;
}

} // namespace

double FireSystem::worldMinutes(long long day, double hoursIntoDay) {
    return static_cast<double>(day) * 1440.0 + hoursIntoDay * 60.0;
}

std::string FireSystem::scrapItemId(const core::ItemDefinition& item) {
    if (item.fireMaterial == "metallic")
        return item.qiInfused ? "qi_metallic_scraps" : "metallic_scraps";
    return item.qiInfused ? "qi_organic_scraps" : "organic_scraps";
}

FireOutcome FireSystem::classify(const core::ItemDefinition& item, int quantity,
                                 double elapsedMinutes) {
    FireOutcome outcome;
    const int safeQuantity = std::max(0, quantity);
    if (elapsedMinutes + 1.0e-9 < static_cast<double>(item.fireLowerMinutes)) {
        outcome.resultItemId = item.id;
        outcome.quantity = safeQuantity;
        outcome.underdone = true;
        return outcome;
    }
    if (elapsedMinutes <= static_cast<double>(item.fireUpperMinutes) + 1.0e-9) {
        outcome.resultItemId = item.fireResultItemId.empty()
            ? item.id : item.fireResultItemId;
        outcome.quantity = safeQuantity;
        outcome.transformed = !outcome.resultItemId.empty() &&
            outcome.resultItemId != item.id;
        return outcome;
    }
    outcome.resultItemId = scrapItemId(item);
    outcome.quantity = safeQuantity;
    outcome.destroyed = true;
    return outcome;
}

int FireSystem::resolveDue(
        core::FireState& fire, double nowMinutes,
        const std::unordered_map<std::string, core::ItemDefinition>& items) {
    int resolved = 0;
    for (auto& batch : fire.batches) {
        if (batch.resolved) continue;
        if (nowMinutes + 1.0e-9 < batch.placedAtMinutes + batch.durationMinutes)
            continue;
        const auto item = items.find(batch.itemId);
        if (item == items.end()) continue;
        // The scheduled duration is what the player chose; a late world tick
        // must not turn a safe batch into ash.
        applyOutcome(batch, classify(item->second, batch.quantity,
                                     batch.durationMinutes));
        ++resolved;
    }
    return resolved;
}

bool FireSystem::resolveEarly(
        core::FireState& fire, const std::string& batchId, double nowMinutes,
        const std::unordered_map<std::string, core::ItemDefinition>& items) {
    for (auto& batch : fire.batches) {
        if (batch.id != batchId) continue;
        if (batch.resolved) return false;
        const auto item = items.find(batch.itemId);
        if (item == items.end()) return false;
        const double elapsed = std::max(0.0, nowMinutes - batch.placedAtMinutes);
        applyOutcome(batch, classify(item->second, batch.quantity, elapsed));
        return true;
    }
    return false;
}

std::string FireSystem::fireIdForCamp(const std::string& areaId, int x, int y) {
    return "camp:" + areaId + ":" + std::to_string(x) + ":" + std::to_string(y);
}

std::string FireSystem::fireIdForHearth(const std::string& townId,
                                        const std::string& buildingId) {
    return "hearth:" + townId + ":" + buildingId;
}

} // namespace terra::systems
