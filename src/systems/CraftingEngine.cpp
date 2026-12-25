#include "CraftingEngine.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <iomanip>
#include <numeric>
#include <set>
#include <sstream>

namespace terra::systems {
namespace {
double clamp(double value, double minimum, double maximum) {
    return std::max(minimum, std::min(maximum, value));
}

double traitValue(const core::Batch& batch, const std::string& id) {
    const auto it = batch.traits.find(id);
    return it == batch.traits.end() ? 0.0 : it->second;
}

void addUnique(std::vector<std::string>& values, const std::string& value) {
    if (std::find(values.begin(), values.end(), value) == values.end()) values.push_back(value);
}

int rarityRank(const std::string& rarity) {
    if (rarity == "legendary") return 5;
    if (rarity == "precious") return 4;
    if (rarity == "rare") return 3;
    if (rarity == "uncommon") return 2;
    return 1;
}

std::string rarityName(int rank) {
    if (rank >= 5) return "legendary";
    if (rank == 4) return "precious";
    if (rank == 3) return "rare";
    if (rank == 2) return "uncommon";
    return "common";
}

void normalize(std::unordered_map<std::string, double>& values) {
    double total = 0.0;
    for (const auto& [key, value] : values) {
        (void)key;
        if (value > 0.0) total += value;
    }
    if (total <= 0.0) return;
    for (auto& [key, value] : values) {
        (void)key;
        if (value > 0.0) value /= total;
        else value = 0.0;
    }
}

double scoreValue(const core::ExecutionScores& scores, const std::string& id) {
    if (id == "accuracy") return scores.accuracy;
    if (id == "timing") return scores.timing;
    if (id == "stability") return scores.stability;
    if (id == "precision") return scores.precision;
    if (id == "qiBinding") return scores.qiBinding;
    if (id == "overwork") return scores.overwork;
    return 0.5;
}

const char* qualityPrefix(const std::string& grade, bool defective) {
    if (defective) return "Cracked ";
    if (grade == "S") return "Peerless ";
    if (grade == "A") return "Superior ";
    if (grade == "B") return "Fine ";
    return "";
}
} // namespace

CraftingEngine::CraftingEngine(const registry::CraftingRegistry& registry) : registry_(registry) {}

bool CraftingEngine::buildBatch(const std::vector<core::MaterialLot>& lots, core::Batch& batch,
                                std::string& error) const {
    error.clear();
    if (lots.empty()) {
        error = "Batch has no materials";
        return false;
    }
    if (static_cast<double>(lots.size()) > registry_.balance().maximumBatchLots) {
        error = "Batch contains too many material lots";
        return false;
    }

    for (const auto& lot : lots) {
        if (!std::isfinite(lot.placement) || lot.placement < 1.0 || lot.placement > 10000.0) {
            error = "Material placement must be between 1 and 10000";
            return false;
        }
    }
    std::vector<core::MaterialLot> sorted = lots;
    std::sort(sorted.begin(), sorted.end(), [](const auto& left, const auto& right) {
        if (left.materialId != right.materialId) return left.materialId < right.materialId;
        return left.quantity < right.quantity;
    });
    // Merge duplicate entries so duplicate input order cannot change results.
    // Placement merges as the quantity-weighted average (Phase K timeline).
    std::vector<core::MaterialLot> merged;
    for (const auto& lot : sorted) {
        if (!merged.empty() && merged.back().materialId == lot.materialId) {
            auto& back = merged.back();
            const double total = back.quantity + lot.quantity;
            if (total > 0.0)
                back.placement = (back.placement * back.quantity +
                    lot.placement * lot.quantity) / total;
            back.quantity = total;
        } else merged.push_back(lot);
    }
    // Timeline order: earlier placements enter the batch first.
    std::vector<core::MaterialLot> ordered = merged;
    std::stable_sort(ordered.begin(), ordered.end(),
        [](const auto& left, const auto& right) {
            if (left.placement != right.placement) return left.placement < right.placement;
            return left.materialId < right.materialId;
        });

    core::Batch combined;
    combined.lots = merged;
    double totalContribution = 0.0;
    double weightedPurity = 0.0;
    double weightedMaturity = 0.0;
    double weightedContamination = 0.0;
    double weightedMoisture = 0.0;
    double weightedDamage = 0.0;
    double weightedIntegrity = 0.0;
    double weightedCoherence = 0.0;
    std::set<std::string> tags;
    std::set<std::string> roles;

    for (const auto& lot : ordered) {
        if (lot.quantity <= 0.0 || !std::isfinite(lot.quantity)) {
            error = "Material quantity must be positive: " + lot.materialId;
            return false;
        }
        const core::MaterialProfile* material = registry_.material(lot.materialId);
        if (!material) {
            error = "Unknown material: " + lot.materialId;
            return false;
        }
        const double contribution = lot.quantity * material->mass;
        if (contribution <= 0.0 || !std::isfinite(contribution)) {
            error = "Invalid material mass: " + lot.materialId;
            return false;
        }
        totalContribution += contribution;
        combined.mass += contribution;
        const core::QualityProfile& quality = material->quality;
        const double condition = clamp(quality.purity * (1.0 - quality.contamination) *
            (1.0 - quality.damage), 0.0, 1.0);
        combined.potency += material->potency * lot.quantity * condition;
        combined.spiritualDensity += material->spiritualDensity * lot.quantity * condition;

        for (const auto& [category, share] : material->composition)
            combined.composition[category] += share * contribution;
        for (const auto& [trait, value] : material->traits)
            combined.traits[trait] += value * contribution * condition;
        for (const auto& tag : material->tags) tags.insert(tag);
        for (const auto& role : material->roles) roles.insert(role);

        weightedPurity += quality.purity * contribution;
        weightedMaturity += quality.maturity * contribution;
        weightedContamination += quality.contamination * contribution;
        weightedMoisture += quality.moisture * contribution;
        weightedDamage += quality.damage * contribution;
        weightedIntegrity += quality.structuralIntegrity * contribution;
        weightedCoherence += quality.spiritualCoherence * contribution;
    }

    if (totalContribution <= 0.0) {
        error = "Batch has no mass";
        return false;
    }
    if (combined.mass < registry_.balance().minimumBatchMass) {
        error = "Batch mass is below the configured minimum";
        return false;
    }
    if (combined.mass > registry_.balance().maximumBatchMass) {
        error = "Batch mass is above the configured maximum";
        return false;
    }

    normalize(combined.composition);
    for (auto& [trait, value] : combined.traits) {
        value /= totalContribution;
        const auto* definition = registry_.trait(trait);
        value = clamp(value, 0.0, definition ? definition->maximum : registry_.balance().maximumTraitValue);
    }
    combined.quality.purity = clamp(weightedPurity / totalContribution, 0.0, 1.0);
    combined.quality.maturity = clamp(weightedMaturity / totalContribution, 0.0, 1.0);
    combined.quality.contamination = clamp(weightedContamination / totalContribution, 0.0, 1.0);
    combined.quality.moisture = clamp(weightedMoisture / totalContribution, 0.0, 1.0);
    combined.quality.damage = clamp(weightedDamage / totalContribution, 0.0, 1.0);
    combined.quality.structuralIntegrity = clamp(weightedIntegrity / totalContribution, 0.0, 1.0);
    combined.quality.spiritualCoherence = clamp(weightedCoherence / totalContribution, 0.0, 1.0);
    combined.quality.grade = "C";
    combined.tags.assign(tags.begin(), tags.end());
    combined.roles.assign(roles.begin(), roles.end());
    combined.inputMass = combined.mass;
    combined.inputPotency = combined.potency;
    combined.inputSpiritualDensity = combined.spiritualDensity;
    combined.inputQuality = combined.quality;
    deriveProperties(combined);
    batch = std::move(combined);
    return true;
}

double CraftingEngine::operationControl(const core::ProcessDefinition& process,
                                        const core::ExecutionScores& scores,
                                        double skillLevel) const {
    double control = 0.5;
    if (!process.scoreWeights.empty()) {
        double totalWeight = 0.0;
        double weighted = 0.0;
        for (const auto& [key, weight] : process.scoreWeights) {
            weighted += clamp(scoreValue(scores, key), 0.0, 1.0) * weight;
            totalWeight += weight;
        }
        control = totalWeight > 0.0 ? weighted / totalWeight : 0.5;
    } else {
        control = clamp((scores.accuracy + scores.timing + scores.stability +
                         scores.precision + scores.qiBinding) / 5.0, 0.0, 1.0);
    }
    const double skillFactor = clamp(0.5 + skillLevel * 0.5, 0.5, 1.5);
    return clamp(control * skillFactor, 0.0, 1.0);
}

bool CraftingEngine::applyOperation(core::Batch& batch, const core::ProcessDefinition& process,
                                    double amount, const core::ExecutionScores& scores,
                                    double skillLevel, std::string& error) const {
    error.clear();
    if (process.domain != "alchemy" && process.domain != "forging") {
        error = "Unknown crafting domain for process: " + process.id;
        return false;
    }
    if (!std::isfinite(amount) || amount < process.minimumAmount ||
        amount > process.maximumAmount) {
        error = "Amount for '" + process.id + "' must be between " +
            std::to_string(process.minimumAmount) + " and " +
            std::to_string(process.maximumAmount);
        return false;
    }
    if (!process.requiresAnyPrevious.empty()) {
        bool satisfied = false;
        for (const auto& required : process.requiresAnyPrevious) {
            if (std::find(batch.processHistory.begin(), batch.processHistory.end(), required) !=
                batch.processHistory.end()) {
                satisfied = true;
                break;
            }
        }
        if (!satisfied) {
            error = "Operation '" + process.id + "' requires a preceding operation";
            return false;
        }
    }

    const double control = operationControl(process, scores, skillLevel);
    const int priorCount = static_cast<int>(std::count(batch.processHistory.begin(),
        batch.processHistory.end(), process.id));
    const double repeatEfficiency = process.refines
        ? std::pow(registry_.balance().repeatedOperationEfficiency, priorCount)
        : 1.0;
    const double amountRatio = amount / std::max(0.001, process.defaultAmount);
    const double intensity = clamp(0.5 + 0.5 * amountRatio, 0.25, 2.0);
    const double effect = control * repeatEfficiency * intensity;
    batch.processHistory.push_back(process.id);

    for (const auto& [category, delta] : process.compositionChanges) {
        batch.composition[category] = std::max(0.0, batch.composition[category] + delta * effect);
    }
    normalize(batch.composition);

    for (const auto& [trait, delta] : process.traitChanges) {
        auto& value = batch.traits[trait];
        value = std::max(0.0, value + delta * effect);
        const auto* definition = registry_.trait(trait);
        value = std::min(value, definition ? definition->maximum : registry_.balance().maximumTraitValue);
    }

    if (process.heat && process.volatileLossScale > 0.0) {
        const double binding = traitValue(batch, "binding");
        const double protectedFraction = clamp(binding / (binding + 2.0), 0.0, 1.0);
        const double volatility = traitValue(batch, "volatility");
        const double loss = volatility * process.volatileLossScale * 0.5 *
            (1.0 - protectedFraction) * clamp(amountRatio, 0.25, 2.0);
        batch.traits["volatility"] = std::max(0.0, volatility - loss);
    }

    if (process.consumesCatalyst) {
        const double catalyst = traitValue(batch, "catalyst");
        if (catalyst > 0.0) {
            const double consumed = catalyst * registry_.balance().catalystConsumptionFraction *
                (0.5 + 0.5 * control);
            batch.traits["catalyst"] = std::max(0.0, catalyst - consumed);
            batch.properties["catalystConsumed"] += consumed;
        }
    }

    const double amountLossScale = clamp(0.5 + 0.5 * amountRatio, 0.5, 1.5);
    const double lossScale = (1.0 - 0.25 * control) * amountLossScale;
    batch.mass = std::max(0.0, batch.mass * (1.0 - process.losses.massFraction * lossScale));
    batch.potency = std::max(0.0, batch.potency * (1.0 - process.losses.potencyFraction * lossScale));
    batch.spiritualDensity = std::max(0.0,
        batch.spiritualDensity * (1.0 - process.losses.spiritualFraction * lossScale));

    for (const auto& byproduct : process.byproducts) addUnique(batch.byproducts, byproduct);

    if (batch.quality.contamination > registry_.balance().defectContaminationThreshold)
        addUnique(batch.defects, "impure");
    if (traitValue(batch, "volatility") > registry_.balance().defectVolatilityThreshold)
        addUnique(batch.defects, "volatile");
    if (traitValue(batch, "corruption") > 2.0) addUnique(batch.defects, "corrupted");
    if (process.kind == "hammer" && scores.overwork > 0.5) {
        addUnique(batch.defects, "brittle");
        batch.quality.structuralIntegrity = std::max(0.0,
            batch.quality.structuralIntegrity - scores.overwork * 0.02);
    }
    if (process.kind == "quench" && scores.timing < 0.3) addUnique(batch.defects, "cracked");

    clampBudgets(batch);
    deriveProperties(batch);
    return true;
}

void CraftingEngine::applyInteractions(core::Batch& batch) const {
    std::vector<core::TraitInteractionDefinition> interactions = registry_.interactions();
    std::sort(interactions.begin(), interactions.end(), [](const auto& left, const auto& right) {
        return left.id < right.id;
    });
    for (const auto& interaction : interactions) {
        double first = traitValue(batch, interaction.firstTrait);
        double second = traitValue(batch, interaction.secondTrait);
        if (first < interaction.firstThreshold || second < interaction.secondThreshold) continue;
        double effect = std::min(first, second) * interaction.scale;
        if (interaction.channel == "instability") {
            const double binding = traitValue(batch, "binding");
            effect *= 1.0 - clamp(binding / (binding + effect + 0.001), 0.0, 1.0);
        }
        if (interaction.channel == "purification") {
            batch.quality.contamination = std::max(0.0,
                batch.quality.contamination - effect * 0.01);
            batch.traits["toxicity"] = std::max(0.0, traitValue(batch, "toxicity") - effect * 0.05);
            batch.potency = std::max(0.0, batch.potency - effect * 0.01);
        }
        if (interaction.channel == "brittleness") {
            batch.quality.structuralIntegrity = std::max(0.0,
                batch.quality.structuralIntegrity - effect * 0.02);
            addUnique(batch.defects, "brittle");
        }
        // Interaction channels are stored separately from derived output
        // properties so repeated derivation cannot compound the same bonus.
        std::string channel = interaction.channel;
        if (channel == "durability") channel = "durabilityInteraction";
        else if (channel == "stability") channel = "stabilityInteraction";
        else if (channel == "resonance") channel = "resonanceInteraction";
        else if (channel == "qiBinding") channel = "qiBindingInteraction";
        batch.properties[channel] += effect;
        if (interaction.consumesSecond) {
            const std::string& consumedTrait = interaction.consumesTrait.empty()
                ? interaction.secondTrait : interaction.consumesTrait;
            batch.traits[consumedTrait] = std::max(0.0, traitValue(batch, consumedTrait) - effect);
        }
    }
    for (auto& [trait, value] : batch.traits) {
        const auto* definition = registry_.trait(trait);
        value = clamp(value, 0.0, definition ? definition->maximum : registry_.balance().maximumTraitValue);
    }
}

void CraftingEngine::deriveProperties(core::Batch& batch) const {
    const double binding = traitValue(batch, "binding");
    const double stabilizing = traitValue(batch, "stabilizing");
    const double volatility = traitValue(batch, "volatility");
    const double instability = batch.properties["instability"];
    const double purity = batch.quality.purity;
    const double coherence = batch.quality.spiritualCoherence;
    const double hardness = traitValue(batch, "hardness");
    const double toughness = traitValue(batch, "toughness");
    const double elasticity = traitValue(batch, "elasticity");
    const double qiConductivity = traitValue(batch, "qiConductivity");
    const double conductive = traitValue(batch, "conductive");
    const double metalResonance = traitValue(batch, "metalResonance");
    const double spiritResonance = traitValue(batch, "spiritResonance");
    double resonance = 0.0;
    for (const char* id : {"fireResonance", "waterResonance", "woodResonance", "metalResonance",
                           "earthResonance", "spiritResonance", "yinResonance", "yangResonance"}) {
        resonance = std::max(resonance, traitValue(batch, id));
    }
    const double contamination = batch.quality.contamination;
    const double toxicity = traitValue(batch, "toxicity") + traitValue(batch, "poison") * 0.5;
    const double defectRisk = clamp(contamination + volatility * 0.05 +
        traitValue(batch, "corruption") * 0.1 + batch.defects.size() * 0.1, 0.0, 1.0);

    batch.properties["potency"] = batch.potency;
    batch.properties["purity"] = purity;
    batch.properties["stability"] = clamp(binding * 0.4 + stabilizing * 0.4 +
        purity * 2.0 + coherence - volatility * 0.3 - instability * 0.5 +
        batch.properties["stabilityInteraction"] + batch.properties["qiBindingInteraction"] * 0.2,
        0.0, 10.0);
    batch.properties["toxicity"] = toxicity;
    batch.properties["volatility"] = volatility;
    batch.properties["resonance"] = resonance + batch.properties["resonanceInteraction"];
    batch.properties["duration"] = 1.0 + batch.potency * 0.1;
    batch.properties["defectRisk"] = defectRisk;
    batch.properties["hardness"] = hardness;
    batch.properties["toughness"] = toughness;
    batch.properties["edge"] = hardness * 0.6 + metalResonance * 0.4 +
        traitValue(batch, "abrasive") * 0.2;
    batch.properties["weight"] = batch.mass;
    batch.properties["durability"] = 40.0 + toughness * 15.0 + hardness * 5.0 +
        batch.quality.structuralIntegrity * 30.0 + batch.properties["durabilityInteraction"];
    batch.properties["flexibility"] = elasticity * 1.5 + toughness * 0.5;
    batch.properties["qiConductivity"] = qiConductivity + conductive * 0.5;
    batch.properties["runeCapacity"] = 1.0 + std::floor(qiConductivity / 2.0) +
        (spiritResonance > 2.0 ? 1.0 : 0.0);
}

void CraftingEngine::clampBudgets(core::Batch& batch) const {
    batch.mass = clamp(batch.mass, 0.0, batch.inputMass);
    batch.potency = clamp(batch.potency, 0.0, batch.inputPotency);
    batch.spiritualDensity = clamp(batch.spiritualDensity, 0.0, batch.inputSpiritualDensity);
    batch.quality.purity = clamp(batch.quality.purity, 0.0,
        std::min(1.0, batch.inputQuality.purity + registry_.balance().maximumRefinementBonus));
    batch.quality.maturity = clamp(batch.quality.maturity, 0.0, 1.0);
    batch.quality.contamination = clamp(batch.quality.contamination, 0.0, 1.0);
    batch.quality.moisture = clamp(batch.quality.moisture, 0.0, 1.0);
    batch.quality.damage = clamp(batch.quality.damage, 0.0, 1.0);
    batch.quality.structuralIntegrity = clamp(batch.quality.structuralIntegrity, 0.0, 1.0);
    batch.quality.spiritualCoherence = clamp(batch.quality.spiritualCoherence, 0.0, 1.0);
    normalize(batch.composition);
}

double CraftingEngine::fitScore(const core::Batch& batch,
                                const core::SchematicDefinition& schematic) const {
    const auto distanceFor = [](double actual, const core::Range& range) {
        if (actual >= range.minimum && actual <= range.maximum) return 0.0;
        if (actual < range.minimum) {
            const double span = std::max(0.001, range.minimum);
            return (range.minimum - actual) / span;
        }
        const double span = std::max(0.001, range.maximum * 0.25);
        double distance = (actual - range.maximum) / span;
        return distance;
    };
    double compositionDistance = 0.0;
    int compositionCount = 0;
    for (const auto& [name, range] : schematic.targetComposition) {
        const auto it = batch.composition.find(name);
        compositionDistance += distanceFor(it == batch.composition.end() ? 0.0 : it->second, range);
        ++compositionCount;
    }
    double traitDistance = 0.0;
    int traitCount = 0;
    for (const auto& [name, range] : schematic.targetTraits) {
        traitDistance += distanceFor(traitValue(batch, name), range);
        ++traitCount;
    }
    double propertyDistance = 0.0;
    int propertyCount = 0;
    for (const auto& [name, range] : schematic.targetProperties) {
        const auto it = batch.properties.find(name);
        propertyDistance += distanceFor(it == batch.properties.end() ? 0.0 : it->second, range);
        ++propertyCount;
    }
    const double compositionAverage = compositionCount > 0 ? compositionDistance / compositionCount : 0.0;
    const double traitAverage = traitCount > 0 ? traitDistance / traitCount : 0.0;
    const double propertyAverage = propertyCount > 0 ? propertyDistance / propertyCount : 0.0;
    double weightComposition = 0.25;
    double weightTraits = 0.35;
    double weightProperties = 0.40;
    if (schematic.weights.contains("composition")) weightComposition = schematic.weights.at("composition");
    if (schematic.weights.contains("traits")) weightTraits = schematic.weights.at("traits");
    if (schematic.weights.contains("properties")) weightProperties = schematic.weights.at("properties");
    const double totalWeight = weightComposition + weightTraits + weightProperties;
    if (totalWeight <= 0.0) return 0.0;
    const double distance = (compositionAverage * weightComposition +
        traitAverage * weightTraits + propertyAverage * weightProperties) / totalWeight;
    return clamp(1.0 - distance, 0.0, 1.0);
}

std::string CraftingEngine::fingerprint(const core::Batch& batch,
                                        const core::ProcessPlan& plan) const {
    std::ostringstream source;
    source << std::fixed << std::setprecision(4) << "evaluator:" << registry_.balance().evaluatorVersion;
    std::vector<core::MaterialLot> lots = batch.lots;
    std::sort(lots.begin(), lots.end(), [](const auto& left, const auto& right) {
        if (left.placement != right.placement) return left.placement < right.placement;
        if (left.materialId != right.materialId) return left.materialId < right.materialId;
        return left.quantity < right.quantity;
    });
    for (const auto& lot : lots)
        source << "|lot:" << lot.materialId << ':' << lot.quantity << ':' << lot.placement;
    source << "|quality:" << batch.quality.purity << ':' << batch.quality.maturity << ':'
           << batch.quality.contamination << ':' << batch.quality.moisture << ':'
           << batch.quality.damage << ':' << batch.quality.structuralIntegrity << ':'
           << batch.quality.spiritualCoherence;
    std::vector<std::string> compositionKeys;
    for (const auto& [key, value] : batch.composition) {
        (void)value;
        compositionKeys.push_back(key);
    }
    std::sort(compositionKeys.begin(), compositionKeys.end());
    for (const auto& key : compositionKeys) source << "|c:" << key << ':' << batch.composition.at(key);
    std::vector<std::string> traitKeys;
    for (const auto& [key, value] : batch.traits) {
        (void)value;
        traitKeys.push_back(key);
    }
    std::sort(traitKeys.begin(), traitKeys.end());
    for (const auto& key : traitKeys) source << "|t:" << key << ':' << batch.traits.at(key);
    for (std::size_t index = 0; index < plan.operations.size(); ++index) {
        source << "|op:" << plan.operations[index];
        if (index < plan.operationAmounts.size())
            source << "@" << plan.operationAmounts[index];
    }
    source << "|scores:" << plan.scores.accuracy << ':' << plan.scores.timing << ':'
           << plan.scores.stability << ':' << plan.scores.precision << ':'
           << plan.scores.qiBinding << ':' << plan.scores.overwork;
    const std::string text = source.str();
    std::uint64_t hash = 1469598103934665603ull;
    for (unsigned char character : text) {
        hash ^= character;
        hash *= 1099511628211ull;
    }
    std::ostringstream output;
    output << std::hex << std::setw(16) << std::setfill('0') << hash;
    return output.str();
}

std::string CraftingEngine::qualityGrade(double score) const {
    if (score >= 0.92) return "S";
    if (score >= 0.82) return "A";
    if (score >= 0.68) return "B";
    if (score >= 0.48) return "C";
    return "D";
}

core::CraftedItemInstance CraftingEngine::generateItem(
        const core::Batch& batch, const core::SchematicDefinition& schematic,
        const core::OutputFamilyDefinition& family, const core::CraftRequest& request,
        double fit, double control, int itemTier) const {
    core::CraftedItemInstance item;
    item.family = family.id;
    item.templateId = schematic.outputTemplate;
    item.currency = schematic.currency;
    item.tier = itemTier;
    item.creatorId = request.creatorId;
    int bestRarity = 1;
    for (const auto& lot : request.lots) {
        if (const auto* material = registry_.material(lot.materialId))
            bestRarity = std::max(bestRarity, rarityRank(material->rarity));
    }
    item.rarity = rarityName(bestRarity);
    item.fingerprint = fingerprint(batch, request.plan);
    item.instanceId = "crafted_" + item.fingerprint.substr(0, 16);
    item.quality = batch.quality;
    item.traits = batch.traits;
    item.properties = batch.properties;
    item.defects = batch.defects;
    item.processHistory = batch.processHistory;
    const double qualityScore = clamp(fit * 0.6 + control * 0.2 + batch.quality.purity * 0.2, 0.0, 1.0);
    item.qualityGrade = qualityGrade(qualityScore);
    const bool defective = std::find(batch.defects.begin(), batch.defects.end(), "cracked") !=
        batch.defects.end() || std::find(batch.defects.begin(), batch.defects.end(), "brittle") !=
        batch.defects.end();
    item.name = std::string(qualityPrefix(item.qualityGrade, defective)) + schematic.name;

    const auto property = [&batch](const std::string& key) {
        const auto it = batch.properties.find(key);
        return it == batch.properties.end() ? 0.0 : it->second;
    };
    for (const auto& name : family.properties) {
        const auto it = batch.properties.find(name);
        if (it != batch.properties.end()) item.properties[name] = it->second;
    }
    const double rarityPower = [&item]() {
        if (item.rarity == "legendary") return 1.55;
        if (item.rarity == "precious") return 1.32;
        if (item.rarity == "rare") return 1.18;
        if (item.rarity == "uncommon") return 1.08;
        return 1.0;
    }();
    const double tierPower = registry_.itemPower(item.tier) * rarityPower;
    const double durabilityPower = std::pow(tierPower, 0.85);
    if (family.category == "consumable") {
        item.stats["healing"] = property("potency") * 5.0 * tierPower;
        item.stats["qiRestore"] = property("potency") * 4.0 * tierPower;
        item.stats["stability"] = property("stability");
        item.stats["toxicity"] = property("toxicity");
        item.stats["durationHours"] = property("duration");
    } else if (family.category == "weapon") {
        item.stats["physicalDamage"] = (2.0 + property("edge") * 1.2) * tierPower;
        item.stats["soulDamage"] = property("resonance") * 0.5 * tierPower;
        item.stats["maximumDurability"] = property("durability") * durabilityPower;
        item.stats["runeSlots"] = property("runeCapacity");
    } else if (family.category == "armor") {
        item.stats["physicalDefense"] = (property("toughness") * 0.8 +
            property("hardness") * 0.5) * tierPower;
        item.stats["physicalReductionPercent"] = std::min(0.5,
            property("toughness") * 0.02);
        item.stats["absorptionCap"] = property("durability") * 0.05 * tierPower;
        item.stats["maximumDurability"] = property("durability") * durabilityPower;
    } else {
        item.stats["potency"] = property("potency") * tierPower;
        item.stats["purity"] = property("purity");
    }
    item.maximumDurability = family.baseDurability > 0.0
        ? static_cast<int>(std::round((family.baseDurability + property("durability") * 0.2) *
            durabilityPower))
        : 0;
    item.durability = item.maximumDurability;
    // Authored requirements are tier-0 baselines. Scale them by the same
    // attribute curve that governs realm entry so a realm-N item expects a
    // realm-N cultivator.
    const auto* tierDefinition = registry_.materialTier(item.tier);
    const double attributeScale = tierDefinition
        ? tierDefinition->expectedAttribute / 5.0 : 1.0;
    for (const auto& [attributeId, value] : schematic.attributeRequirements)
        item.attributeRequirements[attributeId] = value * attributeScale;
    const int realmGap = std::max(0, itemTier - request.realmTier);
    if (realmGap > 0) {
        const double penalty = std::pow(0.7, static_cast<double>(realmGap));
        for (auto& [key, value] : item.stats) {
            if (key == "runeSlots" || key == "durationHours") continue;
            value *= penalty;
        }
        item.maximumDurability = std::max(1, static_cast<int>(std::round(
            item.maximumDurability * penalty)));
        item.durability = item.maximumDurability;
        addUnique(item.defects, "realmBacklash");
    }
    return item;
}

core::CraftResult CraftingEngine::evaluate(const core::CraftRequest& request) const {
    core::CraftResult result;
    if (!request.freeCraft && !registry_.schematic(request.schematicId)) {
        result.error = "Unknown schematic: " + request.schematicId;
        return result;
    }
    if (request.domain != "alchemy" && request.domain != "forging") {
        result.error = "Unknown crafting domain: " + request.domain;
        return result;
    }
    if (!buildBatch(request.lots, result.batch, result.error)) return result;
    return evaluateProcessed(request, std::move(result.batch), 0);
}

core::CraftResult CraftingEngine::resume(const core::PausedBatch& paused,
                                         double skillLevel) const {
    core::CraftRequest request;
    request.schematicId = paused.schematicId;
    request.domain = paused.domain;
    request.lots = paused.lots;
    request.plan = paused.plan;
    request.plan.scores = paused.scores;
    request.skillLevel = skillLevel;
    return evaluateProcessed(request, paused.batch, paused.nextOperation);
}

core::CraftResult CraftingEngine::evaluateProcessed(const core::CraftRequest& request,
                                                    core::Batch batch,
                                                    std::size_t startOperation) const {
    core::CraftResult result;
    result.batch = std::move(batch);
    if (request.domain != "alchemy" && request.domain != "forging") {
        result.error = "Unknown crafting domain: " + request.domain;
        return result;
    }
    const auto* selectedSchematic = request.freeCraft
        ? nullptr : registry_.schematic(request.schematicId);
    if (!request.freeCraft && !selectedSchematic) {
        result.error = "Unknown schematic: " + request.schematicId;
        return result;
    }
    // Signature-lineage gate (selected schematic): every required lineage
    // must be present as at least one lot in the batch.
    const auto hasLineage = [this, &request](const std::string& lineage) {
        for (const auto& lot : request.lots) {
            if (const auto* material = registry_.material(lot.materialId))
                if (material->signatureLineage == lineage) return true;
        }
        return false;
    };
    if (!request.freeCraft && selectedSchematic) {
        for (const auto& lineage : selectedSchematic->requiredSignatureLineages) {
            if (!hasLineage(lineage)) {
                result.error = "Missing signature ingredient (" + lineage +
                    ") for " + selectedSchematic->name + ".";
                result.failureReason = result.error;
                return result;
            }
        }
    }
    for (std::size_t index = startOperation; index < request.plan.operations.size(); ++index) {
        const auto& operationId = request.plan.operations[index];
        const auto* process = registry_.process(operationId);
        if (!process) {
            result.error = "Unknown process: " + operationId;
            return result;
        }
        if (process->domain != request.domain) {
            result.error = "Process '" + operationId + "' is not available in domain " + request.domain;
            return result;
        }
        const double amount = index < request.plan.operationAmounts.size()
            ? request.plan.operationAmounts[index] : process->defaultAmount;
        if (!applyOperation(result.batch, *process, amount, request.plan.scores,
            request.skillLevel, result.error))
            return result;
    }
    applyInteractions(result.batch);
    deriveProperties(result.batch);
    clampBudgets(result.batch);
    result.freeCraft = request.freeCraft;
    result.defects = result.batch.defects;
    result.byproducts = result.batch.byproducts;

    const auto amountFitFor = [&](const core::SchematicDefinition& schematic) {
        double amountDistance = 0.0;
        int amountCount = 0;
        for (const auto& [processId, range] : schematic.targetOperationAmounts) {
            double actual = 0.0;
            for (std::size_t index = 0; index < request.plan.operations.size(); ++index) {
                if (request.plan.operations[index] != processId) continue;
                actual = index < request.plan.operationAmounts.size()
                    ? request.plan.operationAmounts[index]
                    : (registry_.process(processId) ? registry_.process(processId)->defaultAmount : 0.0);
                break;
            }
            if (actual < range.minimum) {
                amountDistance += (range.minimum - actual) / std::max(0.001, range.minimum);
            } else if (actual > range.maximum) {
                amountDistance += (actual - range.maximum) / std::max(0.001, range.maximum * 0.25);
            }
            ++amountCount;
        }
        return amountCount > 0 ? clamp(1.0 - amountDistance / amountCount, 0.0, 1.0) : 1.0;
    };

    const core::SchematicDefinition* schematic = selectedSchematic;
    if (request.freeCraft) {
        double bestCombined = -1.0;
        double bestBase = 0.0;
        double bestAmount = 1.0;
        for (const auto& candidate : registry_.schematics()) {
            if (candidate.requiredSkill != request.domain) continue;
            bool lineageMissing = false;
            for (const auto& lineage : candidate.requiredSignatureLineages)
                if (!hasLineage(lineage)) { lineageMissing = true; break; }
            if (lineageMissing) continue;
            // Free craft matches the recipe's material/trait profile first.
            // Absolute property totals depend heavily on batch size, so they
            // refine the generated item rather than deciding whether a known
            // recipe was recognized.
            core::SchematicDefinition matchTarget = candidate;
            matchTarget.targetProperties.clear();
            const double base = fitScore(result.batch, matchTarget);
            const double amountFit = amountFitFor(candidate);
            const double combined = clamp(base * (0.75 + 0.25 * amountFit), 0.0, 1.0);
            if (combined > bestCombined) {
                bestCombined = combined;
                bestBase = base;
                bestAmount = amountFit;
                schematic = &candidate;
            }
        }
        if (!schematic || bestCombined < registry_.balance().freeCraftMatchThreshold) {
            result.valid = true;
            result.success = false;
            result.freeCraft = true;
            result.unknown = true;
            result.outcome = "slag";
            result.failureReason = "No known recipe matched the finished batch";
            result.fit = std::max(0.0, bestCombined);
            result.amountFit = bestAmount;
            result.family = "slag";
            result.fingerprint = fingerprint(result.batch, request.plan);
            core::SchematicDefinition failed;
            failed.id = "free_craft_failed";
            failed.name = "Unstable Mixture";
            failed.family = "slag";
            failed.outputTemplate = "slag";
            failed.difficulty = 0.0;
            failed.requiredSkill = request.domain;
            const auto* slagFamily = registry_.outputFamily("slag");
            if (!slagFamily) {
                result.error = "Slag output family is missing";
                return result;
            }
            result.item = generateItem(result.batch, failed, *slagFamily, request, 0.0, 0.5, 0);
            result.item.name = "Unstable Mixture";
            result.item.baseName = result.item.name;
            result.item.templateId = "slag";
            result.item.stats.clear();
            result.item.stats["value"] = 0.0;
            result.item.matchedSchematicId = failed.id;
            result.item.unidentified = false;
            result.item.qualityGrade = "D";
            return result;
        }
        result.matchedSchematicId = schematic->id;
        result.fit = bestCombined;
        result.amountFit = bestAmount;
        result.unknown = true;
    } else {
        result.matchedSchematicId = schematic->id;
        result.fit = fitScore(result.batch, *schematic);
        result.amountFit = amountFitFor(*schematic);
        if (!schematic->targetOperationAmounts.empty())
            result.fit = clamp(result.fit * (0.75 + 0.25 * result.amountFit), 0.0, 1.0);
    }

    result.fingerprint = fingerprint(result.batch, request.plan);
    double weightedTier = 0.0;
    double tierWeight = 0.0;
    for (const auto& lot : request.lots) {
        if (const auto* material = registry_.material(lot.materialId)) {
            weightedTier += static_cast<double>(material->tier) * lot.quantity;
            tierWeight += lot.quantity;
        }
    }
    const int materialTier = tierWeight > 0.0
        ? static_cast<int>(std::lround(weightedTier / tierWeight)) : schematic->tier;
    // The ingredients determine the actual output band. A high-tier recipe fed
    // low-tier materials produces a correspondingly weaker item, while
    // high-tier materials can raise a lower-tier recipe into a dangerous
    // overreach.
    const int itemTier = materialTier;
    const int realmGap = std::max(0, itemTier - request.realmTier);
    if (realmGap > 0)
        result.fit = clamp(result.fit * std::pow(0.65, static_cast<double>(realmGap)),
            0.0, 1.0);
    const auto* family = registry_.outputFamily(schematic->family);
    if (!family) {
        result.error = "Schematic references an unknown output family: " + schematic->family;
        return result;
    }
    const bool dangerous = request.freeCraft ? false : [&]() {
        for (const auto& [name, range] : schematic->targetProperties) {
            const auto it = result.batch.properties.find(name);
            if (it != result.batch.properties.end() &&
                it->second > range.maximum * registry_.balance().dangerousOvershootScale)
                return true;
        }
        return false;
    }();
    if (dangerous) result.outcome = "dangerous";
    else if (result.fit >= registry_.balance().highFitThreshold) result.outcome = "intended";
    else if (result.fit >= registry_.balance().mediumFitThreshold) result.outcome = "weak";
    else if (result.fit >= registry_.balance().lowFitThreshold) result.outcome = "unstable";
    else result.outcome = "slag";

    double control = request.plan.operations.empty() ? 0.5 : [&]() {
        double total = 0.0;
        for (const auto& operationId : request.plan.operations) {
            const auto* process = registry_.process(operationId);
            if (process) total += operationControl(*process, request.plan.scores, request.skillLevel);
        }
        return total / static_cast<double>(request.plan.operations.size());
    }();
    if (realmGap > 0)
        control *= std::pow(0.7, static_cast<double>(realmGap));

    result.family = result.outcome == "slag" ? "slag" : family->id;
    result.success = result.fit >= registry_.balance().mediumFitThreshold &&
        result.outcome != "dangerous" && result.batch.mass > 0.0;
    if (!result.success)
        result.failureReason = result.outcome == "dangerous"
            ? "The batch overshot a dangerous target range"
            : (realmGap > 0
                ? "The material's realm pressure overwhelms your control"
                : "The batch did not match the schematic closely enough");

    const core::OutputFamilyDefinition* outputFamily = family;
    if (result.outcome == "slag") {
        outputFamily = registry_.outputFamily("slag");
        if (!outputFamily) outputFamily = family;
    }
    result.item = generateItem(result.batch, *schematic, *outputFamily, request, result.fit,
        control, itemTier);
    result.item.baseName = result.item.name;
    result.item.matchedSchematicId = schematic->id;
    if (result.freeCraft && result.success) {
        result.item.unidentified = true;
        result.item.name = "Unknown " + family->name;
    }
    if (result.outcome == "slag") {
        result.item.name = result.freeCraft ? "Unstable Mixture" : "Slag";
        result.item.templateId = "slag";
        result.item.stats.clear();
        result.item.stats["value"] = 0.0;
        result.item.qualityGrade = "D";
        result.item.unidentified = false;
        result.item.baseName = result.item.name;
    }
    result.valid = true;
    return result;
}

} // namespace terra::systems
