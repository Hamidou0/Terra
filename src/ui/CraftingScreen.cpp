#include "CraftingScreen.h"

#include "Theme.h"
#include <imgui.h>
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdio>

namespace terra::ui {

namespace {
std::string flight(const std::string& value) {
    return value.empty() ? "-" : value;
}
}

core::CraftRequest CraftingScreen::buildRequest(const app::GameSession& session) const {
    core::CraftRequest request;
    const auto& schematics = session.data().crafting().schematics();
    const char* domain = domainIndex_ == 0 ? "alchemy" : "forging";
    request.domain = domain;
    std::vector<const core::SchematicDefinition*> filtered;
    for (const auto& schematic : schematics)
        if (schematic.requiredSkill == domain) filtered.push_back(&schematic);
    if (!filtered.empty()) {
        const int index = std::clamp(schematicIndex_, 0, static_cast<int>(filtered.size()) - 1);
        request.schematicId = filtered[static_cast<std::size_t>(index)]->id;
    }
    for (const auto& material : session.data().crafting().materials()) {
        const auto it = quantities_.find(material.id);
        if (it != quantities_.end() && it->second > 0)
            request.lots.push_back({material.id, static_cast<double>(it->second)});
    }
    request.plan.operations = operations_;
    request.plan.operationAmounts.clear();
    for (std::size_t index = 0; index < operations_.size(); ++index) {
        const auto* process = session.data().crafting().process(operations_[index]);
        const double fallback = process ? process->defaultAmount : 1.0;
        request.plan.operationAmounts.push_back(index < operationAmounts_.size()
            ? static_cast<double>(operationAmounts_[index]) : fallback);
    }
    request.plan.scores = scores_;
    request.creatorId = session.character().name;
    request.skillLevel = request.domain == "forging"
        ? std::max(1, session.state().crafting.knowledge.forgingLevel)
        : std::max(1, session.state().crafting.knowledge.alchemyLevel);
    request.insight = core::effectiveAttributeValue(session.character(), "insight");
    request.divineSense = core::effectiveAttributeValue(session.character(), "divine_sense");
    request.qiControl = core::effectiveAttributeValue(session.character(), "qi_control");
    const auto fire = session.character().affinities.find("fire");
    request.fireAffinity = fire == session.character().affinities.end()
        ? 1.0 : std::max(0.1, fire->second.currentValue);
    return request;
}

void CraftingScreen::drawMaterialPicker(app::GameSession& session) {
    const auto& materials = session.data().crafting().materials();
    const auto& inventory = session.character().inventory;
    if (!ImGui::BeginTable("crafting-materials", 5,
        ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp)) return;
    ImGui::TableSetupColumn("Material");
    ImGui::TableSetupColumn("Owned");
    ImGui::TableSetupColumn("Use");
    ImGui::TableSetupColumn("Composition");
    ImGui::TableSetupColumn("Traits");
    ImGui::TableHeadersRow();
    for (const auto& material : materials) {
        int owned = 0;
        for (const auto& stack : inventory.stacks)
            if (stack.itemId == material.id) owned += stack.quantity;
        int& quantity = quantities_[material.id];
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::TextUnformatted(material.name.c_str());
        if (ImGui::IsItemHovered()) {
            ImGui::BeginTooltip();
            ImGui::TextUnformatted(material.description.c_str());
            ImGui::Text("Potency %.2f | Spiritual %.2f | Mass %.2f",
                material.potency, material.spiritualDensity, material.mass);
            ImGui::EndTooltip();
        }
        ImGui::TableNextColumn();
        ImGui::Text("%d", owned);
        ImGui::TableNextColumn();
        ImGui::SetNextItemWidth(90.0f);
        quantity = std::clamp(quantity, 0, owned);
        ImGui::InputInt(("##qty-" + material.id).c_str(), &quantity, 1, 5);
        quantity = std::clamp(quantity, 0, owned);
        ImGui::TableNextColumn();
        std::string composition;
        for (const auto& [category, share] : material.composition) {
            if (!composition.empty()) composition += ", ";
            composition += category + " " + std::to_string(static_cast<int>(share * 100.0)) + "%";
        }
        ImGui::TextWrapped("%s", composition.c_str());
        ImGui::TableNextColumn();
        std::string traits;
        for (const auto& [trait, value] : material.traits) {
            if (!traits.empty()) traits += ", ";
            traits += trait + " " + std::to_string(static_cast<int>(value * 10.0) / 10.0);
        }
        ImGui::TextWrapped("%s", traits.c_str());
    }
    ImGui::EndTable();
}

void CraftingScreen::drawProcessPlanner(app::GameSession& session) {
    const std::string domain = domainIndex_ == 0 ? "alchemy" : "forging";
    const core::SchematicDefinition* selectedSchematic = nullptr;
    {
        std::vector<const core::SchematicDefinition*> filtered;
        for (const auto& schematic : session.data().crafting().schematics())
            if (schematic.requiredSkill == domain) filtered.push_back(&schematic);
        if (!filtered.empty()) {
            const int index = std::clamp(schematicIndex_, 0, static_cast<int>(filtered.size()) - 1);
            selectedSchematic = filtered[static_cast<std::size_t>(index)];
        }
    }
    ImGui::Text("Process plan");
    ImGui::SameLine();
    if (ImGui::SmallButton("Clear")) {
        operations_.clear();
        operationAmounts_.clear();
    }
    if (ImGui::BeginTable("process-available", 2,
        ImGuiTableFlags_Borders | ImGuiTableFlags_SizingStretchSame)) {
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::TextDisabled("Available");
        for (const auto& process : session.data().crafting().processes()) {
            if (process.domain != domain) continue;
            if (ImGui::Button((process.name + "##add-" + process.id).c_str())) {
                operations_.push_back(process.id);
                operationAmounts_.push_back(static_cast<int>(std::lround(process.defaultAmount)));
            }
            if (ImGui::IsItemHovered()) {
                ImGui::BeginTooltip();
                ImGui::Text("%.2f h | %s | %s", process.timeHours,
                    flight(process.attribute).c_str(), flight(process.kind).c_str());
                ImGui::Text("Amount %.0f..%.0f, default %.0f", process.minimumAmount,
                    process.maximumAmount, process.defaultAmount);
                ImGui::EndTooltip();
            }
        }
        ImGui::TableNextColumn();
        ImGui::TextDisabled("Selected order and amount");
        for (std::size_t index = 0; index < operations_.size(); ++index) {
            const auto* process = session.data().crafting().process(operations_[index]);
            if (operationAmounts_.size() <= index)
                operationAmounts_.resize(index + 1,
                    process ? static_cast<int>(std::lround(process->defaultAmount)) : 1);
            ImGui::PushID(static_cast<int>(index));
            ImGui::Text("%zu. %s", index + 1, process ? process->name.c_str() : operations_[index].c_str());
            if (process) {
                ImGui::SameLine();
                ImGui::SetNextItemWidth(110.0f);
                int amount = std::clamp(operationAmounts_[index],
                    static_cast<int>(std::lround(process->minimumAmount)),
                    static_cast<int>(std::lround(process->maximumAmount)));
                if (ImGui::InputInt(("##amount-" + process->id).c_str(), &amount, 1, 10))
                    operationAmounts_[index] = amount;
                operationAmounts_[index] = std::clamp(operationAmounts_[index],
                    static_cast<int>(std::lround(process->minimumAmount)),
                    static_cast<int>(std::lround(process->maximumAmount)));
                if (ImGui::IsItemHovered())
                    ImGui::SetTooltip("Range %.0f..%.0f", process->minimumAmount,
                        process->maximumAmount);
                if (selectedSchematic) {
                    const auto target = selectedSchematic->targetOperationAmounts.find(process->id);
                    if (target != selectedSchematic->targetOperationAmounts.end())
                        ImGui::SameLine(),
                        ImGui::TextColored(ImVec4(0.82f, 0.65f, 0.29f, 1.0f),
                            "target %.0f..%.0f", target->second.minimum, target->second.maximum);
                }
            }
            ImGui::SameLine();
            if (ImGui::SmallButton("Up") && index > 0) {
                std::swap(operations_[index], operations_[index - 1]);
                std::swap(operationAmounts_[index], operationAmounts_[index - 1]);
            }
            ImGui::SameLine();
            if (ImGui::SmallButton("X")) {
                operations_.erase(operations_.begin() + static_cast<std::ptrdiff_t>(index));
                operationAmounts_.erase(operationAmounts_.begin() + static_cast<std::ptrdiff_t>(index));
                ImGui::PopID();
                break;
            }
            ImGui::PopID();
        }
    }
    ImGui::EndTable();
    ImGui::Text("Execution scores");
    ImGui::TextDisabled("These simulate minigame control: accuracy, timing, stability, precision, "
        "Qi binding, and overwork. Process amounts above are separate recipe quantities.");
    const auto slider = [](const char* label, double& value) {
        float temporary = static_cast<float>(value);
        ImGui::SetNextItemWidth(180.0f);
        if (ImGui::SliderFloat(label, &temporary, 0.0f, 1.0f)) value = temporary;
    };
    slider("Accuracy", scores_.accuracy);
    ImGui::SameLine();
    slider("Timing", scores_.timing);
    ImGui::SameLine();
    slider("Stability", scores_.stability);
    slider("Precision", scores_.precision);
    ImGui::SameLine();
    slider("Qi binding", scores_.qiBinding);
    ImGui::SameLine();
    slider("Overwork", scores_.overwork);
}

void CraftingScreen::drawResult(app::GameSession& session) {
    const core::CraftResult& result = hasResult_ ? lastResult_ : preview_;
    const bool has = hasResult_ || hasPreview_;
    if (!has) {
        ImGui::TextDisabled("Select materials and a process plan, then preview or craft.");
        return;
    }
    if (!result.valid) {
        ImGui::TextColored(ImVec4(0.9f, 0.45f, 0.35f, 1.0f), "Invalid: %s", result.error.c_str());
        return;
    }
    ImGui::Text("Family: %s | Outcome: %s | Fit %.2f | Amount fit %.2f",
        result.family.c_str(), result.outcome.c_str(), result.fit, result.amountFit);
    ImGui::Text("Output: %s (%s)", result.item.name.c_str(), result.item.qualityGrade.c_str());
    if (!result.failureReason.empty())
        ImGui::TextColored(ImVec4(0.9f, 0.65f, 0.35f, 1.0f), "%s", result.failureReason.c_str());
    if (!result.defects.empty()) {
        std::string defects;
        for (const auto& defect : result.defects) {
            if (!defects.empty()) defects += ", ";
            defects += defect;
        }
        ImGui::Text("Defects: %s", defects.c_str());
    }
    if (!result.byproducts.empty()) {
        std::string byproducts;
        for (const auto& byproduct : result.byproducts) {
            if (!byproducts.empty()) byproducts += ", ";
            byproducts += byproduct;
        }
        ImGui::Text("Byproducts: %s", byproducts.c_str());
    }
    if (ImGui::BeginTable("craft-result-stats", 2,
        ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg)) {
        ImGui::TableSetupColumn("Property");
        ImGui::TableSetupColumn("Value");
        ImGui::TableHeadersRow();
        for (const auto& [key, value] : result.item.stats) {
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(key.c_str());
            ImGui::TableNextColumn();
            ImGui::Text("%.2f", value);
        }
        ImGui::EndTable();
    }
    (void)session;
}

void CraftingScreen::draw(app::GameSession& session, app::AppScreen& screen) {
    if (!session.hasCharacter()) {
        screen = app::AppScreen::MainMenu;
        return;
    }
    beginMainScreen("Crafting");
    if (ImGui::Button("Character")) screen = app::AppScreen::CharacterSheet;
    ImGui::SameLine();
    if (ImGui::Button("Inventory")) screen = app::AppScreen::Inventory;
    ImGui::SameLine();
    if (ImGui::Button("Cultivation")) screen = app::AppScreen::Cultivation;
    ImGui::SameLine();
    if (ImGui::Button("World")) screen = app::AppScreen::World;
    ImGui::SameLine();
    if (ImGui::Button("Main Menu")) screen = app::AppScreen::MainMenu;
    ImGui::Separator();
    beginScrollableContent("crafting-content");

    ImGui::Text("Domain");
    ImGui::SameLine();
    ImGui::RadioButton("Alchemy", &domainIndex_, 0);
    ImGui::SameLine();
    ImGui::RadioButton("Forging", &domainIndex_, 1);
    schematicIndex_ = std::max(0, schematicIndex_);
    const std::string domain = domainIndex_ == 0 ? "alchemy" : "forging";
    std::vector<const core::SchematicDefinition*> filtered;
    for (const auto& schematic : session.data().crafting().schematics())
        if (schematic.requiredSkill == domain) filtered.push_back(&schematic);
    if (!filtered.empty()) {
        schematicIndex_ = std::clamp(schematicIndex_, 0, static_cast<int>(filtered.size()) - 1);
        std::vector<const char*> names;
        for (const auto* schematic : filtered) names.push_back(schematic->name.c_str());
        ImGui::SetNextItemWidth(320.0f);
        ImGui::Combo("Schematic", &schematicIndex_, names.data(), static_cast<int>(names.size()));
        const auto& schematic = *filtered[static_cast<std::size_t>(schematicIndex_)];
        ImGui::SameLine();
        ImGui::TextDisabled("Difficulty %.0f | Level %d", schematic.difficulty,
            schematic.requiredLevel);
    }
    ImGui::Separator();
    drawMaterialPicker(session);
    ImGui::Separator();
    drawProcessPlanner(session);
    ImGui::Separator();
    if (ImGui::Button("Preview")) {
        const core::CraftRequest request = buildRequest(session);
        preview_ = session.previewCraft(request);
        hasPreview_ = true;
        hasResult_ = false;
    }
    ImGui::SameLine();
    if (ImGui::Button("Craft")) {
        const core::CraftRequest request = buildRequest(session);
        lastResult_ = session.craft(request);
        hasResult_ = true;
        hasPreview_ = false;
        session.setStatus(lastResult_.valid
            ? (lastResult_.success ? "Crafted " + lastResult_.item.name
                                   : "Crafting failed: " + lastResult_.failureReason)
            : lastResult_.error);
    }
    ImGui::SameLine();
    ImGui::TextDisabled("%s", session.status().c_str());
    ImGui::Separator();
    drawResult(session);
    ImGui::Separator();
    const auto& knowledge = session.state().crafting.knowledge;
    ImGui::Text("Knowledge: %d schematic(s), %d experiment(s)",
        static_cast<int>(knowledge.discoveredSchematics.size()),
        static_cast<int>(knowledge.experiments.size()));
    if (ImGui::Button("Save knowledge checkpoint"))
        session.execute({core::CommandType::SaveCraftCheckpoint});
    ImGui::SameLine();
    if (ImGui::Button("Restore checkpoint"))
        session.execute({core::CommandType::RestoreCraftCheckpoint});
    for (const auto& [schematicId, progress] : knowledge.autoCraft) {
        if (!progress.unlocked) continue;
        ImGui::TextDisabled("Auto-craft %s: %.2f focus, +%.0f%% efficiency",
            schematicId.c_str(), progress.averageFocus, progress.efficiency * 100.0);
    }
    endScrollableContent();
    ImGui::End();
}

} // namespace terra::ui
