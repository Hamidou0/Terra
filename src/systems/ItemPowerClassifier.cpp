#include "ItemPowerClassifier.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <sstream>

namespace terra::systems {
namespace {

double tierItemPower(const registry::GameDataRegistry& data, int tier) {
    const double value = data.crafting().itemPower(tier);
    return std::isfinite(value) && value > 0.0 ? value : 1.0;
}

double tierPricePower(const registry::GameDataRegistry& data, int tier) {
    const double value = data.crafting().pricePower(tier);
    return std::isfinite(value) && value > 0.0 ? value : 1.0;
}

double tierExpectedAttribute(const registry::GameDataRegistry& data, int tier) {
    if (const auto* def = data.crafting().materialTier(tier)) {
        if (std::isfinite(def->expectedAttribute) && def->expectedAttribute > 0.0)
            return def->expectedAttribute;
    }
    return 5.0;
}

double extendBaseline(const registry::GameDataRegistry& data,
                      const std::vector<double>& values, int tier) {
    if (values.empty()) return 1.0;
    const int clamped = std::max(0, tier);
    if (clamped < static_cast<int>(values.size()))
        return std::max(1.0e-9, values[static_cast<std::size_t>(clamped)]);
    if (values.size() == 1) return std::max(1.0e-9, values.front());
    const int lastTier = static_cast<int>(values.size()) - 1;
    const double last = std::max(1.0e-9, values.back());
    const double ratio = tierItemPower(data, clamped) / tierItemPower(data, lastTier);
    return std::max(1.0e-9, last * (std::isfinite(ratio) && ratio > 0.0 ? ratio : 1.0));
}

double requirementsFactor(const std::unordered_map<std::string, double>& requirements,
                          double expectedAttribute) {
    double factor = 1.0;
    for (const auto& [attributeId, required] : requirements) {
        (void)attributeId;
        if (!(required > expectedAttribute)) continue;
        factor *= std::pow(std::max(1.0e-6, expectedAttribute) / required, 0.5);
    }
    return std::clamp(factor, 0.25, 1.0);
}

std::string classPrefix(const std::string& value) {
    const auto pos = value.find(':');
    return pos == std::string::npos ? value : value.substr(0, pos);
}

std::string itemCategoryClass(const core::ItemDefinition& item) {
    if (item.category == "pill") return "consumable:pill";
    if (item.category == "food") return "food";
    if (item.category == "ingredient") return "ingredient";
    if (item.category == "material") return "material";
    if (item.category == "rune") return "rune";
    if (item.category == "treasure") return "treasure";
    if (item.category == "currency") return "currency";
    if (item.category == "mount") return "mount";
    if (item.category == "manual" || item.category == "training_manual" ||
        item.category == "material_codex" || item.category == "combat_skill")
        return "manual";
    if (!item.category.empty()) return item.category;
    return "misc";
}

double pillBenefit(const core::ItemDefinition& item) {
    double benefit = 0.0;
    auto stat = [&item](const char* key) {
        const auto found = item.stats.find(key);
        return found == item.stats.end() ? 0.0 : std::max(0.0, found->second);
    };
    benefit += stat("healing");
    benefit += stat("qiRestore");
    benefit += stat("soulHealing") * 1.5;
    benefit += stat("insight") * 8.0;
    benefit += stat("detox") * 4.0;
    benefit += std::max(0.0, item.breakthroughDifficultyReduction) * 2.0;
    benefit += std::max(0.0, item.qiRecoveryPercent) * 3.0;
    if (!item.ailmentCureTag.empty()) benefit += 6.0;
    if (benefit <= 0.0 && !item.effectTags.empty()) {
        for (const auto& tag : item.effectTags) {
            if (tag == "healing") benefit += 10.0;
            else if (tag == "qiRecovery") benefit += 8.0;
            else benefit += 4.0;
        }
    }
    return benefit;
}

} // namespace

int powerBandRank(const std::string& band) {
    if (band == "bad") return 0;
    if (band == "common") return 1;
    if (band == "rare") return 2;
    if (band == "legendary") return 3;
    return -1;
}

const char* powerBandName(int rank) {
    switch (rank) {
    case 0: return "bad";
    case 1: return "common";
    case 2: return "rare";
    case 3: return "legendary";
    default: return "common";
    }
}

bool PowerInfo::isAtLeast(const std::string& band) const {
    const int have = powerBandRank(powerBand);
    const int need = powerBandRank(band);
    return need < 0 || (have >= 0 && have >= need);
}

ItemPowerClassifier::ItemPowerClassifier(const registry::GameDataRegistry& data,
                                         const registry::ItemRegistry& items)
    : data_(data), items_(items) {
    ensureBuilt();
}

void ItemPowerClassifier::ensureBuilt() const {
    if (built_) return;
    built_ = true;
    // Technique evaluation does not depend on item metadata except manuals.
    for (const auto& technique : data_.techniques())
        techniqueCache_[technique.id] = evaluateTechnique(technique);
    for (const auto& [id, item] : items_.items())
        itemCache_[id] = evaluateItem(item);
}

std::string ItemPowerClassifier::deriveItemClass(const core::ItemDefinition& item,
                                                 std::string& family) const {
    if (!item.powerClassOverride.empty()) {
        family = classPrefix(item.powerClassOverride);
        return item.powerClassOverride;
    }
    if (item.category == "weapon") {
        family = "weapon";
        const std::string style = item.combatStyleId.empty()
            ? (item.scalingAttribute.empty() ? std::string{"generic"} : item.scalingAttribute)
            : item.combatStyleId;
        return "weapon:" + style;
    }
    if (item.category == "armor") {
        family = "armor";
        std::string slot = item.equipmentSlots.empty() ? std::string{"body"}
                                                        : item.equipmentSlots.front();
        return "armor:" + slot;
    }
    if (item.category == "tool" || item.category == "cauldron") {
        family = "tool";
        if (item.category == "cauldron") return "tool:cauldron";
        if (!item.toolCategory.empty()) return "tool:" + item.toolCategory;
        return "tool:generic";
    }
    if (item.category == "manual" || item.category == "training_manual" ||
        item.category == "material_codex" || item.category == "combat_skill") {
        family = "manual";
        if (!item.grantedSkillId.empty()) {
            if (const auto* technique = data_.technique(item.grantedSkillId))
                return "manual:" + technique->role;
            return "manual:skill";
        }
        if (!item.grantedMethodId.empty()) return "manual:method";
        if (item.category == "material_codex") return "manual:codex";
        return "manual:generic";
    }
    family = classPrefix(itemCategoryClass(item));
    if (family == "consumable") family = "pill";
    return itemCategoryClass(item);
}

double ItemPowerClassifier::valueBaselineFor(const std::string& family,
                                             const std::string& powerClass) const {
    const auto& baselines = data_.powerScale().valueBaselines;
    if (auto found = baselines.find(powerClass); found != baselines.end()) return found->second;
    if (auto found = baselines.find(family); found != baselines.end()) return found->second;
    if (auto found = baselines.find("misc"); found != baselines.end()) return found->second;
    return 20.0;
}

double ItemPowerClassifier::baselineFor(const std::string& family, const std::string& powerClass,
                                        int tier, bool valueBased, bool& resolved) const {
    if (valueBased) {
        resolved = true;
        return valueBaselineFor(family, powerClass) * tierPricePower(data_, tier);
    }
    const auto& baselines = data_.powerScale().metricBaselines;
    if (auto found = baselines.find(powerClass); found != baselines.end()) {
        resolved = true;
        return extendBaseline(data_, found->second, tier);
    }
    if (auto found = baselines.find(family); found != baselines.end()) {
        resolved = true;
        return extendBaseline(data_, found->second, tier);
    }
    resolved = false;
    return valueBaselineFor(family, powerClass) * tierPricePower(data_, tier);
}

PowerInfo ItemPowerClassifier::finalize(PowerInfo info, const std::string& bandOverride) const {
    info.ratio = info.baseline > 0.0 ? info.metric / info.baseline : 1.0;
    if (!std::isfinite(info.ratio) || info.ratio <= 0.0) info.ratio = 1.0e-6;
    info.logRatio = std::log(info.ratio);
    const auto& thresholds = data_.powerScale().thresholds;
    if (info.logRatio < thresholds.badBelow) info.computedBand = "bad";
    else if (info.logRatio < thresholds.rareFrom) info.computedBand = "common";
    else if (info.logRatio < thresholds.legendaryFrom) info.computedBand = "rare";
    else info.computedBand = "legendary";
    info.powerBand = info.computedBand;
    if (powerBandRank(bandOverride) >= 0) {
        info.powerBand = bandOverride;
        info.overridden = true;
    }
    info.valid = true;
    return info;
}

PowerInfo ItemPowerClassifier::evaluateItem(const core::ItemDefinition& item) const {
    PowerInfo info;
    info.powerClass = deriveItemClass(item, info.powerFamily);
    info.realmTier = std::max(0, item.tier);
    const double expected = tierExpectedAttribute(data_, info.realmTier);
    const double reqFactor = requirementsFactor(item.attributeRequirements, expected);

    bool resolved = false;
    bool valueBased = false;
    double metric = 0.0;

    if (item.category == "weapon") {
        double damage = std::max(0.0, item.physicalDamage) +
            std::max(0.0, item.soulDamage) * 1.15;
        if (damage > 0.0) {
            double damageFactor = 1.0;
            if (!item.weaponProfileId.empty()) {
                if (const auto* profile = data_.weaponProfile(item.weaponProfileId))
                    damageFactor = std::max(1.0e-6, profile->damageFactor);
            }
            metric = (damage / damageFactor) * reqFactor;
        } else {
            valueBased = true;
        }
    } else if (item.category == "armor") {
        const double reduction = (std::max(0.0, item.physicalReductionPercent) +
            std::max(0.0, item.soulReductionPercent)) * 100.0 +
            std::max(0.0, item.absorptionCap) * 0.5;
        if (reduction > 0.0) {
            metric = reduction * reqFactor;
        } else {
            valueBased = true;
        }
    } else if (item.category == "tool" || item.category == "cauldron") {
        metric = std::max(0.0, item.toolPower > 0.0 ? item.toolPower : 1.0) * reqFactor;
    } else if (item.category == "pill" || item.category == "consumable") {
        const double benefit = pillBenefit(item);
        if (benefit > 0.0) metric = benefit * reqFactor;
        else valueBased = true;
    } else if (item.powerClassOverride.empty() &&
               (item.category == "manual" || item.category == "training_manual" ||
                item.category == "material_codex" || item.category == "combat_skill") &&
               !item.grantedSkillId.empty()) {
        const auto found = techniqueCache_.find(item.grantedSkillId);
        if (found != techniqueCache_.end()) {
            info.metric = found->second.metric;
            info.baseline = found->second.baseline;
            info.ratio = found->second.ratio;
            info.logRatio = found->second.logRatio;
            info.computedBand = found->second.computedBand;
            info.valueBased = found->second.valueBased;
            info.powerBand = found->second.computedBand;
            info.valid = true;
            if (powerBandRank(item.powerBandOverride) >= 0) {
                info.powerBand = item.powerBandOverride;
                info.overridden = true;
            }
            return info;
        }
        valueBased = true;
    } else {
        valueBased = true;
    }

    if (valueBased) {
        info.valueBased = true;
        metric = std::max(0.0, static_cast<double>(item.value));
        if (metric <= 0.0) {
            // Zero-value goods are still common tier-appropriate filler.
            metric = valueBaselineFor(info.powerFamily, info.powerClass) *
                tierPricePower(data_, info.realmTier) * 0.8;
        }
    }

    info.metric = metric;
    info.baseline = baselineFor(info.powerFamily, info.powerClass, info.realmTier,
                                valueBased, resolved);
    if (!resolved && !valueBased) {
        // No configured metric baseline: fall back to value-normalized power.
        info.valueBased = true;
        info.metric = std::max(1.0, static_cast<double>(item.value));
        info.baseline = valueBaselineFor(info.powerFamily, info.powerClass) *
            tierPricePower(data_, info.realmTier);
    }
    return finalize(std::move(info), item.powerBandOverride);
}

PowerInfo ItemPowerClassifier::evaluateTechnique(
        const registry::TechniqueDefinition& technique) const {
    PowerInfo info;
    info.powerClass = !technique.powerClassOverride.empty()
        ? technique.powerClassOverride
        : "technique:" + (technique.role.empty() ? std::string{"offense"} : technique.role);
    info.powerFamily = classPrefix(info.powerClass);
    info.realmTier = std::max(0, technique.tier);
    const double expected = tierExpectedAttribute(data_, info.realmTier);
    const double reqFactor = requirementsFactor(technique.requirements.attributes, expected);
    const double speed = std::max(0.05, technique.speed);
    const double speedFactor = 0.75 + 0.25 * speed;

    double metric = 0.0;
    if (technique.role == "offense") {
        metric = (std::max(0.0, technique.physicalDamage) +
                  std::max(0.0, technique.soulDamage) * 1.15) * speedFactor;
    } else if (technique.role == "defense") {
        metric = (std::max(0.0, technique.physicalDefense) +
                  std::max(0.0, technique.soulDefense) +
                  std::max(0.0, technique.physicalParry) +
                  std::max(0.0, technique.soulParry) +
                  std::max(0.0, technique.physicalEvade) +
                  std::max(0.0, technique.soulEvade)) * speedFactor;
    } else if (technique.role == "movement") {
        if (technique.powerMetricVersion >= 2) {
            const double travelGain =
                (1.0 / std::max(0.25, technique.travelSpeedFactor)) - 1.0;
            const double roundGain = std::max(0.0, technique.combatSpeedFactor - 1.0);
            metric = travelGain + 5.0 * roundGain;
        } else {
            const double factor = technique.travelSpeedFactor > 0.0
                ? technique.travelSpeedFactor : 1.0;
            metric = (1.0 / std::max(0.05, factor)) * speedFactor;
        }
    } else if (technique.role == "training") {
        for (const auto& [attributeId, rate] : technique.attributeXpPerHour) {
            (void)attributeId;
            if (rate > 0.0) metric += rate;
        }
    } else if (technique.role == "exploration") {
        metric = std::max(0.0, technique.scanPower) *
            std::max(1.0, technique.scanRadius) + std::max(0.0, technique.scanPower);
    }
    if (metric <= 0.0) metric = 1.0;
    info.metric = metric * reqFactor;
    bool resolved = false;
    std::string baselineClass = info.powerClass;
    if (technique.powerMetricVersion >= 2 &&
        (technique.role == "movement" || technique.role == "training"))
        baselineClass += ":v2";
    info.baseline = baselineFor(info.powerFamily, baselineClass, info.realmTier,
                                false, resolved);
    if (!resolved) info.baseline = 1.0;
    return finalize(std::move(info), technique.powerBandOverride);
}

const PowerInfo& ItemPowerClassifier::itemInfo(const core::ItemDefinition& item) const {
    if (const auto found = itemCache_.find(item.id); found != itemCache_.end())
        return found->second;
    // Crafted/generated instance with final stats: evaluate uncached and keep
    // it in a caller-visible slot only when the id is absent from the catalog.
    thread_local PowerInfo scratch;
    scratch = evaluateItem(item);
    return scratch;
}

const PowerInfo* ItemPowerClassifier::itemInfo(const std::string& itemId) const {
    const auto found = itemCache_.find(itemId);
    return found == itemCache_.end() ? nullptr : &found->second;
}

const PowerInfo* ItemPowerClassifier::techniqueInfo(const std::string& techniqueId) const {
    const auto found = techniqueCache_.find(techniqueId);
    return found == techniqueCache_.end() ? nullptr : &found->second;
}

std::string ItemPowerClassifier::auditReport() const {
    ensureBuilt();
    std::ostringstream out;
    const auto& thresholds = data_.powerScale().thresholds;
    out << "Item power thresholds (ln ratio): bad<" << thresholds.badBelow
        << " rare>=" << thresholds.rareFrom << " legendary>=" << thresholds.legendaryFrom
        << "\n";
    struct Bucket {
        int total{0};
        int bands[4]{0, 0, 0, 0};
        std::map<int, std::vector<std::string>> byBand;
    };
    std::map<std::pair<int, std::string>, Bucket> buckets;
    auto accumulate = [&buckets](const std::string& cls, const PowerInfo& info,
                                 const std::string& id) {
        auto& bucket = buckets[{info.realmTier, cls}];
        ++bucket.total;
        const int rank = std::clamp(powerBandRank(info.computedBand), 0, 3);
        ++bucket.bands[rank];
        bucket.byBand[rank].push_back(id);
    };
    for (const auto& [id, item] : items_.items()) {
        const auto found = itemCache_.find(id);
        if (found != itemCache_.end())
            accumulate(found->second.powerClass, found->second, id);
        (void)item;
    }
    for (const auto& [id, info] : techniqueCache_)
        accumulate(info.powerClass, info, id);
    for (const auto& [key, bucket] : buckets) {
        out << "[tier " << key.first << "] " << key.second << ": total=" << bucket.total
            << " bad=" << bucket.bands[0] << " common=" << bucket.bands[1]
            << " rare=" << bucket.bands[2] << " legendary=" << bucket.bands[3] << "\n";
        for (const auto& [rank, ids] : bucket.byBand) {
            if (rank == 1) continue; // common list is noisy; bands shown in summary
            out << "    " << powerBandName(rank) << ":";
            std::size_t shown = 0;
            for (const auto& id : ids) {
                if (shown >= 8) { out << " ..."; break; }
                out << " " << id;
                ++shown;
            }
            out << "\n";
        }
    }
    return out.str();
}

} // namespace terra::systems
