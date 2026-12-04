#include "WorldScreen.h"

#include <imgui.h>
#include <algorithm>

namespace terra::ui {

void WorldScreen::draw(app::GameSession& session, app::AppScreen& screen) {
    if (!session.hasCharacter()) {
        screen = app::AppScreen::MainMenu;
        return;
    }
    const auto& data = session.data();
    const auto& state = session.state();
    const auto& character = session.character();

    ImGui::SetNextWindowSize(ImVec2(1080, 760), ImGuiCond_FirstUseEver);
    ImGui::Begin("The World");
    if (ImGui::Button("Character")) screen = app::AppScreen::CharacterSheet;
    ImGui::SameLine();
    if (ImGui::Button("Inventory")) screen = app::AppScreen::Inventory;
    ImGui::SameLine();
    if (ImGui::Button("Cultivation")) screen = app::AppScreen::Cultivation;
    ImGui::SameLine();
    if (ImGui::Button("Sparring")) screen = app::AppScreen::Sparring;
    ImGui::SameLine();
    if (ImGui::Button("Main Menu")) screen = app::AppScreen::MainMenu;
    ImGui::SameLine();
    if (ImGui::Button("Advance one day")) {
        core::Command command;
        command.type = core::CommandType::AdvanceDay;
        const auto result = session.execute(command);
        session.setStatus(result.message);
    }
    ImGui::Separator();

    const auto templateEntry = std::find_if(data.worldTemplates().begin(), data.worldTemplates().end(),
        [&state](const auto& entry) { return entry.id == state.worldTemplateId; });
    if (templateEntry != data.worldTemplates().end()) {
        ImGui::Text("%s", templateEntry->name.c_str());
        ImGui::TextWrapped("%s", templateEntry->description.c_str());
        ImGui::TextDisabled("Settlements: %d | Races present: %d", templateEntry->settlementCount,
            static_cast<int>(templateEntry->raceIds.size()));
    } else {
        ImGui::Text("World template: %s", state.worldTemplateId.c_str());
    }
    ImGui::Text("Day %lld | Character age %d | %d simulated NPCs", state.world.day, character.age,
        static_cast<int>(state.world.npcs.size()));
    if (!session.status().empty()) {
        ImGui::TextWrapped("%s", session.status().c_str());
    }

    if (ImGui::BeginTabBar("world-tabs")) {
        if (ImGui::BeginTabItem("Events")) {
            const auto& events = session.events();
            if (events.empty()) ImGui::TextDisabled("No events recorded yet.");
            for (auto iterator = events.rbegin(); iterator != events.rend(); ++iterator) {
                ImGui::BulletText("Day %lld — %s", iterator->day, iterator->message.c_str());
            }
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Organizations")) {
            for (const auto& organization : data.organizations()) {
                if (!ImGui::CollapsingHeader(organization.name.c_str())) continue;
                ImGui::TextWrapped("%s", organization.description.c_str());
                if (!organization.ranks.empty()) {
                    ImGui::Text("Ranks:");
                    for (const auto& rank : organization.ranks)
                        ImGui::BulletText("%s (contribution %.0f)", rank.name.c_str(), rank.minimumContribution);
                }
                if (!organization.tasks.empty()) {
                    ImGui::Text("Tasks:");
                    for (const auto& task : organization.tasks) {
                        ImGui::BulletText("%s — service %.1f, reputation %.1f, contribution %.1f",
                            task.name.c_str(), task.service, task.reputation, task.contribution);
                        if (!task.description.empty()) ImGui::TextDisabled("  %s", task.description.c_str());
                    }
                }
                const auto membership = std::find_if(character.society.memberships.begin(),
                    character.society.memberships.end(),
                    [&organization](const auto& entry) { return entry.organizationId == organization.id; });
                if (membership != character.society.memberships.end())
                    ImGui::TextColored(ImVec4(0.55f, 0.85f, 0.6f, 1.0f), "Member — rank %s",
                        membership->rankId.c_str());
                else
                    ImGui::TextDisabled("Not a member.");
            }
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Activities")) {
            for (const auto& activity : data.activities()) {
                ImGui::BulletText("%s (%s) — base %.0f h", activity.name.c_str(), activity.category.c_str(),
                    activity.baseHours);
                ImGui::TextDisabled("  %s", activity.description.c_str());
                if (!activity.attributeIds.empty()) {
                    ImGui::SameLine();
                    ImGui::TextDisabled("| trains %d attributes", static_cast<int>(activity.attributeIds.size()));
                }
            }
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Buildings")) {
            for (const auto& building : data.buildings()) {
                ImGui::BulletText("%s (%s)", building.name.c_str(), building.facilityType.c_str());
                ImGui::TextDisabled("  %s", building.description.c_str());
            }
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Crafting")) {
            for (const auto& recipe : data.recipes()) {
                if (!ImGui::CollapsingHeader(recipe.name.c_str())) continue;
                ImGui::TextDisabled("Category: %s | Difficulty %.1f | Output x%d", recipe.category.c_str(),
                    recipe.difficulty, recipe.outputQuantity);
                for (const auto& ingredient : recipe.ingredients) {
                    const auto item = session.items().items().find(ingredient.itemId);
                    ImGui::BulletText("%s x%d", item == session.items().items().end()
                        ? ingredient.itemId.c_str() : item->second.name.c_str(), ingredient.quantity);
                }
            }
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("People")) {
            if (state.world.npcs.empty()) {
                ImGui::TextDisabled("The simulation has not spawned any NPCs yet.");
            } else {
                for (std::size_t index = 0; index < state.world.npcs.size() && index < 100; ++index) {
                    const auto& npc = state.world.npcs[index];
                    ImGui::BulletText("%s — %s in %s", npc.character.name.c_str(), npc.occupation.c_str(),
                        npc.settlementId.c_str());
                }
            }
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }
    ImGui::End();
}

} // namespace terra::ui
