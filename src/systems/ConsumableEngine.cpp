#include "systems/ConsumableEngine.h"

#include "systems/AnatomyOutput.h"

#include <algorithm>
#include <cmath>
#include <sstream>

namespace terra::systems {
namespace {

std::string num(double value) {
    std::ostringstream out;
    out.setf(std::ios::fixed);
    out.precision(2);
    out << value;
    return out.str();
}

bool isPhysical(const std::string& id) {
    return id == "strength" || id == "dexterity" || id == "constitution" ||
        id == "physical_stamina";
}

} // namespace

bool ConsumableEngine::isPermanentKey(const std::string& key) const {
    return key.rfind("attribute:", 0) == 0 || key == "maximum_qi" ||
        key == "body_tempering" || key == "blood_tempering" ||
        key == "meridian_quality";
}

double ConsumableEngine::ledgerCap(const std::string& key, int tier) const {
    const auto& alchemy = balance_.alchemy;
    if (key.rfind("attribute:", 0) == 0)
        return alchemy.tierFor(alchemy.attributeCapByTier, tier);
    if (key == "maximum_qi") return alchemy.tierFor(alchemy.maximumQiCapByTier, tier);
    if (key == "body_tempering") return alchemy.tierFor(alchemy.bodyTemperingCapByTier, tier);
    if (key == "blood_tempering") return alchemy.tierFor(alchemy.bloodTemperingCapByTier, tier);
    if (key == "meridian_quality") return alchemy.tierFor(alchemy.meridianCapByTier, tier);
    return 0.0;
}

double ConsumableEngine::cappedGain(core::Character& character, const std::string& key,
                                   double nominal, double cap) const {
    if (!std::isfinite(nominal) || nominal <= 0.0) return 0.0;
    double& contributed = character.medicineContribution[key];
    const double remaining = std::max(0.0, cap - contributed);
    const double applied = std::min(nominal, remaining);
    contributed += applied;
    return applied;
}

double ConsumableEngine::applyAttributeGain(core::Character& character,
                                           const std::string& attributeId,
                                           double nominal, int tier) const {
    const std::string key = "attribute:" + attributeId;
    const double applied = cappedGain(character, key, nominal, ledgerCap(key, tier));
    if (applied <= 0.0) return 0.0;
    if (isPhysical(attributeId) && !character.anatomy.nodes.empty()) {
        awardPhysicalValue(character, attributeId, applied, {}, data_);
    } else {
        auto& attribute = character.attributes[attributeId];
        if (attribute.id.empty()) attribute.id = attributeId;
        attribute.value += applied;
    }
    return applied;
}

double ConsumableEngine::applyMeridianGain(core::Character& character, double nominal,
                                          int tier) const {
    const double applied = cappedGain(character, "meridian_quality", nominal,
                                      ledgerCap("meridian_quality", tier));
    if (applied <= 0.0) return 0.0;
    return awardMeridianQuality(character, applied, data_);
}

double ConsumableEngine::applyMaximumQiGain(core::Character& character, double nominal,
                                           int tier) const {
    const double applied = cappedGain(character, "maximum_qi", nominal,
                                      ledgerCap("maximum_qi", tier));
    if (applied <= 0.0) return 0.0;
    addBaseMaximumQi(character, applied); // clamps current Qi; never refills
    return applied;
}

double ConsumableEngine::applyBodyTempering(core::Character& character, double nominal,
                                           int tier) const {
    const double applied = cappedGain(character, "body_tempering", nominal,
                                      ledgerCap("body_tempering", tier));
    if (applied <= 0.0) return 0.0;
    for (auto& [id, node] : character.anatomy.nodes) {
        (void)id;
        if (node.soulNode || node.bloodNode || !node.healthPool || node.incapacitated())
            continue;
        node.healthTraining += applied;
    }
    recomputePartMaxima(character);
    return applied;
}

double ConsumableEngine::applyBloodTempering(core::Character& character, double nominal,
                                            int tier) const {
    const double applied = cappedGain(character, "blood_tempering", nominal,
                                      ledgerCap("blood_tempering", tier));
    if (applied <= 0.0) return 0.0;
    blood_.ensureBloodNode(character);
    if (auto found = character.anatomy.nodes.find("blood");
        found != character.anatomy.nodes.end())
        found->second.healthTraining += applied;
    recomputePartMaxima(character);
    return applied;
}

ConsumableOutcome ConsumableEngine::use(core::Character& character,
                                       const core::ItemDefinition& item) const {
    ConsumableOutcome outcome;
    const int tier = std::clamp(item.tier, 0, 4);
    bool overcap = false;
    double permanent = 0.0;
    std::string notes;

    // Permanent attribute gains (grouped/focused pills).
    for (const auto& [attributeId, nominal] : item.attributeGain) {
        const double applied = applyAttributeGain(character, attributeId, nominal, tier);
        permanent += applied;
        if (applied < nominal) overcap = true;
        if (applied > 0.0) notes += " " + attributeId + " +" + num(applied) + ".";
    }
    if (item.baseMaximumQiGain > 0.0) {
        const double applied = applyMaximumQiGain(character, item.baseMaximumQiGain, tier);
        permanent += applied;
        if (applied < item.baseMaximumQiGain) overcap = true;
        if (applied > 0.0) notes += " Maximum Qi +" + num(applied) + ".";
    }
    if (item.bodyTemperingGain > 0.0) {
        const double applied = applyBodyTempering(character, item.bodyTemperingGain, tier);
        permanent += applied;
        if (applied < item.bodyTemperingGain) overcap = true;
        if (applied > 0.0) notes += " Body tempering +" + num(applied) + ".";
    }
    if (item.bloodTemperingGain > 0.0) {
        const double applied = applyBloodTempering(character, item.bloodTemperingGain, tier);
        permanent += applied;
        if (applied < item.bloodTemperingGain) overcap = true;
        if (applied > 0.0) notes += " Blood tempering +" + num(applied) + ".";
    }
    if (item.meridianQualityGain > 0.0) {
        const double gained = applyMeridianGain(character, item.meridianQualityGain, tier);
        if (gained > 0.0) notes += " Meridian quality +" + num(gained) + ".";
        if (gained < item.meridianQualityGain) overcap = true;
    }

    // Legacy authored pill stats (healing_pill/qi_pill/focus_pill/detox_pill)
    // route through the same engine so they retain existing effects.
    if (const auto found = item.stats.find("insight");
        found != item.stats.end() && found->second > 0.0 &&
        !item.attributeGain.contains("insight")) {
        const double applied = applyAttributeGain(character, "insight", found->second, tier);
        permanent += applied;
        if (applied < found->second) overcap = true;
        if (applied > 0.0) notes += " insight +" + num(applied) + ".";
    }
    if (const auto found = item.stats.find("healing");
        found != item.stats.end() && found->second > 0.0) {
        for (auto& [id, node] : character.anatomy.nodes) {
            (void)id;
            if (!node.healthPool || node.incapacitated()) continue;
            node.integrity = std::min(node.maximumIntegrity, node.integrity + found->second);
        }
        notes += " Wounds ease.";
    }
    if (const auto found = item.stats.find("detox");
        found != item.stats.end() && found->second > 0.0 && item.toxinCures.empty()) {
        std::unordered_map<std::string, double> allCures;
        for (const char* type : {"plant", "venom", "rot", "mineral", "demonic"})
            allCures[type] = 0.5 * found->second;
        const double removed = blood_.cureToxins(character, allCures);
        if (removed > 0.0) notes += " Toxins purged (" + num(removed) + ").";
    }

    // Temporary (non-permanent) effects always apply.
    const double qiPercent = item.qiRestorePercent > 0.0 ? item.qiRestorePercent
        : item.qiRecoveryPercent;
    double qiRestore = item.qiRestoreFlat;
    if (qiRestore <= 0.0) {
        if (const auto found = item.stats.find("qiRestore");
            found != item.stats.end() && found->second > 0.0)
            qiRestore = found->second;
    }
    if (qiPercent > 0.0) {
        refreshEffectiveMaximumQi(character);
        qiRestore += character.cultivation.maximumQi * qiPercent / 100.0;
    }
    if (qiRestore > 0.0) {
        refreshEffectiveMaximumQi(character);
        const double before = character.cultivation.currentQi;
        character.cultivation.currentQi = std::min(character.cultivation.maximumQi,
            character.cultivation.currentQi + qiRestore);
        const double gained = character.cultivation.currentQi - before;
        if (gained > 0.0) notes += " Qi +" + num(gained) + ".";
    }
    if (item.bloodRestorePercent > 0.0 || item.bloodRestoreFlat > 0.0) {
        blood_.restoreBlood(character, item.bloodRestorePercent, item.bloodRestoreFlat);
        notes += " Blood restored.";
    }
    if (item.cultivationBuffHours > 0.0 && item.cultivationBuffMultiplier > 1.0) {
        // Non-stacking: refresh the strongest existing buff of the same id.
        const std::string buffId = "pill_cultivation";
        bool refreshed = false;
        for (auto& buff : character.activeBuffs) {
            if (buff.id == buffId) {
                buff.hoursRemaining = std::max(buff.hoursRemaining, item.cultivationBuffHours);
                buff.cultivationMultiplier = std::max(buff.cultivationMultiplier,
                                                      item.cultivationBuffMultiplier);
                refreshed = true;
            }
        }
        if (!refreshed) {
            core::BuffState buff;
            buff.id = buffId;
            buff.name = item.name + " cultivation";
            buff.hoursRemaining = item.cultivationBuffHours;
            buff.cultivationMultiplier = item.cultivationBuffMultiplier;
            character.activeBuffs.push_back(std::move(buff));
        }
        notes += " Cultivation quickened.";
    }
    if (!item.toxinCures.empty()) {
        const double removed = blood_.cureToxins(character, item.toxinCures);
        if (removed > 0.0) notes += " Toxins purged (" + num(removed) + ").";
    }

    // Over-cap fallback: minor non-permanent Qi only, never permanent gains.
    outcome.overcap = overcap;
    if (overcap) {
        refreshEffectiveMaximumQi(character);
        const double fallbackQi = balance_.alchemy.overcapFallbackFraction *
            (qiPercent > 0.0 ? character.cultivation.maximumQi * qiPercent / 100.0
                             : character.cultivation.maximumQi * 0.05);
        if (fallbackQi > 0.0) {
            character.cultivation.currentQi = std::min(character.cultivation.maximumQi,
                character.cultivation.currentQi + fallbackQi);
            notes += " The pill's edge is spent; only a faint warmth remains.";
        }
    }

    // Every pill carries toxin; over-cap use multiplies it greatly. Ingested
    // toxins localize to the torso.
    const double multiplier = overcap ? balance_.alchemy.overcapToxinMultiplier : 1.0;
    outcome.toxinMultiplierApplied = multiplier;
    std::unordered_map<std::string, double> effectiveToxins = item.toxins;
    if (effectiveToxins.empty() &&
        (item.category == "pill" || !item.attributeGain.empty() ||
         item.qiRestorePercent > 0.0 || item.qiRestoreFlat > 0.0 ||
         item.baseMaximumQiGain > 0.0 || item.bloodRestorePercent > 0.0))
        effectiveToxins["plant"] = 0.1 + 0.1 * tier;
    for (const auto& [type, amount] : effectiveToxins) {
        if (amount <= 0.0) continue;
        if (data_.toxinType(type) == nullptr) continue;
        blood_.applyToxin(character, "torso", type, amount * multiplier);
    }

    outcome.success = true;
    outcome.permanentApplied = permanent;
    outcome.message = "Used " + item.name + "." + notes;
    if (overcap) outcome.message += " Its toxicity surges.";
    return outcome;
}

} // namespace terra::systems
