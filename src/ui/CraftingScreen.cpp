#include "CraftingScreen.h"

#include "ItemFilter.h"
#include "RecipePanel.h"
#include "Theme.h"
#include "components/Modal.h"
#include "components/Panel.h"
#include "components/Widgets.h"
#include <imgui.h>
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <sstream>

namespace terra::ui {

namespace {
std::string flight(const std::string& value) {
    return value.empty() ? "-" : value;
}

bool contains(const std::vector<std::string>& values, const std::string& value) {
    return std::find(values.begin(), values.end(), value) != values.end();
}

bool recipeKnown(const app::GameSession& session, const std::string& schematicId) {
    const auto& knowledge = session.state().crafting.knowledge;
    return contains(knowledge.discoveredSchematics, schematicId) ||
        contains(session.data().crafting().balance().starterSchematicIds, schematicId);
}

const char* detailName(int level) {
    if (level <= 0) return "Sparse";
    if (level == 1) return "Partial";
    return "Full";
}

std::string lowercase(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(),
        [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return value;
}

std::unordered_map<std::string, double> characterAttributes(const app::GameSession& session) {
    std::unordered_map<std::string, double> attributes;
    for (const auto& definition : session.data().attributes())
        attributes[definition.id] =
            core::effectiveAttributeValue(session.character(), definition.id);
    return attributes;
}

std::unordered_map<std::string, double> scaledRecipeRequirements(
        const app::GameSession& session, const core::SchematicDefinition* schematic) {
    std::unordered_map<std::string, double> requirements;
    if (!schematic) return requirements;
    double scale = 1.0;
    if (const auto* tier = session.data().crafting().materialTier(schematic->tier))
        scale = tier->expectedAttribute / 5.0;
    for (const auto& [attributeId, value] : schematic->attributeRequirements)
        requirements[attributeId] = value * scale;
    return requirements;
}
}

std::string CraftingScreen::requestSignature(const app::GameSession& session) const {
    std::ostringstream source;
    source << (domainIndex_ == 0 ? "alchemy" : "forging") << '|' << (freeCraft_ ? 1 : 0)
           << '|' << schematicIndex_;
    for (const auto& [id, quantity] : quantities_) source << '|' << id << ':' << quantity;
    for (const auto& [id, placement] : placements_) source << "|place:" << id << ':' << placement;
    for (std::size_t index = 0; index < operations_.size(); ++index) {
        source << '|' << operations_[index] << ':'
               << (index < operationAmounts_.size() ? operationAmounts_[index] : 0);
    }
    (void)session;
    return source.str();
}

void CraftingScreen::resetMinigame() {
    minigameActive_ = false;
    minigameReady_ = false;
    minigameFailed_ = false;
    minigamePopupOpen_ = false;
    minigamePhase_ = 0;
    minigameTime_ = 0.0;
    focusTime_ = 0.0;
    marker_ = 0.0;
    markerDirection_ = 1.0;
    hammerHits_ = 0;
    hammerAttempts_ = 0;
    smeltScore_ = 0.0;
    quenchScore_ = 0.0;
    channelScore_ = 0.0;
    quenchMediumIndex_ = 0;
    quenchControl_ = 0.5;
    runeEssence_ = 1.0;
    runeResonance_ = 5.0;
    lastQuenchLock_ = 0.0;
    lastRuneIntegrity_ = 0.0;
    lastQuenchCracked_ = false;
    lastRuneBound_ = false;
    lastRuneFractured_ = false;
    lastRuneReason_.clear();
    scores_ = {};
    minigameMessage_.clear();
    minigameChallengeText_.clear();
    minigameChallenge_ = {};
    minigameRequirements_.clear();
}

void CraftingScreen::loseMinigameMaterials(app::GameSession& session) {
    const core::CraftRequest request = buildRequest(session);
    std::string lossMessage;
    session.consumeCraftingMaterials(request.lots, lossMessage);
    for (auto& [id, quantity] : quantities_) {
        (void)id;
        quantity = 0;
    }
    // Keep the current state from being reset by the changed material signature
    // so the failure and loss message stays visible.
    minigameSignature_ = requestSignature(session);
    if (!lossMessage.empty()) {
        if (!minigameMessage_.empty()) minigameMessage_ += " ";
        minigameMessage_ += lossMessage;
    }
}

core::CraftRequest CraftingScreen::buildRequest(const app::GameSession& session) const {
    core::CraftRequest request;
    const std::string domain = domainIndex_ == 0 ? "alchemy" : "forging";
    request.domain = domain;
    std::vector<const core::SchematicDefinition*> filtered;
    for (const auto& schematic : session.data().crafting().schematics())
        if (schematic.requiredSkill == domain && recipeKnown(session, schematic.id))
            filtered.push_back(&schematic);
    request.freeCraft = freeCraft_ || filtered.empty();
    if (!request.freeCraft) {
        const int index = std::clamp(schematicIndex_, 0, static_cast<int>(filtered.size()) - 1);
        request.schematicId = filtered[static_cast<std::size_t>(index)]->id;
    }
    for (const auto& material : session.data().crafting().materials()) {
        const auto it = quantities_.find(material.id);
        if (it != quantities_.end() && it->second > 0) {
            core::MaterialLot lot;
            lot.materialId = material.id;
            lot.quantity = static_cast<double>(it->second);
            const auto placementIt = placements_.find(material.id);
            lot.placement = placementIt == placements_.end()
                ? 5000.0 : static_cast<double>(placementIt->second);
            request.lots.push_back(lot);
        }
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
    request.realmTier = session.realmTier();
    return request;
}

void CraftingScreen::drawMaterialPicker(app::GameSession& session) {
    session.recordEncounteredMaterials();
    const auto& materials = session.data().crafting().materials();
    const auto& inventory = session.character().inventory;
    auto& activity = session.state().activity;
    if (activity.active && activity.kind == core::ActivityKind::MaterialStudy) {
        ImGui::TextColored(tokens::Gold500, "Studying knowledge");
        ImGui::SameLine();
        ImGui::TextDisabled("%d / %d h", activity.completedHours, activity.totalHours);
        const float progress = activity.totalHours > 0
            ? static_cast<float>(activity.completedHours) /
              static_cast<float>(activity.totalHours) : 0.0f;
        ImGui::ProgressBar(progress, ImVec2(-1.0f, 0.0f));
        if (ImGui::Button("Study 8 h##knowledge")) {
            core::Command command;
            command.type = core::CommandType::AdvanceActivity;
            command.amount = 8.0;
            const auto result = session.execute(command);
            session.setStatus(result.message);
        }
        ImGui::SameLine();
        if (ImGui::Button("Complete study")) {
            core::Command command;
            command.type = core::CommandType::AdvanceActivity;
            command.amount = 0.0;
            const auto result = session.execute(command);
            session.setStatus(result.message);
        }
        ImGui::SameLine();
        if (ImGui::Button("Stop study")) {
            core::Command command;
            command.type = core::CommandType::StopActivity;
            const auto result = session.execute(command);
            session.setStatus(result.message);
        }
        ImGui::Separator();
    }
    ImGui::Text("Materials");
    drawItemFilterBar(materialItemFilter_, session.items().items(), "mat");
    ImGui::Checkbox("Owned only", &ownedOnly_);
    ImGui::SameLine();
    ImGui::Checkbox("Show known properties", &showMaterialProperties_);
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip(
            "Composition and traits appear only for materials you have learned through a knowledge list, teacher, or direct study.");
    ImGui::SameLine();
    if (ImGui::Button("Clear materials")) quantities_.clear();
    const std::string search = lowercase(materialItemFilter_.search);
    const std::string selectedCategory = materialItemFilter_.category == "All"
        ? std::string{} : materialItemFilter_.category;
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
        const bool known = session.isMaterialKnown(material.id);
        const std::string displayName = session.materialDisplayName(material.id);
        const std::string shownName = displayName.empty() ? material.name : displayName;
        const auto filterItemIt = session.items().items().find(material.id);
        if (filterItemIt != session.items().items().end() &&
            !itemMatchesFilter(materialItemFilter_, filterItemIt->second,
                session.itemPowerInfo(material.id) ?
                    session.itemPowerInfo(material.id)->powerBand : std::string{})) continue;
        if (filterItemIt == session.items().items().end() &&
            !selectedCategory.empty() && material.category != selectedCategory) continue;
        if (filterItemIt == session.items().items().end() &&
            (material.tier < materialItemFilter_.tierMin ||
             material.tier > materialItemFilter_.tierMax)) continue;
        if (ownedOnly_ && owned <= 0) continue;
        if (!search.empty()) {
            std::string haystack = lowercase(shownName + " " + material.category);
            if (known) haystack += " " + lowercase(material.id + " " + material.description);
            for (const auto& tag : material.tags) haystack += " " + lowercase(tag);
            for (const auto& role : material.roles) haystack += " " + lowercase(role);
            if (haystack.find(search) == std::string::npos) continue;
        }
        int& quantity = quantities_[material.id];
        const auto* knowledgeList = session.data().crafting().knowledgeListForMaterial(material);
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::TextUnformatted(shownName.c_str());
        if (ImGui::IsItemHovered()) {
            ImGui::BeginTooltip();
            if (known) {
                ImGui::TextUnformatted(material.description.c_str());
                ImGui::Text("Tier %d | %s | %s", material.tier,
                    material.rarity.c_str(),
                    knowledgeList ? knowledgeList->name.c_str() : "Unknown list");
                ImGui::Text("Potency %.2f | Spiritual %.2f | Mass %.2f",
                    material.potency, material.spiritualDensity, material.mass);
            } else {
                ImGui::TextDisabled("Unidentified %s material.", material.category.c_str());
                ImGui::TextDisabled("Learn %s to recognize it.",
                    knowledgeList ? knowledgeList->name.c_str() : "the matching knowledge list");
            }
            ImGui::EndTooltip();
        }
        if (!known && owned > 0) {
            ImGui::SameLine();
            if (ImGui::SmallButton(("Study##study-" + material.id).c_str())) {
                std::string message;
                if (session.beginKnowledgeStudy("", material.id, "", message))
                    session.setStatus(message);
                else
                    session.setStatus(message);
            }
        }
        ImGui::TableNextColumn();
        ImGui::Text("%d", owned);
        ImGui::TableNextColumn();
        ImGui::SetNextItemWidth(90.0f);
        quantity = std::clamp(quantity, 0, owned);
        ImGui::InputInt(("##qty-" + material.id).c_str(), &quantity, 1, 5);
        quantity = std::clamp(quantity, 0, owned);
        int& placement = placements_[material.id];
        if (placement <= 0) placement = 5000;
        ImGui::SetNextItemWidth(90.0f);
        ImGui::SliderInt(("##place-" + material.id).c_str(), &placement, 1, 10000);
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("Timeline placement (1-10000): %d", placement);
        ImGui::TableNextColumn();
        if (!showMaterialProperties_ || !known) {
            ImGui::TextDisabled("%s", showMaterialProperties_ ? "Unknown" : "Hidden");
        } else {
            std::string composition;
            for (const auto& [category, share] : material.composition) {
                if (!composition.empty()) composition += ", ";
                composition += category + " " +
                    std::to_string(static_cast<int>(share * 100.0)) + "%";
            }
            ImGui::TextWrapped("%s", composition.c_str());
        }
        ImGui::TableNextColumn();
        if (!showMaterialProperties_ || !known) {
            ImGui::TextDisabled("%s", showMaterialProperties_ ? "Unknown" : "Hidden");
        } else {
            const auto& knowledge = session.state().crafting.knowledge;
            std::string traits;
            for (const auto& [trait, value] : material.traits) {
                const std::string key = material.id + ":" + trait;
                if (std::find(knowledge.observedMaterialTraits.begin(),
                        knowledge.observedMaterialTraits.end(), key) ==
                    knowledge.observedMaterialTraits.end()) continue;
                if (!traits.empty()) traits += ", ";
                traits += trait + " " +
                    std::to_string(static_cast<int>(value * 10.0) / 10.0);
            }
            if (traits.empty()) traits = "No traits observed";
            ImGui::TextWrapped("%s", traits.c_str());
        }
    }
    ImGui::EndTable();
}

void CraftingScreen::drawProcessPlanner(app::GameSession& session, bool revealTargets) {
    const std::string domain = domainIndex_ == 0 ? "alchemy" : "forging";
    const core::SchematicDefinition* selectedSchematic = nullptr;
    {
        std::vector<const core::SchematicDefinition*> filtered;
        for (const auto& schematic : session.data().crafting().schematics())
            if (schematic.requiredSkill == domain && recipeKnown(session, schematic.id))
                filtered.push_back(&schematic);
        if (!freeCraft_ && !filtered.empty()) {
            const int index = std::clamp(schematicIndex_, 0, static_cast<int>(filtered.size()) - 1);
            selectedSchematic = filtered[static_cast<std::size_t>(index)];
        }
    }
    ImGui::Text("Process plan");
    ImGui::SameLine();
    if (ImGui::SmallButton("Clear process")) {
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
            const bool requiredByRecipe = selectedSchematic &&
                selectedSchematic->targetOperationAmounts.contains(process.id);
            if (requiredByRecipe)
                ImGui::PushStyleColor(ImGuiCol_Button, tokens::Gold700);
            const std::string label = process.name + (requiredByRecipe ? " *" : "") +
                "##add-" + process.id;
            if (ImGui::Button(label.c_str())) {
                operations_.push_back(process.id);
                operationAmounts_.push_back(static_cast<int>(std::lround(process.defaultAmount)));
            }
            if (requiredByRecipe) ImGui::PopStyleColor();
            if (ImGui::IsItemHovered()) {
                ImGui::BeginTooltip();
                ImGui::Text("%.2f h | %s | %s", process.timeHours,
                    flight(process.attribute).c_str(), flight(process.kind).c_str());
                ImGui::Text("Amount %.0f..%.0f, default %.0f", process.minimumAmount,
                    process.maximumAmount, process.defaultAmount);
                if (requiredByRecipe)
                    ImGui::TextColored(tokens::Gold500,
                        "Required by the selected recipe.");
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
            const bool requiredOperation = selectedSchematic && process &&
                selectedSchematic->targetOperationAmounts.contains(process->id);
            if (requiredOperation)
                ImGui::TextColored(tokens::Gold500, "%zu. %s *",
                    index + 1, process->name.c_str());
            else
                ImGui::Text("%zu. %s", index + 1,
                    process ? process->name.c_str() : operations_[index].c_str());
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
                if (selectedSchematic && revealTargets) {
                    const auto target = selectedSchematic->targetOperationAmounts.find(process->id);
                    if (target != selectedSchematic->targetOperationAmounts.end())
                        ImGui::TextColored(tokens::Gold500,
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

    // Full batch timeline: every selected material lot is ordered and editable
    // on the 1..10000 placement axis that orders batch evaluation.
    ImGui::Separator();
    if (ImGui::CollapsingHeader("Batch timeline (placement 1..10000)",
            ImGuiTreeNodeFlags_DefaultOpen)) {
        std::vector<std::pair<int, std::string>> lots;
        for (const auto& material : session.data().crafting().materials()) {
            const auto qtyIt = quantities_.find(material.id);
            if (qtyIt == quantities_.end() || qtyIt->second <= 0) continue;
            const auto placeIt = placements_.find(material.id);
            const int placement = placeIt == placements_.end() ? 5000 : placeIt->second;
            lots.emplace_back(std::clamp(placement, 1, 10000), material.id);
        }
        std::sort(lots.begin(), lots.end());
        if (lots.empty()) {
            ImGui::TextDisabled("Select materials to place them on the timeline.");
        } else {
            if (ImGui::SmallButton("Space evenly##timeline-even")) {
                const int count = static_cast<int>(lots.size());
                for (int index = 0; index < count; ++index) {
                    const int place = std::clamp(static_cast<int>(std::lround(
                        static_cast<double>(index + 1) * 10000.0 /
                        static_cast<double>(count + 1))), 1, 10000);
                    placements_[lots[static_cast<std::size_t>(index)].second] = place;
                    lots[static_cast<std::size_t>(index)].first = place;
                }
            }
            ImGui::SameLine();
            ImGui::TextDisabled("Earlier placements enter the batch first.");
            const ImVec2 barPos = ImGui::GetCursorScreenPos();
            const float barWidth = std::max(80.0f, ImGui::GetContentRegionAvail().x - 16.0f);
            ImGui::InvisibleButton("##timeline-strip", ImVec2(barWidth, 30.0f));
            ImDrawList* draw = ImGui::GetWindowDrawList();
            const float left = barPos.x + 8.0f;
            const float right = left + barWidth - 8.0f;
            const float y = barPos.y + 14.0f;
            draw->AddLine(ImVec2(left, y), ImVec2(right, y),
                IM_COL32(150, 150, 150, 255), 3.0f);
            draw->AddText(ImVec2(left, y + 6.0f), IM_COL32(150, 150, 150, 220), "1");
            draw->AddText(ImVec2(right - 26.0f, y + 6.0f),
                IM_COL32(150, 150, 150, 220), "10000");
            for (const auto& [place, materialId] : lots) {
                const float x = left + static_cast<float>(place - 1) /
                    9999.0f * (right - left);
                const auto* material = session.data().crafting().material(materialId);
                const char* name = material ? material->name.c_str() : materialId.c_str();
                draw->AddTriangleFilled(ImVec2(x, y - 7.0f),
                    ImVec2(x - 5.0f, y + 5.0f), ImVec2(x + 5.0f, y + 5.0f),
                    IM_COL32(232, 184, 75, 255));
                draw->AddText(ImVec2(std::clamp(x - 12.0f, left, right - 60.0f),
                    y - 20.0f), IM_COL32(220, 214, 196, 230), name);
            }
            for (const auto& [place, materialId] : lots) {
                ImGui::PushID(materialId.c_str());
                const auto* material = session.data().crafting().material(materialId);
                ImGui::TextUnformatted(material ? material->name.c_str() : materialId.c_str());
                ImGui::SameLine();
                int value = place;
                ImGui::SetNextItemWidth(210.0f);
                if (ImGui::SliderInt("##timeline-place", &value, 1, 10000))
                    placements_[materialId] = value;
                ImGui::SameLine();
                ImGui::SetNextItemWidth(80.0f);
                if (ImGui::InputInt("##timeline-number", &value, 10, 100))
                    placements_[materialId] = std::clamp(value, 1, 10000);
                ImGui::PopID();
            }
        }
    }
}

void CraftingScreen::startMinigame(app::GameSession& session) {
    const bool alchemy = domainIndex_ == 0;
    const std::string domain = alchemy ? "alchemy" : "forging";
    const core::SchematicDefinition* selected = nullptr;
    {
        std::vector<const core::SchematicDefinition*> filtered;
        for (const auto& schematic : session.data().crafting().schematics())
            if (schematic.requiredSkill == domain && recipeKnown(session, schematic.id))
                filtered.push_back(&schematic);
        if (!freeCraft_ && !filtered.empty()) {
            const int index = std::clamp(schematicIndex_, 0, static_cast<int>(filtered.size()) - 1);
            selected = filtered[static_cast<std::size_t>(index)];
        }
    }
    minigameRequirements_.clear();
    double recipeDifficulty = selected ? selected->difficulty : 20.0;
    if (selected) {
        minigameRequirements_ = scaledRecipeRequirements(session, selected);
    } else {
        const core::CraftResult match = session.previewCraft(buildRequest(session));
        if (const auto* matched = session.data().crafting().schematic(
                match.matchedSchematicId)) {
            minigameRequirements_ = scaledRecipeRequirements(session, matched);
            recipeDifficulty = matched->difficulty;
        }
        if (minigameRequirements_.empty()) {
            int count = 0;
            double totalDifficulty = 0.0;
            for (const auto& schematic : session.data().crafting().schematics()) {
                if (schematic.requiredSkill != domain) continue;
                for (const auto& [id, value] : schematic.attributeRequirements) {
                    minigameRequirements_[id] += value;
                }
                totalDifficulty += schematic.difficulty;
                ++count;
            }
            if (count > 0) {
                for (auto& [id, value] : minigameRequirements_) value /= count;
                recipeDifficulty = totalDifficulty / count;
            }
        }
    }
    const auto attributes = characterAttributes(session);
    minigameChallenge_ = systems::evaluateCraftingChallenge(minigameRequirements_,
        attributes, recipeDifficulty);
    std::string requirementText;
    for (const auto& [id, value] : minigameRequirements_) {
        if (!requirementText.empty()) requirementText += ", ";
        const auto found = attributes.find(id);
        requirementText += id + " " +
            std::to_string(found == attributes.end() ? 0.0 : found->second).substr(0, 4) +
            "/" + std::to_string(value).substr(0, 4);
    }
    minigameChallengeText_ = requirementText;
    if (!requirementText.empty()) minigameChallengeText_ += " | ";
    minigameChallengeText_ += "control x" +
        std::to_string(minigameChallenge_.difficultyScale).substr(0, 4);
    if (minigameChallenge_.nearlyImpossible)
        minigameChallengeText_ += " (nearly impossible)";
    else if (minigameChallenge_.difficultyScale <= 0.5)
        minigameChallengeText_ += " (very easy)";
    minigameActive_ = true;
    minigameReady_ = false;
    minigameFailed_ = false;
    minigamePopupOpen_ = true;
    minigamePhase_ = 0;
    minigameTime_ = 0.0;
    focusTime_ = 0.0;
    marker_ = 0.0;
    markerDirection_ = 1.0;
    hammerHits_ = 0;
    hammerAttempts_ = 0;
    smeltScore_ = 0.0;
    quenchScore_ = 0.0;
    channelScore_ = 0.0;
    quenchMediumIndex_ = 0;
    quenchControl_ = 0.5;
    runeEssence_ = 1.0;
    runeResonance_ = 5.0;
    lastQuenchLock_ = 0.0;
    lastRuneIntegrity_ = 0.0;
    lastQuenchCracked_ = false;
    lastRuneBound_ = false;
    lastRuneFractured_ = false;
    lastRuneReason_.clear();
    minigameMessage_.clear();
}

void CraftingScreen::drawMinigameControls(app::GameSession& session) {
    const std::string signature = requestSignature(session);
    if (signature != minigameSignature_) {
        minigameSignature_ = signature;
        resetMinigame();
    }
    const bool alchemy = domainIndex_ == 0;
    const std::string domain = alchemy ? "alchemy" : "forging";
    const core::SchematicDefinition* selected = nullptr;
    {
        std::vector<const core::SchematicDefinition*> filtered;
        for (const auto& schematic : session.data().crafting().schematics())
            if (schematic.requiredSkill == domain && recipeKnown(session, schematic.id))
                filtered.push_back(&schematic);
        if (!freeCraft_ && !filtered.empty()) {
            const int index = std::clamp(schematicIndex_, 0, static_cast<int>(filtered.size()) - 1);
            selected = filtered[static_cast<std::size_t>(index)];
        }
    }
    if (minigameActive_) {
        ImGui::TextColored(tokens::Gold500,
            "%s in progress...", alchemy ? "Alchemy minigame" : "Forging minigame");
        if (!minigameChallengeText_.empty())
            ImGui::SameLine(), ImGui::TextDisabled("%s", minigameChallengeText_.c_str());
        ImGui::SameLine();
        if (ImGui::SmallButton("Open minigame##craft-minigame-reopen"))
            minigamePopupOpen_ = true;
        return;
    }
    if (!minigameActive_ && !minigameReady_) {
        const bool hasMaterials = std::any_of(quantities_.begin(), quantities_.end(),
            [](const auto& entry) { return entry.second > 0; });
        if (!hasMaterials || operations_.empty()) {
            ImGui::TextDisabled("Select materials and a process plan before starting.");
            return;
        }
        if (ImGui::Button(alchemy ? "Start Alchemy Minigame" : "Start Forging Minigame"))
            startMinigame(session);
        ImGui::SameLine();
        ImGui::TextDisabled("Control scales with the recipe's attribute requirements.");
        const auto selectedRequirements = scaledRecipeRequirements(session, selected);
        if (!selectedRequirements.empty()) {
            ImGui::TextDisabled("Required attributes:");
            for (const auto& [id, value] : selectedRequirements) {
                ImGui::SameLine();
                ImGui::TextDisabled(" %s %.1f", id.c_str(), value);
            }
        }
        return;
    }
    if (minigameReady_) {
        ImGui::TextColored(tokens::Gold500, "%s", minigameMessage_.c_str());
        if (!minigameChallengeText_.empty())
            ImGui::TextDisabled("%s", minigameChallengeText_.c_str());
        if (ImGui::Button("Run minigame again")) resetMinigame();
        return;
    }
}

void CraftingScreen::drawMinigamePopup(app::GameSession& session) {
    if (!minigamePopupOpen_) return;
    const ImVec2 displaySize = ImGui::GetIO().DisplaySize;
    // Fixed-size panel: it opens at the same large dimensions every time
    // (shrunk only when the display itself is too small to fit them).
    const ImVec2 modalSize(
        std::min(1280.0f * uiScale(), std::max(280.0f, displaySize.x - 40.0f)),
        std::min(540.0f * uiScale(), std::max(280.0f, displaySize.y - 40.0f)));
    ImGui::SetNextWindowSize(modalSize, ImGuiCond_Always);
    if (!beginModal("Crafting minigame##modal", minigamePopupOpen_, modalSize)) {
        if (minigameActive_) minigamePopupOpen_ = true;
        return;
    }
    drawMinigame(session);
    if (minigameReady_) {
        ImGui::Separator();
        if (ImGui::Button("Return to workbench")) minigamePopupOpen_ = false;
    }
    endModal();
}

void CraftingScreen::drawMinigame(app::GameSession& session) {
    const std::string signature = requestSignature(session);
    if (signature != minigameSignature_) {
        minigameSignature_ = signature;
        resetMinigame();
    }
    const bool alchemy = domainIndex_ == 0;
    const std::string domain = alchemy ? "alchemy" : "forging";
    const core::SchematicDefinition* selected = nullptr;
    {
        std::vector<const core::SchematicDefinition*> filtered;
        for (const auto& schematic : session.data().crafting().schematics())
            if (schematic.requiredSkill == domain && recipeKnown(session, schematic.id))
                filtered.push_back(&schematic);
        if (!freeCraft_ && !filtered.empty()) {
            const int index = std::clamp(schematicIndex_, 0, static_cast<int>(filtered.size()) - 1);
            selected = filtered[static_cast<std::size_t>(index)];
        }
    }
    (void)selected;
    (void)domain;
    if (!minigameActive_ && !minigameReady_) {
        ImGui::TextDisabled("Start the minigame from the workbench.");
        minigamePopupOpen_ = false;
        return;
    }
    if (minigameReady_) {
        ImGui::TextColored(tokens::Gold500, "%s", minigameMessage_.c_str());
        if (!minigameChallengeText_.empty())
            ImGui::TextDisabled("%s", minigameChallengeText_.c_str());
        ImGui::TextDisabled("Return to the workbench when ready.");
        return;
    }
    if (!minigameChallengeText_.empty())
        ImGui::TextDisabled("%s", minigameChallengeText_.c_str());
    const ImVec2 canvasPosition = ImGui::GetCursorScreenPos();
    const ImVec2 canvasSize(std::max(200.0f, ImGui::GetContentRegionAvail().x), 155.0f);
    ImGui::InvisibleButton("minigame-canvas", canvasSize);
    ImDrawList* draw = ImGui::GetWindowDrawList();
    draw->AddRectFilled(canvasPosition,
        ImVec2(canvasPosition.x + canvasSize.x, canvasPosition.y + canvasSize.y),
        IM_COL32(12, 14, 18, 255));
    const double delta = std::min(0.05, static_cast<double>(ImGui::GetIO().DeltaTime));
    minigameTime_ += delta;

    if (alchemy) {
        const double duration = 6.0;
        const double scale = std::max(0.1, minigameChallenge_.difficultyScale);
        const float radius = std::clamp(58.0f / static_cast<float>(scale), 18.0f,
            std::min(110.0f, canvasSize.y * 0.34f));
        const ImVec2 center(canvasPosition.x + canvasSize.x * 0.5f +
            static_cast<float>(std::sin(minigameTime_ * 1.7 * scale) * canvasSize.x * 0.28),
            canvasPosition.y + canvasSize.y * 0.5f +
            static_cast<float>(std::cos(minigameTime_ * 2.3 * scale) * canvasSize.y * 0.25));
        const ImVec2 mouse = ImGui::GetMousePos();
        const float dx = mouse.x - center.x;
        const float dy = mouse.y - center.y;
        const bool inside = std::sqrt(dx * dx + dy * dy) <= radius;
        if (inside) focusTime_ += delta;
        draw->AddCircle(center, radius, inside ? IM_COL32(120, 220, 160, 255)
                                              : IM_COL32(190, 140, 80, 255), 48, 3.0f);
        draw->AddCircleFilled(center, 5.0f, IM_COL32(230, 210, 150, 255));
        draw->AddCircle(mouse, 6.0f, IM_COL32(220, 220, 220, 255));
        ImGui::ProgressBar(static_cast<float>(std::min(1.0, minigameTime_ / duration)),
            ImVec2(-1.0f, 0.0f));
        if (minigameTime_ >= duration) {
            const double focus = std::clamp(focusTime_ / duration, 0.0, 1.0);
            scores_.accuracy = focus;
            scores_.timing = focus;
            scores_.stability = focus;
            scores_.precision = focus;
            scores_.qiBinding = focus;
            scores_.overwork = 0.0;
            minigameActive_ = false;
            minigameReady_ = true;
            minigameFailed_ = focus < 0.5;
            minigameMessage_ = focus >= 0.5
                ? "Focus " + std::to_string(static_cast<int>(focus * 100.0)) +
                  "% - the cauldron holds."
                : "Focus " + std::to_string(static_cast<int>(focus * 100.0)) +
                  "% - the mixture destabilizes. Run the minigame again.";
            if (minigameFailed_) loseMinigameMaterials(session);
        }
    } else {
        const core::SchematicDefinition* recipe = nullptr;
        std::vector<const core::SchematicDefinition*> filtered;
        for (const auto& schematic : session.data().crafting().schematics())
            if (schematic.requiredSkill == "forging" && recipeKnown(session, schematic.id))
                filtered.push_back(&schematic);
        if (!freeCraft_ && !filtered.empty()) {
            const int index = std::clamp(schematicIndex_, 0, static_cast<int>(filtered.size()) - 1);
            recipe = filtered[static_cast<std::size_t>(index)];
        }
        auto targetRange = [&](const char* processId, double fallbackMin, double fallbackMax) {
            if (recipe) {
                const auto it = recipe->targetOperationAmounts.find(processId);
                if (it != recipe->targetOperationAmounts.end())
                    return std::pair<double, double>{it->second.minimum, it->second.maximum};
            }
            return std::pair<double, double>{fallbackMin, fallbackMax};
        };
        const double scale = std::max(0.1, minigameChallenge_.difficultyScale);
        const double bandScale = std::clamp(1.0 / scale, 0.3, 1.5);
        const auto shrinkBand = [bandScale](double minimum, double maximum) {
            const double center = (minimum + maximum) * 0.5;
            const double half = (maximum - minimum) * 0.5 * bandScale;
            return std::pair<double, double>{center - half, center + half};
        };
        const auto drawBar = [&](double position, double minimum, double maximum,
                                 double targetMin, double targetMax, const char* label) {
            const float left = canvasPosition.x + 20.0f;
            const float right = canvasPosition.x + canvasSize.x - 20.0f;
            const float y = canvasPosition.y + 70.0f;
            draw->AddLine(ImVec2(left, y), ImVec2(right, y), IM_COL32(180, 180, 180, 255), 4.0f);
            const auto xFor = [&](double value) {
                return left + static_cast<float>((value - minimum) / (maximum - minimum)) *
                    (right - left);
            };
            draw->AddRectFilled(ImVec2(xFor(targetMin), y - 12.0f),
                ImVec2(xFor(targetMax), y + 12.0f), IM_COL32(80, 160, 110, 120));
            draw->AddCircleFilled(ImVec2(xFor(position), y), 9.0f, IM_COL32(230, 200, 100, 255));
            draw->AddText(ImVec2(left, y - 36.0f), IM_COL32(220, 220, 220, 255), label);
        };
        if (minigamePhase_ == 0) {
            marker_ += markerDirection_ * delta * 8000.0 * scale;
            if (marker_ > 10000.0) { marker_ = 10000.0; markerDirection_ = -1.0; }
            if (marker_ < 0.0) { marker_ = 0.0; markerDirection_ = 1.0; }
            const auto [rawMin, rawMax] = targetRange("smelt", 6000.0, 7400.0);
            const auto [targetMin, targetMax] = shrinkBand(rawMin, rawMax);
            drawBar(marker_, 0.0, 10000.0, targetMin, targetMax, "Smelt: strike inside the band");
            if (ImGui::Button("Strike smelt")) {
                smeltScore_ = marker_ >= targetMin && marker_ <= targetMax ? 1.0
                    : std::max(0.0, 1.0 - std::abs(marker_ - (targetMin + targetMax) * 0.5) / 5000.0);
                minigamePhase_ = 1;
                marker_ = 0.0;
                markerDirection_ = 1.0;
            }
        } else if (minigamePhase_ == 1) {
            marker_ += markerDirection_ * delta * 90.0 * scale;
            if (marker_ > 100.0) { marker_ = 100.0; markerDirection_ = -1.0; }
            if (marker_ < 0.0) { marker_ = 0.0; markerDirection_ = 1.0; }
            const auto [hammerMin, hammerMax] = shrinkBand(40.0, 60.0);
            drawBar(marker_, 0.0, 100.0, hammerMin, hammerMax,
                "Hammer: hit the impurity band");
            if (ImGui::Button("Hammer")) {
                ++hammerAttempts_;
                if (marker_ >= hammerMin && marker_ <= hammerMax) ++hammerHits_;
                if (hammerAttempts_ >= 5) {
                    minigamePhase_ = 2;
                    marker_ = 0.0;
                    markerDirection_ = 1.0;
                }
            }
            ImGui::SameLine();
            ImGui::TextDisabled("Strikes %d / 5", hammerAttempts_);
        } else if (minigamePhase_ == 3) {
            marker_ += markerDirection_ * delta * 70.0 * scale;
            if (marker_ > 100.0) { marker_ = 100.0; markerDirection_ = -1.0; }
            if (marker_ < 0.0) { marker_ = 0.0; markerDirection_ = 1.0; }
            const auto [channelMin, channelMax] = shrinkBand(45.0, 55.0);
            drawBar(marker_, 0.0, 100.0, channelMin, channelMax,
                "Channel Qi: stop inside the band");
            // Explicit rune-channel controls. Resonance should match the item;
            // essence must fit the capacity opened by the hammer work.
            const double itemResonance = 5.0 + smeltScore_ * 2.0;
            const double capacity = 1.0 + hammerHits_ * 0.4;
            ImGui::TextDisabled("Item resonance %.2f | Rune capacity %.2f | Match resonance and keep essence within capacity.",
                itemResonance, capacity);
            ImGui::SetNextItemWidth(180.0f);
            float runeEssenceValue = static_cast<float>(runeEssence_);
            if (ImGui::SliderFloat("Rune essence##rune-essence", &runeEssenceValue,
                    0.2f, 3.0f, "%.2f"))
                runeEssence_ = runeEssenceValue;
            ImGui::SameLine();
            ImGui::SetNextItemWidth(180.0f);
            float runeResonanceValue = static_cast<float>(runeResonance_);
            if (ImGui::SliderFloat("Rune resonance##rune-resonance", &runeResonanceValue,
                    0.0f, 10.0f, "%.2f"))
                runeResonance_ = runeResonanceValue;
            if (ImGui::Button("Channel Qi")) {
                channelScore_ = marker_ >= channelMin && marker_ <= channelMax ? 1.0
                    : std::max(0.0, 1.0 - std::abs(marker_ - (channelMin + channelMax) * 0.5) / 50.0);
                core::RuneParameters runeParams;
                runeParams.itemResonance = itemResonance;
                runeParams.runeResonance = runeResonance_;
                runeParams.capacity = capacity;
                runeParams.runeEssence = runeEssence_;
                runeParams.qiBinding = std::clamp(channelScore_ * 0.85 +
                    quenchScore_ * 0.15, 0.0, 1.0);
                runeParams.corruption = 0.0;
                runeParams.volatility = std::max(0.0, (5 - hammerHits_) * 0.05);
                const auto runeResult = systems::evaluateRune(runeParams);
                lastRuneIntegrity_ = runeResult.integrity;
                lastRuneBound_ = runeResult.bound;
                lastRuneFractured_ = runeResult.fractured;
                lastRuneReason_ = runeResult.failureReason;
                channelScore_ = runeResult.fractured
                    ? std::max(0.0, runeResult.integrity * 0.35)
                    : (runeResult.bound ? runeResult.integrity
                                        : std::max(0.01, runeResult.integrity * 0.6));
                scores_.qiBinding = channelScore_;
                const double precision = hammerHits_ / 5.0;
                const double overall = (smeltScore_ + precision + quenchScore_ + channelScore_) / 4.0;
                minigameActive_ = false;
                minigameReady_ = true;
                minigameFailed_ = overall < 0.5 || runeResult.fractured;
                minigameMessage_ = "Smelt " +
                    std::to_string(static_cast<int>(smeltScore_ * 100.0)) + "%, hammer " +
                    std::to_string(hammerHits_) + "/5, quench " +
                    std::to_string(static_cast<int>(quenchScore_ * 100.0)) + "%, rune " +
                    std::to_string(static_cast<int>(channelScore_ * 100.0)) + "% (" +
                    (runeResult.bound ? "bound" : "unbound") + ")." +
                    (runeResult.failureReason.empty() ? std::string{}
                        : " " + runeResult.failureReason + ".") +
                    (minigameFailed_ ? " Overall control below 50%; run it again." : "");
                if (minigameFailed_) loseMinigameMaterials(session);
            }
            if (!minigameMessage_.empty() && lastRuneReason_.size() > 0)
                ImGui::TextDisabled("%s", lastRuneReason_.c_str());
        } else {
            marker_ += markerDirection_ * delta * 120.0 * scale;
            if (marker_ > 100.0) { marker_ = 100.0; markerDirection_ = -1.0; }
            if (marker_ < 0.0) { marker_ = 0.0; markerDirection_ = 1.0; }
            const auto [rawMin, rawMax] = targetRange("quench", 30.0, 70.0);
            const auto [targetMin, targetMax] = shrinkBand(rawMin, rawMax);
            drawBar(marker_, 0.0, 100.0, targetMin, targetMax,
                "Quench: stop inside the band");
            static const char* quenchMediums[] = {
                "Water (balanced, compatibility 0.92)",
                "Oil (hardness, compatibility 0.82)",
                "Brine (harsh, compatibility 0.72)"};
            static const double quenchCompatibility[] = {0.92, 0.82, 0.72};
            static const double quenchHardness[] = {0.5, 0.65, 0.75};
            quenchMediumIndex_ = std::clamp(quenchMediumIndex_, 0, 2);
            ImGui::SetNextItemWidth(270.0f);
            ImGui::Combo("Quench medium##quench-medium", &quenchMediumIndex_,
                quenchMediums, IM_ARRAYSIZE(quenchMediums));
            ImGui::SameLine();
            ImGui::SetNextItemWidth(180.0f);
            float quenchControlValue = static_cast<float>(quenchControl_);
            if (ImGui::SliderFloat("Timing control##quench-control",
                    &quenchControlValue, 0.0f, 1.0f, "%.2f"))
                quenchControl_ = quenchControlValue;
            ImGui::TextDisabled("Medium controls compatibility/hardness; timing control adjusts the stop score.");
            if (ImGui::Button("Quench")) {
                const double markerScore = marker_ >= targetMin && marker_ <= targetMax ? 1.0
                    : std::max(0.0, 1.0 - std::abs(marker_ - (targetMin + targetMax) * 0.5) / 50.0);
                core::QuenchParameters quenchParams;
                quenchParams.timingAccuracy = std::clamp(
                    markerScore + (quenchControl_ - 0.5) * 0.40, 0.0, 1.0);
                quenchParams.mediumCompatibility = quenchCompatibility[
                    static_cast<std::size_t>(quenchMediumIndex_)];
                quenchParams.heatTolerance = 0.30 + smeltScore_ * 0.55;
                quenchParams.volatility = std::max(0.0, (5 - hammerHits_) * 0.04);
                quenchParams.hardness = quenchHardness[
                    static_cast<std::size_t>(quenchMediumIndex_)];
                quenchParams.elasticity = 0.55;
                quenchParams.runeBinding = 0.0;
                const auto quenchResult = systems::evaluateQuench(quenchParams);
                lastQuenchLock_ = quenchResult.hardnessLocked;
                lastQuenchCracked_ = quenchResult.cracked;
                quenchScore_ = quenchResult.cracked
                    ? std::min(0.25, quenchParams.timingAccuracy *
                        quenchParams.mediumCompatibility)
                    : std::clamp(quenchParams.timingAccuracy *
                        quenchParams.mediumCompatibility *
                        (1.0 - quenchResult.overquenchPenalty), 0.0, 1.0);
                const bool runePlan = std::any_of(operations_.begin(), operations_.end(),
                    [](const std::string& operation) {
                        return operation == "engrave_runes" || operation == "channel_qi";
                    });
                if (runePlan) {
                    scores_.accuracy = hammerHits_ / 5.0;
                    scores_.timing = (smeltScore_ + quenchScore_) * 0.5;
                    scores_.stability = hammerHits_ / 5.0;
                    scores_.precision = hammerHits_ / 5.0;
                    scores_.overwork = (5 - hammerHits_) / 5.0;
                    minigamePhase_ = 3;
                    marker_ = 0.0;
                    markerDirection_ = 1.0;
                    if (quenchResult.cracked)
                        lastRuneReason_ = "The quench cracked the workpiece; rune binding will suffer.";
                } else {
                const double precision = hammerHits_ / 5.0;
                scores_.accuracy = precision;
                scores_.timing = (smeltScore_ + quenchScore_) * 0.5;
                scores_.stability = precision;
                scores_.precision = precision;
                scores_.qiBinding = (smeltScore_ + quenchScore_) * 0.5;
                scores_.overwork = (5 - hammerHits_) / 5.0;
                const double overall = (smeltScore_ + precision + quenchScore_) / 3.0;
                minigameActive_ = false;
                minigameReady_ = true;
                minigameFailed_ = overall < 0.5 || quenchResult.cracked;
                minigameMessage_ = "Smelt " +
                    std::to_string(static_cast<int>(smeltScore_ * 100.0)) + "%, hammer " +
                    std::to_string(hammerHits_) + "/5, quench " +
                    std::to_string(static_cast<int>(quenchScore_ * 100.0)) + "%" +
                    (quenchResult.cracked ? " (cracked)" : "") + "." +
                    (minigameFailed_ ? " Quench failed or control below 50%; run it again." : "");
                if (minigameFailed_) loseMinigameMaterials(session);
                }
            }
            if (lastQuenchCracked_)
                ImGui::TextDisabled("Cracked quench: hardness locked %.2f", lastQuenchLock_);
        }
    }
}

void CraftingScreen::drawResult(app::GameSession& session) {
    const core::CraftResult& result = hasResult_ ? lastResult_ : preview_;
    const bool has = hasResult_ || hasPreview_;
    if (!has) {
        ImGui::TextDisabled("Select materials and a process plan, run the minigame, then craft.");
        return;
    }
    if (!result.valid) {
        ImGui::TextColored(tokens::Cinnabar, "Invalid: %s", result.error.c_str());
        return;
    }
    ImGui::Text("Family: %s | Outcome: %s | Fit %.2f | Amount fit %.2f",
        result.family.c_str(), result.outcome.c_str(), result.fit, result.amountFit);
    ImGui::Text("Output: %s (%s)", result.item.name.c_str(), result.item.qualityGrade.c_str());
    if (result.unknown)
        ImGui::TextColored(tokens::Gold500,
            "Unidentified result. Appraise it in the inventory to reveal its name.");
    if (!result.feedback.empty()) {
        ImGui::Separator();
        ImGui::TextDisabled("Process diagnosis");
        for (const auto& line : result.feedback) ImGui::BulletText("%s", line.c_str());
    }
    if (!result.failureReason.empty())
        ImGui::TextColored(tokens::Warning, "%s", result.failureReason.c_str());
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
    pageHeader("Crafting", "Materials, process planning, and the workbench");
    drawScreenNav(screen, app::AppScreen::Crafting);

    ImGui::Text("Domain");
    ImGui::SameLine();
    ImGui::RadioButton("Alchemy", &domainIndex_, 0);
    ImGui::SameLine();
    ImGui::RadioButton("Forging", &domainIndex_, 1);
    ImGui::SameLine();
    ImGui::Checkbox("Free Craft", &freeCraft_);
    ImGui::SameLine();
    ImGui::TextDisabled("No recipe selected: the finished batch is matched and may be unidentified");
    ImGui::SameLine();
    if (ImGui::Button("Reset selection")) {
        quantities_.clear();
        operations_.clear();
        operationAmounts_.clear();
        resetMinigame();
    }

    const std::string domain = domainIndex_ == 0 ? "alchemy" : "forging";
    ImGui::TextDisabled("%s", session.craftStationInfo(domain).c_str());
    const auto& knowledge = session.state().crafting.knowledge;
    std::vector<const core::SchematicDefinition*> known;
    for (const auto& schematic : session.data().crafting().schematics())
        if (schematic.requiredSkill == domain && recipeKnown(session, schematic.id))
            known.push_back(&schematic);
    if (known.empty()) freeCraft_ = true;
    const core::SchematicDefinition* selected = nullptr;
    if (!freeCraft_ && !known.empty()) {
        schematicIndex_ = std::clamp(schematicIndex_, 0, static_cast<int>(known.size()) - 1);
        std::vector<std::string> nameStorage;
        for (const auto* schematic : known)
            nameStorage.push_back(schematic->name + " (tier " +
                std::to_string(schematic->tier) + ")");
        std::vector<const char*> names;
        for (const auto& name : nameStorage) names.push_back(name.c_str());
        ImGui::SetNextItemWidth(340.0f);
        ImGui::Combo("Recipe", &schematicIndex_, names.data(), static_cast<int>(names.size()));
        selected = known[static_cast<std::size_t>(schematicIndex_)];
        const int level = std::min(2, selected->detailLevel +
            (knowledge.recipeLevels.contains(selected->id)
                ? knowledge.recipeLevels.at(selected->id) : 0));
        ImGui::SameLine();
        ImGui::TextDisabled("Detail: %s | Difficulty %.0f", detailName(level), selected->difficulty);
        if (ImGui::IsItemHovered()) {
            ImGui::BeginTooltip();
            ImGui::Text("Recipe evolution: %d successful craft(s)", knowledge.recipeCrafts.contains(
                selected->id) ? knowledge.recipeCrafts.at(selected->id) : 0);
            if (level < 2) ImGui::TextDisabled("More practice reveals more process detail.");
            ImGui::EndTooltip();
        }
        {
            const int stationTier = session.craftStationTier(domain);
            if (stationTier >= 0 && selected->tier > stationTier)
                ImGui::TextColored(tokens::Cinnabar,
                    "Station tier too low: this schematic needs tier %d (you have tier %d).",
                    selected->tier, stationTier);
            else if (stationTier < 0)
                ImGui::TextColored(tokens::Cinnabar,
                    "No %s station available.", domain.c_str());
        }
        const auto scaledRequirements = scaledRecipeRequirements(session, selected);
        if (!scaledRequirements.empty()) {
            std::string requirements;
            for (const auto& [id, value] : scaledRequirements) {
                if (!requirements.empty()) requirements += ", ";
                requirements += id + " " +
                    std::to_string(static_cast<int>(std::lround(value)));
            }
            ImGui::TextDisabled("Requires: %s", requirements.c_str());
        }
    }
    if (freeCraft_) {
        ImGui::TextColored(tokens::Gold500,
            "Free Craft: you choose the materials and process. A close match becomes a known "
            "item type, but it may be an Unknown item until appraised.");
    }
    bool revealTargets = false;
    if (selected) {
        const int level = std::min(2, selected->detailLevel +
            (knowledge.recipeLevels.contains(selected->id)
                ? knowledge.recipeLevels.at(selected->id) : 0));
        revealTargets = level >= 1 || selected->revealsAmounts;
        if (level >= 2 || selected->revealsIngredients) {
            std::string hints;
            for (const auto& [category, range] : selected->targetComposition) {
                (void)range;
                if (!hints.empty()) hints += ", ";
                hints += category;
            }
            ImGui::TextDisabled("Ingredient hints: %s", hints.c_str());
        }
    }
    if (ImGui::CollapsingHeader("Recipe search & substitutions##crafting-recipes")) {
        drawRecipePanel(session, recipePanelState_, "crafting");
    }
    ImGui::Separator();
    const ImVec2 availableSize = ImGui::GetContentRegionAvail();
    // Layout: Materials extends down the full left side; Process plan and the
    // (halved) Workbench stack in the right half. The minigame runs in a
    // popup, so nothing reserves inline space below the top row anymore.
    const float columnWidth = std::max(280.0f,
        (availableSize.x - ImGui::GetStyle().ItemSpacing.x) * 0.5f);
    const float materialHeight = std::max(220.0f, availableSize.y);
    const float processHeight = std::clamp(availableSize.y * 0.42f,
        180.0f * uiScale(), 420.0f * uiScale());
    const float workbenchHeight = std::max(180.0f,
        availableSize.y - processHeight - ImGui::GetStyle().ItemSpacing.y);
    sectionHeader("Materials");
    ImGui::SameLine();
    beginPanel("crafting-materials-panel", nullptr,
        ImVec2(columnWidth, materialHeight), true);
    drawMaterialPicker(session);
    endPanel();
    ImGui::SameLine();
    ImGui::BeginGroup();
    beginPanel("crafting-process-panel", "Process plan",
        ImVec2(columnWidth, processHeight), true);
    drawProcessPlanner(session, revealTargets);
    endPanel();
    beginPanel("crafting-work-panel", "Workbench",
        ImVec2(columnWidth, workbenchHeight), true);
    const bool canCraft = minigameReady_ && !minigameActive_ && !minigameFailed_;
    ImGui::BeginDisabled(!canCraft);
    if (ImGui::Button("Craft")) {
        const core::CraftRequest request = buildRequest(session);
        lastResult_ = session.craft(request);
        hasResult_ = true;
        hasPreview_ = false;
        resetMinigame();
        session.setStatus(lastResult_.valid
            ? (lastResult_.success ? "Crafted " + lastResult_.item.name
                                   : "Crafting failed: " + lastResult_.failureReason)
            : lastResult_.error);
    }
    ImGui::EndDisabled();
    disabledTooltip("Finish the minigame before crafting.");
    ImGui::SameLine();
    ImGui::BeginDisabled(minigameActive_ || !minigameReady_ || minigameFailed_);
    if (ImGui::Button("Preview")) {
        const core::CraftRequest request = buildRequest(session);
        preview_ = session.previewCraft(request);
        hasPreview_ = true;
        hasResult_ = false;
    }
    ImGui::EndDisabled();
    disabledTooltip("The minigame is running, unfinished, or failed.");
    if (!freeCraft_ && selected) {
        const bool batchUnlocked = session.craftingKnowledge().autoCraftUnlocked(knowledge,
            selected->id) && minigameReady_ && !minigameFailed_;
        const int required = std::max(1, static_cast<int>(
            session.data().crafting().balance().autoCraftSuccessesRequired));
        const auto progressIt = knowledge.autoCraft.find(selected->id);
        const int successes = progressIt == knowledge.autoCraft.end()
            ? 0 : progressIt->second.successes;
        if (batchUnlocked) {
            ImGui::SameLine();
            ImGui::SetNextItemWidth(80.0f);
            autoCraftCount_ = std::clamp(autoCraftCount_, 1, 50);
            ImGui::InputInt("##auto-craft-count", &autoCraftCount_, 1, 5);
            autoCraftCount_ = std::clamp(autoCraftCount_, 1, 50);
            ImGui::SameLine();
            const std::string autoLabel = (domainIndex_ == 0 ? "Auto-craft x" : "Auto-forge x") +
                std::to_string(autoCraftCount_);
            if (ImGui::Button((autoLabel + "##auto-craft-run").c_str())) {
                core::CraftRequest request = buildRequest(session);
                const double focus = session.craftingKnowledge().autoCraftFocus(
                    knowledge, selected->id);
                request.plan.scores.accuracy = focus;
                request.plan.scores.timing = focus;
                request.plan.scores.stability = focus;
                request.plan.scores.precision = focus;
                request.plan.scores.qiBinding = focus;
                request.plan.scores.overwork = std::clamp(1.0 - focus, 0.0, 1.0);
                int completed = 0;
                for (int attempt = 0; attempt < autoCraftCount_; ++attempt) {
                    const core::CraftResult batchResult = session.craft(request);
                    lastResult_ = batchResult;
                    hasResult_ = true;
                    hasPreview_ = false;
                    if (!batchResult.valid || !batchResult.success) break;
                    ++completed;
                }
                resetMinigame();
                session.setStatus((domainIndex_ == 0 ? "Auto-craft completed "
                    : "Auto-forge completed ") + std::to_string(completed) +
                    " of " + std::to_string(autoCraftCount_) + " item(s).");
            }
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("Uses the recipe's learned focus/efficiency and stops early if materials run out or a craft fails.");
        } else {
            ImGui::SameLine();
            ImGui::TextDisabled("%s unlocks at %d successful crafts (%d/%d).",
                domainIndex_ == 0 ? "Auto-craft" : "Auto-forge", required,
                std::min(successes, required), required);
        }
    }
    ImGui::SameLine();
    ImGui::TextDisabled("%s", session.status().c_str());
    ImGui::Separator();
    drawMinigameControls(session);
    drawMinigamePopup(session);
    ImGui::Separator();
    drawResult(session);
    ImGui::Separator();
    ImGui::Text("Knowledge: %d recipe(s), %d experiment(s)",
        static_cast<int>(knowledge.discoveredSchematics.size()),
        static_cast<int>(knowledge.experiments.size()));
    if (ImGui::Button("Save knowledge checkpoint"))
        session.execute({core::CommandType::SaveCraftCheckpoint});
    ImGui::SameLine();
    if (ImGui::Button("Restore checkpoint"))
        session.execute({core::CommandType::RestoreCraftCheckpoint});
    for (const auto& [schematicId, progress] : knowledge.autoCraft) {
        if (!progress.unlocked) continue;
        ImGui::TextDisabled("Batch mode %s: %.2f focus, +%.0f%% efficiency",
            schematicId.c_str(), progress.averageFocus, progress.efficiency * 100.0);
    }
    endPanel();
    ImGui::EndGroup();
    ImGui::End();
}

} // namespace terra::ui
