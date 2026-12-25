#pragma once

#include "core/Crafting.h"
#include "registry/CraftingRegistry.h"

#include <string>
#include <vector>

namespace terra::systems {

struct CraftPreview {
    std::string family;
    double fitEstimate{0.0};
    double fitLower{0.0};
    double fitUpper{1.0};
    double confidence{0.0};
    double predictedDifficulty{0.0};
    std::unordered_map<std::string, std::pair<double, double>> propertyRanges;
    std::vector<std::string> likelyDefects;
    std::vector<std::string> revealedTraits;
};

class CraftingKnowledgeEngine {
public:
    explicit CraftingKnowledgeEngine(const registry::CraftingRegistry& registry);

    // Pure preview. Does not consume materials, advance time, or record
    // discovery. Insight narrows the range; Divine Sense reveals hidden traits.
    CraftPreview preview(const core::Batch& batch, const core::SchematicDefinition& schematic,
                         double fit, double insight, double divineSense) const;

    bool revealsHiddenTraits(double divineSense) const;
    std::vector<std::string> visibleTraitIds(const core::MaterialProfile& material,
                                             double divineSense) const;
    double predictionConfidence(double insight) const;

    bool knowsSchematic(const core::CraftingKnowledgeState& knowledge,
                        const std::string& schematicId) const;
    void discoverSchematic(core::CraftingKnowledgeState& knowledge,
                           const std::string& schematicId) const;
    void observeMaterial(core::CraftingKnowledgeState& knowledge,
                         const core::MaterialProfile& material, double divineSense) const;
    // Expert appraisal: full identification including hidden traits,
    // bypassing the player's Divine Sense gate.
    void observeMaterialFull(core::CraftingKnowledgeState& knowledge,
                             const core::MaterialProfile& material) const;
    // Records a physical encounter. If the relevant broad list is already
    // known, the material is identified immediately.
    void encounterMaterial(core::CraftingKnowledgeState& knowledge,
                           const core::MaterialProfile& material, double divineSense) const;
    // Learns a broad knowledge list and identifies all encountered members.
    void learnKnowledgeList(core::CraftingKnowledgeState& knowledge,
                            const std::string& listId, double divineSense) const;
    bool knowsKnowledgeList(const core::CraftingKnowledgeState& knowledge,
                            const std::string& listId) const;
    bool knowsMaterial(const core::CraftingKnowledgeState& knowledge,
                       const std::string& materialId) const;
    void recordExperiment(core::CraftingKnowledgeState& knowledge,
                          const core::ExperimentRecord& record) const;
    void recordSuccess(core::CraftingKnowledgeState& knowledge,
                       const std::string& schematicId, double focusScore,
                       double quality) const;
    bool autoCraftUnlocked(const core::CraftingKnowledgeState& knowledge,
                           const std::string& schematicId) const;
    double autoCraftFocus(const core::CraftingKnowledgeState& knowledge,
                          const std::string& schematicId) const;
    double autoCraftEfficiency(const core::CraftingKnowledgeState& knowledge,
                               const std::string& schematicId) const;
    void saveCheckpoint(core::CraftingState& crafting) const;
    void restoreCheckpoint(core::CraftingState& crafting) const;

private:
    const registry::CraftingRegistry& registry_;
};

} // namespace terra::systems
