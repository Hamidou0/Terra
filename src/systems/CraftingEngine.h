#pragma once

#include "core/Crafting.h"
#include "registry/CraftingRegistry.h"

#include <cstddef>
#include <string>
#include <vector>

namespace terra::systems {

class CraftingEngine {
public:
    explicit CraftingEngine(const registry::CraftingRegistry& registry);

    // Deterministically combines the supplied material lots. Input order does
    // not matter; lots are sorted internally. Returns false for invalid input
    // such as unknown materials, zero/negative quantities, or out-of-range mass.
    bool buildBatch(const std::vector<core::MaterialLot>& lots, core::Batch& batch,
                    std::string& error) const;

    // Applies one operation to the batch. The operation is not applied when it
    // is structurally invalid (unknown id, wrong domain, unmet ordering rule).
    bool applyOperation(core::Batch& batch, const core::ProcessDefinition& process,
                        double amount, const core::ExecutionScores& scores, double skillLevel,
                        std::string& error) const;
    // Compatibility overload using the process's configured default amount.
    bool applyOperation(core::Batch& batch, const core::ProcessDefinition& process,
                        const core::ExecutionScores& scores, double skillLevel,
                        std::string& error) const {
        return applyOperation(batch, process, process.defaultAmount, scores, skillLevel, error);
    }

    // Full deterministic evaluation: combine, process, interact, fit, and
    // generate an output instance. Invalid input returns valid=false.
    core::CraftResult evaluate(const core::CraftRequest& request) const;
    // Resumes a saved batch from its next operation. Already-applied steps are
    // not replayed, so clock time, losses, and output cannot be awarded twice.
    core::CraftResult resume(const core::PausedBatch& paused, double skillLevel) const;

    // Convenience wrapper used by previews. It performs no state mutation and
    // returns the same result evaluate() would return for the same request.
    core::CraftResult preview(const core::CraftRequest& request) const { return evaluate(request); }

    double fitScore(const core::Batch& batch, const core::SchematicDefinition& schematic) const;
    std::string fingerprint(const core::Batch& batch, const core::ProcessPlan& plan) const;
    std::string qualityGrade(double score) const;

private:
    core::CraftResult evaluateProcessed(const core::CraftRequest& request,
                                        core::Batch batch, std::size_t startOperation) const;
    double operationControl(const core::ProcessDefinition& process,
                            const core::ExecutionScores& scores, double skillLevel) const;
    void applyInteractions(core::Batch& batch) const;
    void deriveProperties(core::Batch& batch) const;
    void clampBudgets(core::Batch& batch) const;
    core::CraftedItemInstance generateItem(const core::Batch& batch,
                                           const core::SchematicDefinition& schematic,
                                           const core::OutputFamilyDefinition& family,
                                           const core::CraftRequest& request, double fit,
                                           double control, int itemTier) const;

    const registry::CraftingRegistry& registry_;
};

} // namespace terra::systems
