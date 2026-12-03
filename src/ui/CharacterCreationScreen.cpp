#include "CharacterCreationScreen.h"

#include "systems/CharacterGenerator.h"
#include "systems/CultivationEngine.h"

#include <imgui.h>
#include <algorithm>
#include <string>
#include <vector>

namespace terra::ui {
namespace {
int findIndex(const auto& items, const std::string& id) {
    for (std::size_t i = 0; i < items.size(); ++i) if (items[i].id == id) return static_cast<int>(i);
    return 0;
}
}

bool CharacterCreationScreen::draw(const registry::GameDataRegistry& data, core::Character& character, const registry::ItemRegistry& itemRegistry) {
    static int raceIndex = 0;
    static int subraceIndex = 0;
    static int backgroundIndex = 0;
    static char characterName[96] = "New Cultivator";
    static bool initialized = false;
    if (!initialized && !data.races().empty() && !data.backgrounds().empty()) {
        character.raceId = data.races().front().id;
        character.subraceId = data.races().front().subraces.front().id;
        character.backgroundId = data.backgrounds().front().id;
        raceIndex = 0;
        subraceIndex = 0;
        backgroundIndex = 0;
        initialized = true;
    }

    bool regenerate = character.attributes.empty();
    ImGui::SetNextWindowSize(ImVec2(1020, 720), ImGuiCond_FirstUseEver);
    ImGui::Begin("Character Creation — First Cultivation");
    ImGui::TextWrapped("Choose an origin and background. Your numeric attributes and potential grades are rolled independently.");
    ImGui::Separator();

    std::vector<const char*> raceNames;
    for (const auto& race : data.races()) raceNames.push_back(race.name.c_str());
    if (ImGui::Combo("Race", &raceIndex, raceNames.data(), static_cast<int>(raceNames.size()))) {
        subraceIndex = 0;
        regenerate = true;
    }
    const auto& race = data.races()[static_cast<std::size_t>(raceIndex)];
    std::vector<const char*> subraceNames;
    for (const auto& subrace : race.subraces) subraceNames.push_back(subrace.name.c_str());
    if (ImGui::Combo("Subrace", &subraceIndex, subraceNames.data(), static_cast<int>(subraceNames.size()))) regenerate = true;

    std::vector<const char*> backgroundNames;
    for (const auto& background : data.backgrounds()) backgroundNames.push_back(background.name.c_str());
    if (ImGui::Combo("Background", &backgroundIndex, backgroundNames.data(), static_cast<int>(backgroundNames.size()))) regenerate = true;
    ImGui::InputText("Name", characterName, sizeof(characterName));

    const auto& subrace = race.subraces[static_cast<std::size_t>(subraceIndex)];
    const auto& background = data.backgrounds()[static_cast<std::size_t>(backgroundIndex)];
    if (regenerate) {
        systems::CharacterGenerator generator(data);
        character = generator.generate(race.id, subrace.id, background.id, 3);
    }
    character.name = characterName;

    ImGui::Separator();
    ImGui::Text("%s — %s", race.name.c_str(), subrace.name.c_str());
    ImGui::SameLine();
    ImGui::TextDisabled("Background: %s", background.name.c_str());
    ImGui::TextDisabled("Potential grades and numeric values are separate. C is the typical human potential grade.");

    if (ImGui::BeginTable("attribute-table", 4, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp)) {
        ImGui::TableSetupColumn("Core Attribute");
        ImGui::TableSetupColumn("Numeric Value");
        ImGui::TableSetupColumn("Potential");
        ImGui::TableSetupColumn("Background Bonus");
        ImGui::TableHeadersRow();
        for (const auto& definition : data.attributes()) {
            const auto& state = character.attributes.at(definition.id);
            ImGui::TableNextRow();
            ImGui::TableNextColumn(); ImGui::TextUnformatted(state.name.c_str());
            ImGui::TableNextColumn(); ImGui::Text("%.1f", state.value);
            ImGui::TableNextColumn(); ImGui::TextUnformatted(state.potentialGrade.c_str());
            ImGui::TableNextColumn();
            const auto bonus = background.attributeBonuses.find(definition.id);
            if (bonus != background.attributeBonuses.end()) ImGui::Text("+%.1f", bonus->second);
            else ImGui::TextDisabled("—");
        }
        ImGui::EndTable();
    }

    ImGui::Separator();
    ImGui::Text("Spiritual Root: %s grade | %.1f", character.spiritualRoot.grade.c_str(), character.spiritualRoot.currentValue);
    if (character.spiritualRoot.neutral) ImGui::Text("Composition: Neutral");
    else {
        ImGui::Text("Elemental leanings:");
        for (const auto& elementId : character.spiritualRoot.elementalLeanings) {
            const auto found = std::find_if(data.elements().begin(), data.elements().end(), [&elementId](const auto& item) { return item.id == elementId; });
            if (found != data.elements().end()) { ImGui::SameLine(); ImGui::TextUnformatted(found->name.c_str()); }
        }
    }

    if (ImGui::CollapsingHeader("Elemental affinities")) {
        if (ImGui::BeginTable("affinity-table", 3, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg)) {
            ImGui::TableSetupColumn("Element"); ImGui::TableSetupColumn("Grade"); ImGui::TableSetupColumn("Current value"); ImGui::TableHeadersRow();
            for (const auto& element : data.elements()) {
                const auto& affinity = character.affinities.at(element.id);
                ImGui::TableNextRow();
                ImGui::TableNextColumn(); ImGui::TextUnformatted(element.name.c_str());
                ImGui::TableNextColumn(); ImGui::TextUnformatted(affinity.grade.c_str());
                ImGui::TableNextColumn(); ImGui::Text("%.1f", affinity.currentValue);
            }
            ImGui::EndTable();
        }
    }

    ImGui::Separator();
    ImGui::Text("Cultivation: %s | stage %d", character.cultivation.realmId.c_str(), character.cultivation.realmStage);
    ImGui::Text("Current / Maximum Qi: %.3f / %.3f", character.cultivation.currentQi, character.cultivation.maximumQi);
    if (ImGui::Button("Meditate for one day")) {
        systems::CultivationEngine::meditate(character, character.cultivation, 24.0, 1.0);
    }
    ImGui::SameLine();
    if (ImGui::Button("Attempt breakthrough")) {
        systems::CultivationEngine::attemptBreakthrough(character, character.cultivation, 1.0, 0.5);
    }
    if (ImGui::CollapsingHeader("Inventory and item bank")) {
        ImGui::Text("Carried weight: %.1f / %.1f", character.inventory.weight(itemRegistry.items()), character.inventory.maximumWeight);
        if (ImGui::BeginTable("item-bank", 4, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg)) {
            ImGui::TableSetupColumn("Item"); ImGui::TableSetupColumn("Category"); ImGui::TableSetupColumn("Weight"); ImGui::TableSetupColumn("Pack"); ImGui::TableHeadersRow();
            for (const auto& [id, item] : itemRegistry.items()) {
                ImGui::TableNextRow();
                ImGui::TableNextColumn(); ImGui::TextUnformatted(item.name.c_str());
                ImGui::TableNextColumn(); ImGui::TextUnformatted(item.category.c_str());
                ImGui::TableNextColumn(); ImGui::Text("%.1f", item.weight);
                ImGui::TableNextColumn();
                const std::string buttonId = "Add##" + id;
                if (ImGui::SmallButton(buttonId.c_str())) character.inventory.add(item, 1);
            }
            ImGui::EndTable();
        }
        if (ImGui::BeginTable("inventory", 3, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg)) {
            ImGui::TableSetupColumn("Carried Item"); ImGui::TableSetupColumn("Count"); ImGui::TableSetupColumn("Remove"); ImGui::TableHeadersRow();
            for (const auto& stack : character.inventory.stacks) {
                const auto found = itemRegistry.items().find(stack.itemId);
                if (found == itemRegistry.items().end()) continue;
                ImGui::TableNextRow();
                ImGui::TableNextColumn(); ImGui::TextUnformatted(found->second.name.c_str());
                ImGui::TableNextColumn(); ImGui::Text("%d", stack.quantity);
                ImGui::TableNextColumn();
                const std::string buttonId = "Remove##" + stack.itemId;
                if (ImGui::SmallButton(buttonId.c_str())) character.inventory.remove(stack.itemId, 1, found->second.weight);
            }
            ImGui::EndTable();
        }
    }

    if (character.rerollsRemaining > 0) {
        ImGui::Text("Rerolls remaining: %d", character.rerollsRemaining);
        if (ImGui::Button("Reroll attributes and affinities")) {
            systems::CharacterGenerator generator(data);
            character = generator.generate(race.id, subrace.id, background.id, character.rerollsRemaining - 1);
            character.name = characterName;
        }
    } else {
        ImGui::TextDisabled("No rerolls remaining");
    }
    ImGui::SameLine();
    if (ImGui::Button("Begin Journey")) ImGui::OpenPopup("Prototype milestone");
    if (ImGui::BeginPopupModal("Prototype milestone", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextWrapped("Character creation is the first playable slice. World entry and character saving are planned next.");
        if (ImGui::Button("Close")) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    ImGui::End();
    return true;
}

} // namespace terra::ui
