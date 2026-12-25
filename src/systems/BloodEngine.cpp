#include "systems/BloodEngine.h"

#include "systems/AnatomyOutput.h"
#include "systems/CharacterModifiers.h"

#include <algorithm>
#include <cmath>

namespace terra::systems {
namespace {

double conditionOf(const core::AnatomyNodeState& node) {
    return node.maximumIntegrity > 0.0
        ? std::clamp(node.integrity / node.maximumIntegrity, 0.0, 1.0) : 0.0;
}

double constitutionOf(double maximumIntegrity, double condition) {
    return std::max(0.0, maximumIntegrity) / 5.0 * std::clamp(condition, 0.0, 1.0);
}

void pruneLoads(core::BloodState& state) {
    for (auto it = state.bloodLossByPart.begin(); it != state.bloodLossByPart.end();) {
        if (it->second <= 1.0e-9) it = state.bloodLossByPart.erase(it);
        else ++it;
    }
    for (auto it = state.toxinsByPart.begin(); it != state.toxinsByPart.end();) {
        for (auto& [type, amount] : it->second) amount = std::max(0.0, amount);
        std::erase_if(it->second, [](const auto& entry) { return entry.second <= 1.0e-9; });
        if (it->second.empty()) it = state.toxinsByPart.erase(it);
        else ++it;
    }
}

double cureLoads(std::unordered_map<std::string, std::unordered_map<std::string, double>>& loads,
                 const std::unordered_map<std::string, double>& cures, double diminish) {
    if (cures.empty()) return 0.0;
    const double covered = static_cast<double>(cures.size());
    const double doseScale = 1.0 / (1.0 + diminish * std::max(0.0, covered - 1.0));
    double removed = 0.0;
    for (auto& [part, byType] : loads) {
        (void)part;
        for (auto& [type, amount] : byType) {
            const auto dose = cures.find(type);
            if (dose == cures.end()) continue;
            const double cut = std::min(amount, dose->second * doseScale);
            amount -= cut;
            removed += cut;
        }
    }
    for (auto it = loads.begin(); it != loads.end();) {
        std::erase_if(it->second, [](const auto& entry) { return entry.second <= 1.0e-9; });
        if (it->second.empty()) it = loads.erase(it);
        else ++it;
    }
    return removed;
}

} // namespace

double BloodEngine::bloodPercent(const core::Character& character) const {
    return character.anatomy.bloodPercent();
}

double BloodEngine::bloodFactor(const core::Character& character) const {
    return bloodFactorForPercent(bloodPercent(character), balance_);
}

void BloodEngine::ensureBloodNode(core::Character& character) const {
    if (character.anatomy.nodes.empty()) return;
    if (character.anatomy.nodes.contains("blood")) {
        auto& blood = character.anatomy.nodes.at("blood");
        blood.bloodNode = true;
        blood.vitalityDefined = true;
        blood.vitality = 0.0;
        return;
    }
    core::AnatomyNodeState blood;
    blood.id = "blood";
    blood.name = "Blood";
    blood.category = "blood";
    blood.weight = 0.0;
    blood.bloodNode = true;
    blood.vitalityDefined = true;
    blood.vitality = 0.0;
    blood.secondary = true;
    blood.healthPool = true;
    blood.targetable = false;
    blood.defenseAllocation = 0.0;
    if (const auto* definition = data_.anatomyNode("blood")) {
        blood.baseHealth = definition->baseHealth > 0.0 ? definition->baseHealth : 100.0;
        blood.healthGrowthRate = definition->healthGrowthRate;
    } else {
        blood.baseHealth = 100.0;
    }
    blood.integrity = blood.baseHealth;
    blood.maximumIntegrity = blood.baseHealth;
    character.anatomy.nodes.emplace(blood.id, std::move(blood));
}

double BloodEngine::partConstitution(const core::Character& character,
                                     const std::string& nodeId) const {
    const auto found = character.anatomy.nodes.find(nodeId);
    if (found == character.anatomy.nodes.end()) return balance_.blood.referenceConstitution;
    return constitutionOf(found->second.maximumIntegrity, conditionOf(found->second));
}

double BloodEngine::heartConstitution(const core::Character& character) const {
    if (character.anatomy.nodes.contains("heart"))
        return partConstitution(character, "heart");
    const auto found = character.attributes.find("constitution");
    return found == character.attributes.end() ? balance_.blood.referenceConstitution
                                               : std::max(0.0, found->second.value);
}

double BloodEngine::constitutionDamageFactor(double partConstitution,
                                             double heartConstitutionValue) const {
    const double ref = balance_.blood.referenceConstitution;
    const double denom = std::max(1.0e-9, partConstitution * heartConstitutionValue);
    return std::clamp((ref * ref) / denom, balance_.blood.damageFactorMin,
                      balance_.blood.damageFactorMax);
}

BloodTickOutcome BloodEngine::tickCharacter(core::Character& character, double tickFraction) const {
    BloodTickOutcome outcome;
    ensureBloodNode(character);
    const auto bloodIt = character.anatomy.nodes.find("blood");
    if (bloodIt == character.anatomy.nodes.end()) {
        outcome.bloodPercent = 1.0;
        return outcome;
    }
    auto& blood = bloodIt->second;
    const double scale = std::max(0.0, tickFraction);
    const double heartCon = heartConstitution(character);
    const double ref = balance_.blood.referenceConstitution;

    double bleedDamage = 0.0;
    double toxinDamage = 0.0;
    for (const auto& [nodeId, raw] : character.bloodState.bloodLossByPart) {
        if (raw <= 0.0) continue;
        const double factor = constitutionDamageFactor(partConstitution(character, nodeId), heartCon);
        bleedDamage += raw * factor * scale;
    }
    for (const auto& [nodeId, byType] : character.bloodState.toxinsByPart) {
        const double factor = constitutionDamageFactor(partConstitution(character, nodeId), heartCon);
        for (const auto& [type, amount] : byType) {
            if (amount <= 0.0) continue;
            double rate = 0.0;
            if (const auto* def = data_.toxinType(type)) rate = def->bloodDamageRate;
            toxinDamage += amount * rate * factor * scale;
        }
    }
    outcome.bleedDamage = bleedDamage;
    outcome.toxinDamage = toxinDamage;
    outcome.damage = bleedDamage + toxinDamage;
    blood.integrity = std::max(0.0, blood.integrity - outcome.damage);

    // Clotting / natural clearance, scaled by the affected part.
    for (auto& [nodeId, raw] : character.bloodState.bloodLossByPart) {
        const double partScale = std::max(0.0, partConstitution(character, nodeId) / ref);
        raw = std::max(0.0, raw - balance_.blood.baseClotPerTick * partScale * scale);
    }
    for (auto& [nodeId, byType] : character.bloodState.toxinsByPart) {
        const double partScale = std::max(0.0, partConstitution(character, nodeId) / ref);
        for (auto& [type, amount] : byType) {
            double clear = 0.0;
            if (const auto* def = data_.toxinType(type)) clear = def->naturalClearPerTick;
            amount = std::max(0.0, amount - clear * partScale * scale);
        }
    }
    pruneLoads(character.bloodState);

    // Slow natural blood recovery (accelerated by pills/methods elsewhere).
    if (blood.maximumIntegrity > 0.0)
        blood.integrity = std::min(blood.maximumIntegrity,
            blood.integrity + balance_.blood.recoveryPerTick * scale);

    outcome.bloodPercent = bloodPercent(character);
    outcome.lethal = bloodLethal(outcome.bloodPercent, balance_);
    if (outcome.lethal)
        outcome.cause = outcome.toxinDamage > outcome.bleedDamage ? "toxin" : "blood loss";
    return outcome;
}

void BloodEngine::applyBleed(core::Character& character, const std::string& nodeId,
                             double amount) const {
    if (amount <= 0.0 || nodeId.empty()) return;
    character.bloodState.bloodLossByPart[nodeId] += amount;
}

void BloodEngine::applyToxin(core::Character& character, const std::string& nodeId,
                             const std::string& toxinType, double amount) const {
    if (amount <= 0.0 || nodeId.empty() || toxinType.empty()) return;
    character.bloodState.toxinsByPart[nodeId][toxinType] += amount;
}

double BloodEngine::cureToxins(core::Character& character,
                               const std::unordered_map<std::string, double>& cures) const {
    return cureLoads(character.bloodState.toxinsByPart, cures, balance_.alchemy.multiTypeCureDiminish);
}

void BloodEngine::restoreBlood(core::Character& character, double percent, double flat) const {
    ensureBloodNode(character);
    const auto found = character.anatomy.nodes.find("blood");
    if (found == character.anatomy.nodes.end()) return;
    auto& blood = found->second;
    blood.integrity = std::clamp(blood.integrity + std::max(0.0, flat) +
        std::max(0.0, percent) / 100.0 * blood.maximumIntegrity,
        0.0, blood.maximumIntegrity);
}

double BloodEngine::combatantBloodPercent(const core::Combatant& combatant) const {
    return std::clamp(combatant.bloodPercentLive(), 0.0, 1.0);
}

double BloodEngine::combatantBloodFactor(const core::Combatant& combatant) const {
    return bloodFactorForPercent(combatantBloodPercent(combatant), balance_);
}

double BloodEngine::combatantBloodDelta(const core::Combatant& combatant) const {
    const double creation = std::max(1.0e-9, combatant.bloodFactorAtCreation);
    return std::clamp(combatantBloodFactor(combatant) / creation, 0.0, 2.0);
}

double BloodEngine::partConstitution(const core::Combatant& combatant,
                                     const std::string& nodeId) const {
    const auto health = combatant.anatomyHealth.find(nodeId);
    if (health == combatant.anatomyHealth.end()) return balance_.blood.referenceConstitution;
    const auto maximum = combatant.anatomyMaximumHealth.find(nodeId);
    const double maxHealth = maximum == combatant.anatomyMaximumHealth.end() ? 100.0 : maximum->second;
    return constitutionOf(maxHealth, maxHealth > 0.0 ? health->second / maxHealth : 0.0);
}

double BloodEngine::heartConstitution(const core::Combatant& combatant) const {
    if (combatant.anatomyHealth.contains("heart"))
        return partConstitution(combatant, "heart");
    return balance_.blood.referenceConstitution;
}

BloodTickOutcome BloodEngine::tickCombatant(core::Combatant& combatant) const {
    BloodTickOutcome outcome;
    const auto bloodIt = combatant.anatomyHealth.find("blood");
    if (bloodIt == combatant.anatomyHealth.end()) {
        outcome.bloodPercent = 1.0;
        return outcome;
    }
    const double heartCon = heartConstitution(combatant);
    const double ref = balance_.blood.referenceConstitution;
    double bleedDamage = 0.0;
    double toxinDamage = 0.0;
    for (const auto& [nodeId, raw] : combatant.bloodLossByPart) {
        if (raw <= 0.0) continue;
        bleedDamage += raw * constitutionDamageFactor(partConstitution(combatant, nodeId), heartCon);
    }
    for (const auto& [nodeId, byType] : combatant.toxinsByPart) {
        const double factor = constitutionDamageFactor(partConstitution(combatant, nodeId), heartCon);
        for (const auto& [type, amount] : byType) {
            if (amount <= 0.0) continue;
            double rate = 0.0;
            if (const auto* def = data_.toxinType(type)) rate = def->bloodDamageRate;
            toxinDamage += amount * rate * factor;
        }
    }
    outcome.bleedDamage = bleedDamage;
    outcome.toxinDamage = toxinDamage;
    outcome.damage = bleedDamage + toxinDamage;
    bloodIt->second = std::max(0.0, bloodIt->second - outcome.damage);

    for (auto& [nodeId, raw] : combatant.bloodLossByPart) {
        const double partScale = std::max(0.0, partConstitution(combatant, nodeId) / ref);
        raw = std::max(0.0, raw - balance_.blood.baseClotPerTick * partScale);
    }
    for (auto& [nodeId, byType] : combatant.toxinsByPart) {
        const double partScale = std::max(0.0, partConstitution(combatant, nodeId) / ref);
        for (auto& [type, amount] : byType) {
            double clear = 0.0;
            if (const auto* def = data_.toxinType(type)) clear = def->naturalClearPerTick;
            amount = std::max(0.0, amount - clear * partScale);
        }
    }
    // Prune zero loads on the combatant copies.
    for (auto it = combatant.bloodLossByPart.begin(); it != combatant.bloodLossByPart.end();) {
        if (it->second <= 1.0e-9) it = combatant.bloodLossByPart.erase(it);
        else ++it;
    }
    for (auto it = combatant.toxinsByPart.begin(); it != combatant.toxinsByPart.end();) {
        std::erase_if(it->second, [](const auto& entry) { return entry.second <= 1.0e-9; });
        if (it->second.empty()) it = combatant.toxinsByPart.erase(it);
        else ++it;
    }

    const auto maximum = combatant.anatomyMaximumHealth.find("blood");
    const double maxBlood = maximum == combatant.anatomyMaximumHealth.end() ? 0.0 : maximum->second;
    if (maxBlood > 0.0)
        bloodIt->second = std::min(maxBlood, bloodIt->second + balance_.blood.recoveryPerTick);

    outcome.bloodPercent = combatantBloodPercent(combatant);
    outcome.lethal = bloodLethal(outcome.bloodPercent, balance_);
    if (outcome.lethal) {
        outcome.cause = outcome.toxinDamage > outcome.bleedDamage ? "toxin" : "blood loss";
        combatant.alive = false;
    }
    return outcome;
}

void BloodEngine::applyBleed(core::Combatant& combatant, const std::string& nodeId,
                             double amount) const {
    if (amount <= 0.0 || nodeId.empty()) return;
    combatant.bloodLossByPart[nodeId] += amount;
}

void BloodEngine::applyToxin(core::Combatant& combatant, const std::string& nodeId,
                             const std::string& toxinType, double amount) const {
    if (amount <= 0.0 || nodeId.empty() || toxinType.empty()) return;
    combatant.toxinsByPart[nodeId][toxinType] += amount;
}

double BloodEngine::cureToxins(core::Combatant& combatant,
                               const std::unordered_map<std::string, double>& cures) const {
    return cureLoads(combatant.toxinsByPart, cures, balance_.alchemy.multiTypeCureDiminish);
}

void BloodEngine::syncToCharacter(const core::Combatant& combatant, core::Character& character) const {
    ensureBloodNode(character);
    if (const auto found = combatant.anatomyHealth.find("blood");
        found != combatant.anatomyHealth.end()) {
        if (auto& blood = character.anatomy.nodes.at("blood");
            blood.maximumIntegrity > 0.0) {
            // Preserve the owning character's maximum (healthTraining growth);
            // scale by condition fraction when maxima differ.
            const auto maximum = combatant.anatomyMaximumHealth.find("blood");
            const double combatantMax = maximum == combatant.anatomyMaximumHealth.end()
                ? blood.maximumIntegrity : maximum->second;
            const double fraction = combatantMax > 0.0
                ? std::clamp(found->second / combatantMax, 0.0, 1.0)
                : 1.0;
            blood.integrity = std::clamp(blood.maximumIntegrity * fraction,
                                         0.0, blood.maximumIntegrity);
            blood.destroyed = false;
            blood.dismembered = false;
        }
    }
    character.bloodState.bloodLossByPart = combatant.bloodLossByPart;
    character.bloodState.toxinsByPart = combatant.toxinsByPart;
}

void BloodEngine::syncFromCharacter(const core::Character& character,
                                    core::Combatant& combatant) const {
    if (const auto found = character.anatomy.nodes.find("blood");
        found != character.anatomy.nodes.end()) {
        combatant.anatomyHealth["blood"] = found->second.integrity;
        combatant.anatomyMaximumHealth["blood"] = found->second.maximumIntegrity;
        combatant.anatomyBloodNodes["blood"] = true;
    }
    combatant.bloodLossByPart = character.bloodState.bloodLossByPart;
    combatant.toxinsByPart = character.bloodState.toxinsByPart;
}

double BloodEngine::harvestAmount(double victimBloodPercent, double proficiency) const {
    if (proficiency <= 0.0) return 0.0;
    return std::max(0.0, victimBloodPercent) * (1.0 + proficiency * 0.01);
}

} // namespace terra::systems
