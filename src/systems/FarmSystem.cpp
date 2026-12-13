#include "FarmSystem.h"

#include "systems/LootEngine.h"

#include <algorithm>
#include <cmath>
#include <random>
#include <set>

namespace terra::systems {

namespace {

double clamp01(double value) { return std::clamp(value, 0.0, 1.0); }

int seasonForDay(long long day) {
    const long long dayOfYear = ((day % 360) + 360) % 360;
    return static_cast<int>(dayOfYear / 90);
}

double hash01(const std::string& key, long long day, unsigned salt) {
    std::mt19937_64 rng(LootEngine::seedFor(key, day, salt));
    return std::uniform_real_distribution<double>(0.0, 1.0)(rng);
}

const char* actionName(core::FarmActionType action) {
    switch (action) {
    case core::FarmActionType::Plow: return "Plow";
    case core::FarmActionType::Plant: return "Plant";
    case core::FarmActionType::Water: return "Water";
    case core::FarmActionType::Fertilize: return "Fertilize";
    case core::FarmActionType::Tend: return "Tend";
    case core::FarmActionType::Harvest: return "Harvest";
    case core::FarmActionType::Clear: return "Clear";
    default: return "Work";
    }
}

} // namespace

FarmSystem::FarmSystem(const registry::GameDataRegistry& data,
                       const registry::ItemRegistry& items,
                       const config::BalanceConfig& balance)
    : data_(data), items_(items), balance_(balance) {}

core::FarmState FarmSystem::makeFarm(const std::string& buildingId,
                                     const std::string& townId,
                                     int width, int height, double ambientQi) const {
    core::FarmState farm;
    farm.townId = townId;
    farm.width = std::clamp(width, 1, 16);
    farm.height = std::clamp(height, 1, 16);
    farm.cells.resize(static_cast<std::size_t>(farm.width) *
        static_cast<std::size_t>(farm.height));
    const double base = balance_.farm.baseFertility +
        std::max(0.0, ambientQi) * balance_.farm.fertilityPerAmbient;
    for (int y = 0; y < farm.height; ++y) {
        for (int x = 0; x < farm.width; ++x) {
            const std::size_t index = static_cast<std::size_t>(y) *
                static_cast<std::size_t>(farm.width) + static_cast<std::size_t>(x);
            const double jitter = (hash01("farmsoil|" + buildingId + "|" +
                std::to_string(index), 0, 31) - 0.5) * 2.0 *
                balance_.farm.fertilityJitter;
            farm.cells[index].fertility = std::clamp(base + jitter, 20.0, 90.0);
            farm.cells[index].moisture = 50.0;
            farm.cells[index].stage = core::FarmStage::Untilled;
        }
    }
    return farm;
}

void FarmSystem::advanceDay(core::FarmState& farm, const std::string& buildingId,
                            long long day, const std::string& weather) const {
    const int season = seasonForDay(day);
    for (int y = 0; y < farm.height; ++y) {
        for (int x = 0; x < farm.width; ++x) {
            const std::size_t index = static_cast<std::size_t>(y) *
                static_cast<std::size_t>(farm.width) + static_cast<std::size_t>(x);
            if (index >= farm.cells.size()) continue;
            core::FarmCellState& cell = farm.cells[index];

            double dry = balance_.farm.moistureDryPerDay;
            if (weather == "rain" || weather == "snow") dry *= 0.5;
            if (weather == "storm") dry = 0.0;
            cell.moisture = std::max(0.0, cell.moisture - dry);
            if (weather == "rain")
                cell.moisture += balance_.farm.rainMoisture;
            else if (weather == "storm")
                cell.moisture += balance_.farm.stormMoisture;
            else if (weather == "snow")
                cell.moisture += balance_.farm.snowMoisture;
            cell.moisture = std::clamp(cell.moisture, 0.0, 100.0);

            double weedGain = balance_.farm.weedGrowthPerDay;
            if (cell.moisture > 50.0) weedGain += balance_.farm.weedWetBonus;
            if (weather == "storm") weedGain += balance_.farm.weedStormBonus;
            if (cell.cropItemId.empty()) weedGain *= 0.5;
            cell.weeds = std::clamp(cell.weeds + weedGain, 0.0, 100.0);

            const registry::FarmCropDefinition* crop = cropFor(cell);
            if (crop == nullptr || cell.stage == core::FarmStage::Dead ||
                cell.stage == core::FarmStage::Ready ||
                cell.stage == core::FarmStage::Stubble) {
                continue;
            }

            const double pestChance = std::clamp(
                balance_.farm.pestBaseChance *
                    ((season == 1 || cell.moisture > 60.0)
                            ? balance_.farm.pestWarmWetMultiplier : 1.0),
                0.0, 1.0);
            if (hash01("farmpest|" + buildingId + "|" + std::to_string(index),
                    day, 23) < pestChance) {
                cell.pests = std::clamp(cell.pests + 15.0 +
                    hash01("farmpestamount|" + buildingId + "|" +
                        std::to_string(index), day, 29) * 10.0, 0.0, 100.0);
            }

            cell.growth = clamp01(cell.growth +
                growthPerDay(cell, *crop, season, weather));
            cell.fertility = std::clamp(cell.fertility -
                balance_.farm.fertilityConsumptionPerDay, 0.0, 100.0);

            if (cell.moisture <= balance_.farm.wiltingMoisture)
                ++cell.neglectDays;
            else
                cell.neglectDays = 0;
            if (cell.neglectDays >= balance_.farm.neglectDaysToDeath) {
                cell.stage = core::FarmStage::Dead;
                continue;
            }
            cell.stage = stageForGrowth(cell.growth);
        }
    }
}

double FarmSystem::growthPerDay(const core::FarmCellState& cell,
                                const registry::FarmCropDefinition& crop,
                                int season, const std::string& weather) const {
    if (cell.cropItemId.empty() || cell.growth >= 1.0 ||
        cell.stage == core::FarmStage::Dead)
        return 0.0;
    const double waterFactor = cell.moisture < balance_.farm.moistureGrowthThreshold
        ? balance_.farm.dryGrowthMultiplier : 1.0;
    const double fertFactor = 0.5 + cell.fertility / 200.0;
    const double weedFactor = std::clamp(1.0 - cell.weeds / 200.0, 0.5, 1.0);
    const double pestFactor = std::clamp(
        1.0 - cell.pests / (100.0 * std::max(0.1, balance_.farm.pestGrowthPenalty)),
        0.33, 1.0);
    const int seasonIndex = std::clamp(season, 0, 3);
    const double seasonFactor = crop.seasonGrowth[static_cast<std::size_t>(seasonIndex)];
    const double weatherFactor = weather == "snow" ? 0.5 : 1.0;
    return (1.0 / std::max(0.01, crop.baseGrowDays)) * waterFactor * fertFactor *
        weedFactor * pestFactor * seasonFactor * weatherFactor;
}

double FarmSystem::estimatedDaysRemaining(const core::FarmCellState& cell,
                                          const registry::FarmCropDefinition& crop,
                                          int season,
                                          const std::string& weather) const {
    if (cell.stage == core::FarmStage::Ready) return 0.0;
    const double daily = growthPerDay(cell, crop, season, weather);
    if (daily <= 1.0e-9) return -1.0;
    return std::max(0.0, (1.0 - cell.growth) / daily);
}

double FarmSystem::projectedYield(const core::FarmCellState& cell,
                                  const registry::FarmCropDefinition& crop) const {
    const double fertFactor = 0.5 + std::clamp(cell.fertility / 200.0, 0.0, 0.5);
    const double moistFactor = 0.75 + std::clamp(cell.moisture / 400.0, 0.0, 0.25);
    const double weedPenalty = std::clamp(1.0 - cell.weeds / 200.0, 0.5, 1.0);
    const double pestPenalty = std::clamp(
        1.0 - cell.pests / (100.0 * std::max(0.1, balance_.farm.pestGrowthPenalty)),
        0.33, 1.0);
    const double tendBonus = std::min(balance_.farm.yieldTendCap,
        cell.tendCount * balance_.farm.yieldTendBonus);
    return std::max(1.0, std::floor(crop.baseYield * fertFactor * moistFactor *
        weedPenalty * pestPenalty * (1.0 + tendBonus)));
}

core::FarmStage FarmSystem::stageForGrowth(double growth) {
    if (growth >= 1.0) return core::FarmStage::Ready;
    if (growth >= 0.75) return core::FarmStage::Ripening;
    if (growth >= 0.30) return core::FarmStage::Growing;
    if (growth >= 0.10) return core::FarmStage::Sprout;
    return core::FarmStage::Seeded;
}

const char* FarmSystem::stageName(core::FarmStage stage) {
    switch (stage) {
    case core::FarmStage::Untilled: return "untilled";
    case core::FarmStage::Tilled: return "tilled";
    case core::FarmStage::Seeded: return "seeded";
    case core::FarmStage::Sprout: return "sprout";
    case core::FarmStage::Growing: return "growing";
    case core::FarmStage::Ripening: return "ripening";
    case core::FarmStage::Ready: return "ready";
    case core::FarmStage::Stubble: return "stubble";
    case core::FarmStage::Dead: return "dead";
    }
    return "untilled";
}

core::FarmStage FarmSystem::stageFromName(const std::string& name) {
    if (name == "tilled") return core::FarmStage::Tilled;
    if (name == "seeded") return core::FarmStage::Seeded;
    if (name == "sprout") return core::FarmStage::Sprout;
    if (name == "growing") return core::FarmStage::Growing;
    if (name == "ripening") return core::FarmStage::Ripening;
    if (name == "ready") return core::FarmStage::Ready;
    if (name == "stubble") return core::FarmStage::Stubble;
    if (name == "dead") return core::FarmStage::Dead;
    return core::FarmStage::Untilled;
}

const registry::FarmCropDefinition* FarmSystem::cropFor(
    const core::FarmCellState& cell) const {
    return cell.cropItemId.empty() ? nullptr : data_.farmCrop(cell.cropItemId);
}

int FarmSystem::itemCount(const core::Character& character,
                          const std::string& itemId) const {
    int count = 0;
    for (const auto& stack : character.inventory.stacks)
        if (stack.itemId == itemId) count += stack.quantity;
    return count;
}

double FarmSystem::fertilizerValue(const std::string& itemId) const {
    const auto found = items_.items().find(itemId);
    if (found == items_.items().end()) return 0.0;
    const auto stat = found->second.stats.find("fertility");
    return stat == found->second.stats.end() ? 0.0 : std::max(0.0, stat->second);
}

double FarmSystem::bestFarmingPower(const core::Character& character) const {
    double best = 0.0;
    for (const auto& stack : character.inventory.stacks) {
        const auto found = items_.items().find(stack.itemId);
        if (found == items_.items().end()) continue;
        if (found->second.toolCategory != "farming" &&
            !found->second.stats.contains("farming"))
            continue;
        const auto stat = found->second.stats.find("farming");
        const double power = stat == found->second.stats.end()
            ? found->second.toolPower : stat->second;
        best = std::max(best, power);
    }
    return best;
}

bool FarmSystem::cellValid(const core::FarmCellState& cell,
                           core::FarmActionType action,
                           const core::Character& character,
                           const std::string& targetItemId,
                           long long day, double ambientQi,
                           std::string* reason) const {
    const auto fail = [reason](const std::string& text) {
        if (reason != nullptr) *reason = text;
        return false;
    };
    const bool hasCrop = !cell.cropItemId.empty();
    switch (action) {
    case core::FarmActionType::Plow:
        if (cell.stage != core::FarmStage::Untilled &&
            cell.stage != core::FarmStage::Stubble)
            return fail("Only untilled or stubble beds can be plowed.");
        if (cell.weeds >= balance_.farm.heavyWeedThreshold)
            return fail("Heavy weeds must be cleared before plowing.");
        if (bestFarmingPower(character) <= 0.0)
            return fail("You need a farming hoe in your pack.");
        return true;
    case core::FarmActionType::Plant: {
        if (cell.stage != core::FarmStage::Tilled || hasCrop)
            return fail("Seeds need a tilled, empty bed.");
        const auto* crop = data_.farmCrop(targetItemId);
        if (crop == nullptr) return fail("That crop cannot be planted.");
        if (ambientQi < crop->minAmbientQi)
            return fail("The ambient Qi here is too thin for that crop.");
        if (itemCount(character, crop->seedItemId) <= 0)
            return fail("You have no " + crop->seedItemId + ".");
        return true;
    }
    case core::FarmActionType::Water:
        if (cell.stage == core::FarmStage::Untilled ||
            cell.stage == core::FarmStage::Stubble ||
            cell.stage == core::FarmStage::Dead)
            return fail("There is nothing here to water.");
        return true;
    case core::FarmActionType::Fertilize:
        if (cell.stage == core::FarmStage::Untilled ||
            cell.stage == core::FarmStage::Stubble ||
            cell.stage == core::FarmStage::Dead)
            return fail("There is nothing here to fertilize.");
        if (fertilizerValue(targetItemId) <= 0.0)
            return fail("That is not a fertilizer.");
        if (itemCount(character, targetItemId) <= 0)
            return fail("You have no fertilizer.");
        return true;
    case core::FarmActionType::Tend:
        if (!hasCrop || cell.stage == core::FarmStage::Ready ||
            cell.stage == core::FarmStage::Stubble ||
            cell.stage == core::FarmStage::Dead)
            return fail("Only a growing crop can be tended.");
        if (cell.lastTendedDay >= day)
            return fail("This bed was tended today already.");
        return true;
    case core::FarmActionType::Harvest:
        if (cell.stage != core::FarmStage::Ready)
            return fail("This crop is not ready.");
        return true;
    case core::FarmActionType::Clear:
        if (cell.stage != core::FarmStage::Stubble &&
            cell.stage != core::FarmStage::Dead &&
            !(cell.cropItemId.empty() &&
              cell.weeds >= balance_.farm.heavyWeedThreshold))
            return fail("There is nothing here to clear.");
        return true;
    default:
        return fail("Choose a farm action.");
    }
}

FarmActionPreview FarmSystem::preview(const core::FarmState& farm,
                                      const std::string&,
                                      const core::Character& character,
                                      core::FarmActionType action,
                                      const std::vector<int>& cells,
                                      const std::string& targetItemId,
                                      long long day, double ambientQi,
                                      double laborSpeed) const {
    FarmActionPreview result;
    if (action == core::FarmActionType::None) {
        result.error = "Choose a farm action.";
        return result;
    }
    std::set<int> unique;
    for (int index : cells)
        if (index >= 0 && static_cast<std::size_t>(index) < farm.cells.size())
            unique.insert(index);
    if (unique.empty()) {
        result.error = "Select at least one bed.";
        return result;
    }
    std::string firstReason;
    for (int index : unique) {
        std::string reason;
        if (cellValid(farm.cells[static_cast<std::size_t>(index)], action,
                character, targetItemId, day, ambientQi, &reason))
            result.validCells.push_back(index);
        else if (firstReason.empty())
            firstReason = reason;
    }
    result.skipped = static_cast<int>(unique.size()) - static_cast<int>(
        result.validCells.size());
    if (result.validCells.empty()) {
        result.error = firstReason.empty() ? "No selected bed is valid." : firstReason;
        return result;
    }
    result.seedCost = action == core::FarmActionType::Plant
        ? static_cast<int>(result.validCells.size()) : 0;
    result.fertilizerCost = action == core::FarmActionType::Fertilize
        ? static_cast<int>(result.validCells.size()) : 0;
    if (result.seedCost > 0) {
        const auto* crop = data_.farmCrop(targetItemId);
        if (crop == nullptr) {
            result.error = "That crop cannot be planted.";
            return result;
        }
        const int owned = itemCount(character, crop->seedItemId);
        if (owned < result.seedCost) {
            result.error = "Need " + std::to_string(result.seedCost) + " " +
                crop->seedItemId + "; you have " + std::to_string(owned) + ".";
            return result;
        }
    }
    if (result.fertilizerCost > 0) {
        const int owned = itemCount(character, targetItemId);
        if (owned < result.fertilizerCost) {
            result.error = "Need " + std::to_string(result.fertilizerCost) +
                " fertilizer; you have " + std::to_string(owned) + ".";
            return result;
        }
    }
    double baseHours = balance_.farm.clearHours;
    switch (action) {
    case core::FarmActionType::Plow: {
        const double power = bestFarmingPower(character);
        const double speed = 1.0 + power * balance_.farm.hoeSpeedBonusPerPower;
        baseHours = balance_.farm.plowHours / std::max(0.1, speed);
        break;
    }
    case core::FarmActionType::Plant: baseHours = balance_.farm.plantHours; break;
    case core::FarmActionType::Water: baseHours = balance_.farm.waterHours; break;
    case core::FarmActionType::Fertilize: baseHours = balance_.farm.fertilizeHours; break;
    case core::FarmActionType::Tend: baseHours = balance_.farm.tendHours; break;
    case core::FarmActionType::Harvest: baseHours = balance_.farm.harvestHours; break;
    case core::FarmActionType::Clear: baseHours = balance_.farm.clearHours; break;
    default: break;
    }
    const double count = static_cast<double>(result.validCells.size());
    result.hours = std::max(balance_.farm.minimumActionHours,
        baseHours * count / std::max(0.01, laborSpeed));
    result.perBedSpeed = laborSpeed / std::max(1.0, count);
    result.valid = true;
    return result;
}

FarmActionResult FarmSystem::apply(core::FarmState& farm,
                                   const std::string& buildingId,
                                   core::Character& character,
                                   core::FarmActionType action,
                                   const std::vector<int>& cells,
                                   const std::string& targetItemId,
                                   long long day, double ambientQi,
                                   double laborSpeed) const {
    FarmActionResult result;
    const FarmActionPreview plan = preview(farm, buildingId, character, action,
        cells, targetItemId, day, ambientQi, laborSpeed);
    if (!plan.valid) {
        result.message = plan.error;
        return result;
    }
    const auto* crop = action == core::FarmActionType::Plant
        ? data_.farmCrop(targetItemId) : nullptr;
    if (action == core::FarmActionType::Plant && crop == nullptr) {
        result.message = "That crop cannot be planted.";
        return result;
    }
    if (action == core::FarmActionType::Plant) {
        const auto seed = items_.items().find(crop->seedItemId);
        if (seed == items_.items().end()) {
            result.message = "That seed is unknown.";
            return result;
        }
    }
    const auto fertilizer = items_.items().find(targetItemId);
    if (action == core::FarmActionType::Fertilize &&
        (fertilizer == items_.items().end() || fertilizerValue(targetItemId) <= 0.0)) {
        result.message = "That is not a fertilizer.";
        return result;
    }

    int harvested = 0;
    int seedReturns = 0;
    for (int index : plan.validCells) {
        core::FarmCellState& cell = farm.cells[static_cast<std::size_t>(index)];
        switch (action) {
        case core::FarmActionType::Plow: {
            const double power = bestFarmingPower(character);
            cell.stage = core::FarmStage::Tilled;
            cell.weeds = 0.0;
            cell.pests = 0.0;
            cell.neglectDays = 0;
            cell.fertility = std::clamp(cell.fertility +
                power * balance_.farm.hoeFertilityBonusPerPower, 0.0, 100.0);
            break;
        }
        case core::FarmActionType::Plant: {
            const auto seed = items_.items().find(crop->seedItemId);
            if (seed == items_.items().end() ||
                !character.inventory.remove(crop->seedItemId, 1,
                    seed->second.weight)) {
                result.message = "You ran out of seeds.";
                return result;
            }
            cell.stage = core::FarmStage::Seeded;
            cell.cropItemId = crop->id;
            cell.seedItemId = crop->seedItemId;
            cell.plantedDay = day;
            cell.lastWateredDay = -1;
            cell.lastTendedDay = -1;
            cell.growth = 0.0;
            cell.tendCount = 0;
            cell.neglectDays = 0;
            break;
        }
        case core::FarmActionType::Water:
            cell.moisture = std::clamp(cell.moisture + 40.0, 0.0, 100.0);
            cell.lastWateredDay = day;
            break;
        case core::FarmActionType::Fertilize: {
            if (fertilizer == items_.items().end() ||
                !character.inventory.remove(targetItemId, 1,
                    fertilizer->second.weight)) {
                result.message = "You ran out of fertilizer.";
                return result;
            }
            cell.fertility = std::clamp(cell.fertility +
                fertilizerValue(targetItemId), 0.0,
                balance_.farm.fertilizerCap);
            break;
        }
        case core::FarmActionType::Tend:
            cell.weeds = std::max(0.0, cell.weeds -
                balance_.farm.tendWeedReduction);
            cell.pests = std::max(0.0, cell.pests -
                balance_.farm.tendPestReduction);
            ++cell.tendCount;
            cell.lastTendedDay = day;
            break;
        case core::FarmActionType::Harvest: {
            const auto* harvestCrop = cropFor(cell);
            if (harvestCrop == nullptr) break;
            const int yield = static_cast<int>(projectedYield(cell, *harvestCrop));
            const int returned = hash01("farmseed|" + buildingId + "|" +
                std::to_string(index), cell.plantedDay, 17) <
                std::clamp(harvestCrop->seedReturnChance +
                    std::min(5, cell.tendCount) *
                        balance_.farm.seedReturnChancePerTend +
                    cell.fertility / 100.0 *
                        balance_.farm.seedReturnChancePerFertility,
                    0.0, 0.8) ? 1 : 0;
            if (yield > 0)
                result.loot.push_back({harvestCrop->id, yield});
            if (returned > 0)
                result.loot.push_back({harvestCrop->seedItemId, returned});
            harvested += yield;
            seedReturns += returned;
            cell.stage = core::FarmStage::Stubble;
            cell.seedItemId.clear();
            cell.growth = 0.0;
            cell.tendCount = 0;
            cell.pests = 0.0;
            cell.weeds = std::clamp(cell.weeds + 5.0, 0.0, 100.0);
            cell.fertility = std::clamp(cell.fertility -
                harvestCrop->harvestFertilityCost, 0.0, 100.0);
            break;
        }
        case core::FarmActionType::Clear: {
            const double fertility = cell.fertility;
            const double moisture = cell.moisture;
            cell = core::FarmCellState{};
            cell.fertility = std::clamp(fertility, 0.0, 100.0);
            cell.moisture = std::clamp(moisture, 0.0, 100.0);
            break;
        }
        default:
            break;
        }
    }
    result.affected = static_cast<int>(plan.validCells.size());
    result.skipped = plan.skipped;
    result.success = true;
    std::string message = std::string(actionName(action)) + " " +
        std::to_string(result.affected) + " bed" +
        (result.affected == 1 ? "" : "s") + ".";
    if (action == core::FarmActionType::Harvest) {
        message += " Harvested " + std::to_string(harvested) + " crop";
        if (seedReturns > 0)
            message += ", " + std::to_string(seedReturns) + " seed";
        message += ".";
    }
    if (result.skipped > 0)
        message += " " + std::to_string(result.skipped) + " skipped.";
    result.message = message;
    return result;
}

} // namespace terra::systems
