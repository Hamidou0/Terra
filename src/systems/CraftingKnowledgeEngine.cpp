#include "CraftingKnowledgeEngine.h"

#include <algorithm>
#include <cmath>

namespace terra::systems {
namespace {
double clamp(double value, double minimum, double maximum) {
    return std::max(minimum, std::min(maximum, value));
}

void addUnique(std::vector<std::string>& values, const std::string& value) {
    if (std::find(values.begin(), values.end(), value) == values.end()) values.push_back(value);
}
} // namespace

CraftingKnowledgeEngine::CraftingKnowledgeEngine(const registry::CraftingRegistry& registry)
    : registry_(registry) {}

double CraftingKnowledgeEngine::predictionConfidence(double insight) const {
    return clamp(registry_.balance().insightPredictionBase +
        std::max(0.0, insight) * registry_.balance().insightPredictionPerPoint, 0.0, 1.0);
}

bool CraftingKnowledgeEngine::revealsHiddenTraits(double divineSense) const {
    return divineSense * registry_.balance().divineSenseRevealPerPoint >= 0.5;
}

std::vector<std::string> CraftingKnowledgeEngine::visibleTraitIds(
        const core::MaterialProfile& material, double divineSense) const {
    std::vector<std::string> ids;
    double hiddenThreshold = 5.0;
    if (const auto* list = registry_.knowledgeListForMaterial(material))
        hiddenThreshold = list->hiddenTraitDivineSense;
    const bool revealsHidden = divineSense + 1.0e-9 >= hiddenThreshold;
    for (const auto& [id, value] : material.traits) {
        (void)value;
        const auto* definition = registry_.trait(id);
        if (definition && definition->hidden && !revealsHidden) continue;
        ids.push_back(id);
    }
    std::sort(ids.begin(), ids.end());
    return ids;
}

CraftPreview CraftingKnowledgeEngine::preview(const core::Batch& batch,
        const core::SchematicDefinition& schematic, double fit, double insight,
        double divineSense) const {
    CraftPreview preview;
    preview.family = schematic.family;
    preview.fitEstimate = clamp(fit, 0.0, 1.0);
    const double confidence = predictionConfidence(insight);
    preview.confidence = confidence;
    const double width = std::max(registry_.balance().insightMinimumRange,
        0.45 - confidence * 0.40);
    preview.fitLower = clamp(fit - width * 0.5, 0.0, 1.0);
    preview.fitUpper = clamp(fit + width * 0.5, 0.0, 1.0);
    preview.predictedDifficulty = schematic.difficulty;

    const auto addRange = [&](const std::string& name, double value) {
        preview.propertyRanges[name] = {std::max(0.0, value - width), value + width};
    };
    for (const auto& [name, range] : schematic.targetProperties) {
        (void)range;
        const auto it = batch.properties.find(name);
        addRange(name, it == batch.properties.end() ? 0.0 : it->second);
    }
    for (const auto& [name, range] : schematic.targetTraits) {
        (void)range;
        const auto it = batch.traits.find(name);
        addRange(name, it == batch.traits.end() ? 0.0 : it->second);
    }
    if (batch.quality.contamination > registry_.balance().defectContaminationThreshold)
        preview.likelyDefects.push_back("impure");
    if (batch.traits.contains("volatility") &&
        batch.traits.at("volatility") > registry_.balance().defectVolatilityThreshold)
        preview.likelyDefects.push_back("volatile");
    for (const auto& defect : batch.defects) addUnique(preview.likelyDefects, defect);

    if (revealsHiddenTraits(divineSense)) {
        for (const auto& [id, value] : batch.traits) {
            (void)value;
            const auto* definition = registry_.trait(id);
            if (definition && definition->hidden) preview.revealedTraits.push_back(id);
        }
        std::sort(preview.revealedTraits.begin(), preview.revealedTraits.end());
    }
    return preview;
}

bool CraftingKnowledgeEngine::knowsSchematic(const core::CraftingKnowledgeState& knowledge,
                                             const std::string& schematicId) const {
    return std::find(knowledge.discoveredSchematics.begin(), knowledge.discoveredSchematics.end(),
        schematicId) != knowledge.discoveredSchematics.end();
}

void CraftingKnowledgeEngine::discoverSchematic(core::CraftingKnowledgeState& knowledge,
                                                const std::string& schematicId) const {
    if (schematicId.empty()) return;
    addUnique(knowledge.discoveredSchematics, schematicId);
}

void CraftingKnowledgeEngine::observeMaterial(core::CraftingKnowledgeState& knowledge,
        const core::MaterialProfile& material, double divineSense) const {
    addUnique(knowledge.encounteredMaterials, material.id);
    addUnique(knowledge.knownMaterials, material.id);
    for (const auto& traitId : visibleTraitIds(material, divineSense))
        addUnique(knowledge.observedMaterialTraits, material.id + ":" + traitId);
}

void CraftingKnowledgeEngine::observeMaterialFull(core::CraftingKnowledgeState& knowledge,
        const core::MaterialProfile& material) const {
    addUnique(knowledge.encounteredMaterials, material.id);
    addUnique(knowledge.knownMaterials, material.id);
    std::vector<std::string> ids;
    for (const auto& [id, value] : material.traits) {
        (void)value;
        ids.push_back(id);
    }
    std::sort(ids.begin(), ids.end());
    for (const auto& traitId : ids)
        addUnique(knowledge.observedMaterialTraits, material.id + ":" + traitId);
}

void CraftingKnowledgeEngine::encounterMaterial(core::CraftingKnowledgeState& knowledge,
        const core::MaterialProfile& material, double divineSense) const {
    addUnique(knowledge.encounteredMaterials, material.id);
    if (knowsKnowledgeList(knowledge, material.knowledgeListId))
        observeMaterial(knowledge, material, divineSense);
}

void CraftingKnowledgeEngine::learnKnowledgeList(core::CraftingKnowledgeState& knowledge,
        const std::string& listId, double divineSense) const {
    if (listId.empty()) return;
    addUnique(knowledge.learnedKnowledgeLists, listId);
    for (const auto& material : registry_.materials()) {
        if (material.knowledgeListId != listId) continue;
        const bool encountered = std::find(knowledge.encounteredMaterials.begin(),
            knowledge.encounteredMaterials.end(), material.id) !=
            knowledge.encounteredMaterials.end();
        if (encountered) observeMaterial(knowledge, material, divineSense);
    }
}

bool CraftingKnowledgeEngine::knowsKnowledgeList(const core::CraftingKnowledgeState& knowledge,
        const std::string& listId) const {
    return std::find(knowledge.learnedKnowledgeLists.begin(),
        knowledge.learnedKnowledgeLists.end(), listId) != knowledge.learnedKnowledgeLists.end();
}

bool CraftingKnowledgeEngine::knowsMaterial(const core::CraftingKnowledgeState& knowledge,
        const std::string& materialId) const {
    return std::find(knowledge.knownMaterials.begin(), knowledge.knownMaterials.end(),
        materialId) != knowledge.knownMaterials.end();
}

void CraftingKnowledgeEngine::recordExperiment(core::CraftingKnowledgeState& knowledge,
                                               const core::ExperimentRecord& record) const {
    for (const auto& existing : knowledge.experiments) {
        if (existing.schematicId == record.schematicId &&
            existing.fingerprint == record.fingerprint)
            return;
    }
    knowledge.experiments.push_back(record);
}

void CraftingKnowledgeEngine::recordSuccess(core::CraftingKnowledgeState& knowledge,
        const std::string& schematicId, double focusScore, double quality) const {
    auto& progress = knowledge.autoCraft[schematicId];
    const int previous = progress.successes;
    ++progress.successes;
    progress.averageFocus = (progress.averageFocus * previous + clamp(focusScore, 0.0, 1.0)) /
        progress.successes;
    progress.averageQuality = (progress.averageQuality * previous + clamp(quality, 0.0, 1.0)) /
        progress.successes;
    if (progress.successes >= static_cast<int>(registry_.balance().autoCraftSuccessesRequired)) {
        if (!progress.unlocked) {
            progress.unlocked = true;
            progress.efficiency = 0.0;
        } else {
            progress.efficiency = std::min(registry_.balance().autoCraftMaximumEfficiency,
                progress.efficiency + registry_.balance().autoCraftEfficiencyBonus);
        }
    }
    discoverSchematic(knowledge, schematicId);
}

bool CraftingKnowledgeEngine::autoCraftUnlocked(const core::CraftingKnowledgeState& knowledge,
        const std::string& schematicId) const {
    const auto it = knowledge.autoCraft.find(schematicId);
    return it != knowledge.autoCraft.end() && it->second.unlocked;
}

double CraftingKnowledgeEngine::autoCraftFocus(const core::CraftingKnowledgeState& knowledge,
        const std::string& schematicId) const {
    const auto it = knowledge.autoCraft.find(schematicId);
    if (it == knowledge.autoCraft.end()) return 0.0;
    return clamp(it->second.averageFocus + it->second.efficiency, 0.0, 1.0);
}

double CraftingKnowledgeEngine::autoCraftEfficiency(const core::CraftingKnowledgeState& knowledge,
        const std::string& schematicId) const {
    const auto it = knowledge.autoCraft.find(schematicId);
    return it == knowledge.autoCraft.end() ? 0.0 : it->second.efficiency;
}

void CraftingKnowledgeEngine::saveCheckpoint(core::CraftingState& crafting) const {
    crafting.checkpointKnowledge = crafting.knowledge;
}

void CraftingKnowledgeEngine::restoreCheckpoint(core::CraftingState& crafting) const {
    crafting.knowledge = crafting.checkpointKnowledge;
}

} // namespace terra::systems
