#include "CharacterCreationScreen.h"

#include "ItemFilter.h"
#include "Theme.h"
#include "components/Panel.h"
#include "components/Widgets.h"
#include "systems/AncestryEngine.h"
#include "systems/CultivationEngine.h"

#include <imgui.h>
#include <algorithm>
#include <cstdio>
#include <stdexcept>
#include <vector>

namespace terra::ui {
namespace {
const char* gradeColor(const std::string& grade) {
    if (grade == "S") return "#E8C766";
    if (grade == "A") return "#C9A7FF";
    if (grade == "B") return "#7FC8F0";
    if (grade == "C") return "#D7D2C4";
    return "#8D8A82";
}

bool knowsTechnique(const core::Character& character, const std::string& techniqueId) {
    return std::find(character.learnedCombatSkills.begin(), character.learnedCombatSkills.end(),
               techniqueId) != character.learnedCombatSkills.end();
}

bool knowsMethod(const core::Character& character, const std::string& methodId) {
    return std::any_of(character.cultivation.methods.begin(), character.cultivation.methods.end(),
        [&methodId](const auto& method) { return method.id == methodId; });
}

void learnTechnique(core::Character& character, const registry::TechniqueDefinition& technique) {
    if (!knowsTechnique(character, technique.id))
        character.learnedCombatSkills.push_back(technique.id);
}

void learnMethod(core::Character& character, const registry::MethodDefinition& method,
                 const config::BalanceConfig& balance) {
    if (knowsMethod(character, method.id)) return;
    core::CultivationMethodState state;
    state.id = method.id;
    state.name = method.name;
    state.masteryRank = 1;
    state.talentMultiplier = systems::rollMethodTalent(balance, method.grade);
    state.attributeGrowthMultipliers = method.attributeGrowthMultipliers;
    state.qiCapacityMultiplier = method.qiCapacityMultiplier;
    state.qiRecoveryMultiplier = method.qiRecoveryMultiplier;
    state.lifespanMultiplier = method.lifespanMultiplier;
    state.affinityTrainingMultiplier = method.affinityTrainingMultiplier;
    state.comprehensionMultiplier = method.comprehensionMultiplier;
    state.sourceQuality = "Common";
    state.activelyCultivated = std::none_of(character.cultivation.methods.begin(),
        character.cultivation.methods.end(), [](const auto& known) { return known.activelyCultivated; });
    character.cultivation.methods.push_back(std::move(state));
}
}

void CharacterCreationScreen::startFresh(bool masterMode) {
    initialized_ = false;
    masterMode_ = masterMode;
    step_ = 0;
    hardcore_ = false;
    useParents_ = false;
    raceIndex_ = 0;
    subraceIndex_ = 0;
    backgroundIndex_ = 0;
    templateIndex_ = 0;
    motherRaceIndex_ = 0;
    motherSubraceIndex_ = 0;
    fatherRaceIndex_ = 0;
    fatherSubraceIndex_ = 0;
    mother_ = core::ParentProfile{};
    father_ = core::ParentProfile{};
    draft_ = core::Character{};
    message_.clear();
    masterGoldGrant_ = 1000;
    masterItemAddQuantity_ = 1;
    std::snprintf(name_, sizeof(name_), "New Cultivator");
}

void CharacterCreationScreen::ensureInitialized(app::GameSession& session) {
    if (initialized_) return;
    initialized_ = true;
    const auto& races = session.data().races();
    if (!races.empty()) {
        raceIndex_ = 0;
        subraceIndex_ = 0;
        motherRaceIndex_ = 0;
        motherSubraceIndex_ = 0;
        fatherRaceIndex_ = races.size() > 1 ? 1 : 0;
        fatherSubraceIndex_ = 0;
    }
    backgroundIndex_ = 0;
    templateIndex_ = 0;
    const auto& realms = session.data().realms();
    masterRealmIndex_ = realms.empty() ? 0 : static_cast<int>(realms.size()) - 1;
    masterRealmStage_ = realms.empty() || realms.back().stages.empty()
        ? 0 : static_cast<int>(realms.back().stages.size()) - 1;
    regenerate(session, false);
}

int CharacterCreationScreen::rerollsRemaining() const {
    return draft_.attributes.empty() ? 3 : draft_.rerollsRemaining;
}

void CharacterCreationScreen::rollParents(app::GameSession& session) {
    const auto& races = session.data().races();
    if (races.empty()) return;
    motherRaceIndex_ = std::clamp(motherRaceIndex_, 0, static_cast<int>(races.size()) - 1);
    fatherRaceIndex_ = std::clamp(fatherRaceIndex_, 0, static_cast<int>(races.size()) - 1);
    const auto& motherRace = races[static_cast<std::size_t>(motherRaceIndex_)];
    const auto& fatherRace = races[static_cast<std::size_t>(fatherRaceIndex_)];
    motherSubraceIndex_ = std::clamp(motherSubraceIndex_, 0, static_cast<int>(motherRace.subraces.size()) - 1);
    fatherSubraceIndex_ = std::clamp(fatherSubraceIndex_, 0, static_cast<int>(fatherRace.subraces.size()) - 1);
    const auto& motherSubrace = motherRace.subraces[static_cast<std::size_t>(motherSubraceIndex_)];
    const auto& fatherSubrace = fatherRace.subraces[static_cast<std::size_t>(fatherSubraceIndex_)];
    try {
        auto generator = session.generator();
        mother_ = generator.makeParent("Mother", motherRace.id, motherSubrace.id);
        father_ = generator.makeParent("Father", fatherRace.id, fatherSubrace.id);
        systems::AncestryEngine ancestry(session.data(), session.balance());
        if (!ancestry.canPair(motherRace.id, fatherRace.id)) {
            message_ = "These lineages cannot produce a child. Choose a compatible pairing.";
        }
    } catch (const std::exception& exception) {
        message_ = exception.what();
    }
}

void CharacterCreationScreen::regenerate(app::GameSession& session, bool consumeReroll) {
    const auto& races = session.data().races();
    if (races.empty()) return;
    const auto& backgrounds = session.data().backgrounds();
    if (backgrounds.empty()) return;
    raceIndex_ = std::clamp(raceIndex_, 0, static_cast<int>(races.size()) - 1);
    const auto& race = races[static_cast<std::size_t>(raceIndex_)];
    subraceIndex_ = std::clamp(subraceIndex_, 0, static_cast<int>(race.subraces.size()) - 1);
    backgroundIndex_ = std::clamp(backgroundIndex_, 0, static_cast<int>(backgrounds.size()) - 1);
    const auto& subrace = race.subraces[static_cast<std::size_t>(subraceIndex_)];
    const auto& background = backgrounds[static_cast<std::size_t>(backgroundIndex_)];

    int rerolls = draft_.attributes.empty() ? session.balance().character.rerollLimit
                                            : draft_.rerollsRemaining;
    if (consumeReroll) rerolls = std::max(0, rerolls - 1);

    try {
        auto generator = session.generator();
        draft_ = useParents_
            ? generator.generateFromParents(mother_, father_, background.id, rerolls)
            : generator.generate(race.id, subrace.id, background.id, rerolls);
        draft_.name = name_;
        core::syncGoldCoinsToInventory(draft_);
        message_ = "Rolled a new profile.";
    } catch (const std::exception& exception) {
        message_ = std::string("Generation failed: ") + exception.what();
    }
}

void CharacterCreationScreen::applyMaxedBuild(app::GameSession& session) {
    const auto& data = session.data();
    const auto& catalog = session.items().items();

    std::string topGrade = "S";
    bool hasS = false;
    for (const auto& grade : data.grades())
        if (grade.id == "S") hasS = true;
    if (!hasS && !data.grades().empty()) topGrade = data.grades().back().id;

    for (const auto& definition : data.attributes()) {
        const auto found = draft_.attributes.find(definition.id);
        if (found == draft_.attributes.end()) continue;
        found->second.value = std::max(definition.maximum, 10000.0);
        found->second.potentialGrade = topGrade;
        found->second.experience = 0.0;
    }
    for (const auto& element : data.elements()) {
        const auto found = draft_.affinities.find(element.id);
        if (found == draft_.affinities.end()) continue;
        found->second.grade = topGrade;
        found->second.currentValue = std::max(found->second.currentValue, 100.0);
        found->second.learningSpeed = std::max(found->second.learningSpeed, 5.0);
        found->second.resistance = std::max(found->second.resistance, 5.0);
        found->second.comprehension = std::max(found->second.comprehension, 5.0);
    }
    draft_.spiritualRoot.grade = topGrade;
    draft_.spiritualRoot.currentValue = std::max(draft_.spiritualRoot.currentValue, 100.0);
    draft_.cultivation.qiRecoveryGrade = topGrade;
    draft_.cultivation.qiRecoveryValue = std::max(draft_.cultivation.qiRecoveryValue, 100.0);
    draft_.divineSense.maximum = std::max(draft_.divineSense.maximum, 100000.0);
    draft_.divineSense.current = draft_.divineSense.maximum;

    const auto attributeValue = [this](const char* id) {
        const auto found = draft_.attributes.find(id);
        return found == draft_.attributes.end() ? 0.0 : found->second.value;
    };
    const double strength = attributeValue("strength");
    const double dexterity = attributeValue("dexterity");
    const double constitution = attributeValue("constitution");
    for (auto& [nodeId, node] : draft_.anatomy.nodes) {
        (void)nodeId;
        if (!node.soulNode) {
            node.strengthOutput = strength;
            node.dexterityOutput = dexterity;
            if (constitution > 0.0)
                node.maximumIntegrity = std::max(node.maximumIntegrity, constitution * 5.0);
        }
        node.integrity = node.maximumIntegrity;
        node.dismembered = false;
    }
    draft_.age = 20;
    draft_.maximumLifespan = std::max(draft_.maximumLifespan, 1000000);
    core::setGoldCoins(draft_, 100000000);
    draft_.spiritStones = 100000000;

    if (!data.realms().empty()) {
        masterRealmIndex_ = std::clamp(masterRealmIndex_, 0,
            static_cast<int>(data.realms().size()) - 1);
        const auto& realm = data.realms()[static_cast<std::size_t>(masterRealmIndex_)];
        masterRealmStage_ = realm.stages.empty() ? 0
            : std::clamp(masterRealmStage_, 0, static_cast<int>(realm.stages.size()) - 1);
        draft_.cultivation.realmId = realm.id;
        draft_.cultivation.realmStage = masterRealmStage_;
        draft_.cultivation.realmRank = masterRealmIndex_;
        if (static_cast<std::size_t>(masterRealmStage_) < realm.stages.size()) {
            const auto& stage = realm.stages[static_cast<std::size_t>(masterRealmStage_)];
            draft_.cultivation.maximumQi = std::max(draft_.cultivation.maximumQi,
                stage.qiThreshold * 1.5);
            draft_.cultivation.currentQi = draft_.cultivation.maximumQi;
            draft_.cultivation.lastBreakthroughQiCost = stage.breakthroughQiCost;
        }
    }

    const auto grant = [&catalog, this](const char* id, int quantity = 1) {
        const auto found = catalog.find(id);
        if (found != catalog.end()) draft_.inventory.add(found->second, quantity);
    };
    for (const char* id : {"padded_hood", "nascent_void_robe", "starfall_blade",
             "spyglass", "moonvein_pendant", "heavenly_cauldron", "smith_hammer",
             "whetstone", "sewing_kit", "storage_seal_heaven"})
        grant(id);
    for (const char* id : {"healing_pill", "qi_pill", "breakthrough_pill",
             "spirit_condensation_pill", "heavenly_breakthrough_talisman"})
        grant(id, 20);
    grant("starforged_ore", 20);
    grant("ember_herb", 20);

    for (const auto& method : data.methods()) learnMethod(draft_, method, session.balance());
    for (const auto& technique : data.techniques()) learnTechnique(draft_, technique);

    for (auto& method : draft_.cultivation.methods) method.activelyCultivated = false;
    if (!draft_.cultivation.methods.empty()) {
        auto best = draft_.cultivation.methods.begin();
        for (auto it = draft_.cultivation.methods.begin();
             it != draft_.cultivation.methods.end(); ++it) {
            if (it->talentMultiplier > best->talentMultiplier) best = it;
        }
        best->activelyCultivated = true;
    }
    draft_.name = name_;
}

void CharacterCreationScreen::drawMasterEditor(app::GameSession& session) {
    const auto& data = session.data();
    // Master Mode ignores encumbrance so any item can be granted before play.
    double catalogWeight = 0.0;
    for (const auto& [id, item] : session.items().items()) {
        (void)id;
        catalogWeight += item.weight;
    }
    draft_.inventory.maximumWeight = std::max(draft_.inventory.maximumWeight, catalogWeight + 100.0);
    const auto addToDraft = [this](const core::ItemDefinition& item, int quantity) {
        if (quantity <= 0) return false;
        if (item.id == core::GoldCoinItemId) {
            core::credit(draft_, {quantity, core::Currency::Gold});
            return true;
        }
        // Master Mode grants ignore encumbrance, including bulk quantities.
        const double needed = draft_.inventory.carriedWeight + item.weight * quantity + 100.0;
        draft_.inventory.maximumWeight = std::max(draft_.inventory.maximumWeight, needed);
        return draft_.inventory.add(item, quantity);
    };

    ImGui::Separator();
    ImGui::TextColored(tokens::Gold500, "Master Mode");
    ImGui::TextDisabled("Edit the draft before beginning. Changing race, background, or lineage rerolls and "
                        "overwrites these edits.");
    ImGui::Spacing();
    if (ImGui::CollapsingHeader("Gold coins", ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::Text("Current gold: %d  |  Carried Gold Coin items: %d  |  Spirit stones: %d",
            draft_.goldCoins, core::goldCoinCount(draft_), draft_.spiritStones);
        ImGui::SetNextItemWidth(180.0f);
        ImGui::InputInt("Gold coins to grant", &masterGoldGrant_, 100, 1000);
        masterGoldGrant_ = std::clamp(masterGoldGrant_, 0, core::GoldCoinStackLimit);
        ImGui::BeginDisabled(masterGoldGrant_ <= 0);
        if (ImGui::Button("Grant gold")) {
            core::credit(draft_, {masterGoldGrant_, core::Currency::Gold});
            message_ = "Granted " + std::to_string(masterGoldGrant_) + " gold coins.";
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (ImGui::Button("Grant 1,000 gold")) {
            core::credit(draft_, {1000, core::Currency::Gold});
            message_ = "Granted 1,000 gold coins.";
        }
        ImGui::SameLine();
        if (ImGui::Button("Grant 100,000 gold")) {
            core::credit(draft_, {100000, core::Currency::Gold});
            message_ = "Granted 100,000 gold coins.";
        }
        ImGui::SameLine();
        if (ImGui::Button("Set 1,000,000 gold")) {
            core::setGoldCoins(draft_, 1000000);
            message_ = "Set gold to 1,000,000 coins.";
        }
        ImGui::SameLine();
        if (ImGui::Button("Clear gold")) {
            core::setGoldCoins(draft_, 0);
            message_ = "Cleared gold coins.";
        }
        ImGui::TextDisabled("Gold is carried as a stackable Gold Coin item in the pack and spent automatically.");
    }
    if (!data.realms().empty()) {
        masterRealmIndex_ = std::clamp(masterRealmIndex_, 0,
            static_cast<int>(data.realms().size()) - 1);

        std::vector<const char*> realmNames;
        realmNames.reserve(data.realms().size());
        for (const auto& configuredRealm : data.realms())
            realmNames.push_back(configuredRealm.name.c_str());
        if (ImGui::Combo("Cultivator realm", &masterRealmIndex_, realmNames.data(),
                static_cast<int>(realmNames.size()))) {
            const auto& selectedRealm = data.realms()[static_cast<std::size_t>(masterRealmIndex_)];
            masterRealmStage_ = selectedRealm.stages.empty() ? 0
                : static_cast<int>(selectedRealm.stages.size()) - 1;
        }
        const auto& realm = data.realms()[static_cast<std::size_t>(masterRealmIndex_)];
        masterRealmStage_ = realm.stages.empty() ? 0
            : std::clamp(masterRealmStage_, 0, static_cast<int>(realm.stages.size()) - 1);
        if (!realm.stages.empty()) {
            std::vector<const char*> stageNames;
            stageNames.reserve(realm.stages.size());
            for (const auto& stage : realm.stages)
                stageNames.push_back(stage.name.c_str());
            ImGui::Combo("Realm stage", &masterRealmStage_, stageNames.data(),
                static_cast<int>(stageNames.size()));
        } else {
            ImGui::TextDisabled("Selected realm has no stages.");
        }
    } else {
        ImGui::TextDisabled("No realms are configured.");
    }
    if (actionButton("Create fully realized cultivator", ActionVariant::Primary,
            ImVec2(0.0f, 0.0f))) {
        applyMaxedBuild(session);
        const std::string realmName = data.realms().empty() ? "no configured realm"
            : data.realms()[static_cast<std::size_t>(std::clamp(masterRealmIndex_, 0,
                static_cast<int>(data.realms().size()) - 1))].name;
        message_ = "Created a fully realized cultivator: S-grade attributes, " + realmName + " realm, "
            "100,000,000 gold and spirit stones, armor, sword, cauldron, forge tools, and every "
            "method and technique.";
    }
    ImGui::SameLine();
    ImGui::TextDisabled("S-grade everything, selected cultivation realm, wealth, equipment, and all "
                        "methods/techniques.");
    ImGui::Spacing();

    std::vector<const char*> gradeNames;
    for (const auto& grade : data.grades()) gradeNames.push_back(grade.id.c_str());
    const auto gradeCombo = [&](const char* label, std::string& grade) {
        if (gradeNames.empty()) return;
        int index = 0;
        for (std::size_t i = 0; i < data.grades().size(); ++i) {
            if (data.grades()[i].id == grade) { index = static_cast<int>(i); break; }
        }
        ImGui::SetNextItemWidth(90.0f);
        if (ImGui::Combo(label, &index, gradeNames.data(), static_cast<int>(gradeNames.size())))
            grade = data.grades()[static_cast<std::size_t>(index)].id;
    };

    if (ImGui::CollapsingHeader("Attributes and identity", ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::InputInt("Age", &draft_.age);
        if (draft_.age < 0) draft_.age = 0;
        ImGui::InputInt("Maximum lifespan", &draft_.maximumLifespan);
        if (draft_.maximumLifespan < 1) draft_.maximumLifespan = 1;
        ImGui::DragScalar("Movement multiplier", ImGuiDataType_Double, &draft_.movementMultiplier, 0.01f,
            nullptr, nullptr, "%.2f");
        if (draft_.movementMultiplier < 0.0) draft_.movementMultiplier = 0.0;

        ImGui::Separator();
        for (const auto& definition : data.attributes()) {
            const auto found = draft_.attributes.find(definition.id);
            if (found == draft_.attributes.end()) continue;
            auto& state = found->second;
            ImGui::PushID(definition.id.c_str());
            ImGui::SetNextItemWidth(160.0f);
            ImGui::DragScalar(definition.name.c_str(), ImGuiDataType_Double, &state.value, 1.0f,
                &definition.minimum, &definition.maximum, "%.1f");
            ImGui::SameLine();
            gradeCombo("Potential", state.potentialGrade);
            ImGui::SameLine();
            ImGui::SetNextItemWidth(110.0f);
            ImGui::DragScalar("XP", ImGuiDataType_Double, &state.experience, 1.0f, nullptr, nullptr, "%.1f");
            ImGui::PopID();
        }
    }

    if (ImGui::CollapsingHeader("Spiritual root and affinities", ImGuiTreeNodeFlags_DefaultOpen)) {
        gradeCombo("Root grade", draft_.spiritualRoot.grade);
        ImGui::SameLine();
        ImGui::SetNextItemWidth(150.0f);
        ImGui::DragScalar("Root value", ImGuiDataType_Double, &draft_.spiritualRoot.currentValue, 0.1f,
            nullptr, nullptr, "%.2f");
        ImGui::Checkbox("Neutral root", &draft_.spiritualRoot.neutral);

        if (ImGui::BeginTable("master-affinities", 6, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg)) {
            ImGui::TableSetupColumn("Element");
            ImGui::TableSetupColumn("Grade");
            ImGui::TableSetupColumn("Value");
            ImGui::TableSetupColumn("Learning");
            ImGui::TableSetupColumn("Resistance");
            ImGui::TableSetupColumn("Comprehension");
            ImGui::TableHeadersRow();
            for (const auto& element : data.elements()) {
                const auto found = draft_.affinities.find(element.id);
                if (found == draft_.affinities.end()) continue;
                auto& affinity = found->second;
                ImGui::PushID(element.id.c_str());
                ImGui::TableNextRow();
                ImGui::TableNextColumn(); ImGui::TextUnformatted(element.name.c_str());
                ImGui::TableNextColumn(); gradeCombo("##grade", affinity.grade);
                ImGui::TableNextColumn();
                ImGui::SetNextItemWidth(90.0f);
                ImGui::DragScalar("##value", ImGuiDataType_Double, &affinity.currentValue, 0.1f, nullptr,
                    nullptr, "%.1f");
                ImGui::TableNextColumn();
                ImGui::SetNextItemWidth(90.0f);
                ImGui::DragScalar("##learning", ImGuiDataType_Double, &affinity.learningSpeed, 0.01f, nullptr,
                    nullptr, "%.2f");
                ImGui::TableNextColumn();
                ImGui::SetNextItemWidth(90.0f);
                ImGui::DragScalar("##resist", ImGuiDataType_Double, &affinity.resistance, 0.01f, nullptr,
                    nullptr, "%.2f");
                ImGui::TableNextColumn();
                ImGui::SetNextItemWidth(90.0f);
                ImGui::DragScalar("##comp", ImGuiDataType_Double, &affinity.comprehension, 0.01f, nullptr,
                    nullptr, "%.2f");
                ImGui::PopID();
            }
            ImGui::EndTable();
        }
    }

    if (ImGui::CollapsingHeader("Cultivation methods")) {
        if (ImGui::Button("Learn every method")) {
            for (const auto& method : data.methods()) learnMethod(draft_, method, session.balance());
            message_ = "Learned every configured cultivation method.";
        }
        if (ImGui::BeginTable("master-methods", 3,
            ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp)) {
            ImGui::TableSetupColumn("Method");
            ImGui::TableSetupColumn("Grade");
            ImGui::TableSetupColumn("Action");
            ImGui::TableHeadersRow();
            for (const auto& method : data.methods()) {
                ImGui::PushID(method.id.c_str());
                ImGui::TableNextRow();
                ImGui::TableNextColumn(); ImGui::TextUnformatted(method.name.c_str());
                ImGui::TableNextColumn(); ImGui::TextUnformatted(method.grade.c_str());
                ImGui::TableNextColumn();
                if (knowsMethod(draft_, method.id)) {
                    ImGui::TextDisabled("Known");
                } else if (ImGui::Button("Learn")) {
                    learnMethod(draft_, method, session.balance());
                    message_ = "Learned " + method.name + ".";
                }
                ImGui::PopID();
            }
            ImGui::EndTable();
        }
    }

    if (ImGui::CollapsingHeader("Combat techniques")) {
        if (ImGui::Button("Learn every technique")) {
            for (const auto& technique : data.techniques()) learnTechnique(draft_, technique);
            message_ = "Learned every configured combat technique.";
        }
        if (ImGui::BeginTable("master-techniques", 4,
            ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp)) {
            ImGui::TableSetupColumn("Technique");
            ImGui::TableSetupColumn("Role");
            ImGui::TableSetupColumn("Qi / Stamina");
            ImGui::TableSetupColumn("Action");
            ImGui::TableHeadersRow();
            for (const auto& technique : data.techniques()) {
                ImGui::PushID(technique.id.c_str());
                ImGui::TableNextRow();
                ImGui::TableNextColumn(); ImGui::TextUnformatted(technique.name.c_str());
                ImGui::TableNextColumn(); ImGui::TextUnformatted(technique.role.c_str());
                ImGui::TableNextColumn(); ImGui::Text("%.3f / %.1f", technique.qiCost,
                    technique.staminaCost);
                ImGui::TableNextColumn();
                if (knowsTechnique(draft_, technique.id)) {
                    ImGui::TextDisabled("Known");
                } else if (ImGui::Button("Learn")) {
                    learnTechnique(draft_, technique);
                    message_ = "Learned " + technique.name + ".";
                }
                ImGui::PopID();
            }
            ImGui::EndTable();
        }
    }

    if (ImGui::CollapsingHeader("Inventory items")) {
        drawItemFilterBar(masterItemFilter_, session.items().items(), "master");
        std::vector<const core::ItemDefinition*> catalog;
        for (const auto& [id, item] : session.items().items()) {
            (void)id;
            if (itemMatchesFilter(masterItemFilter_, item,
                    session.itemPowerInfo(item.id) ?
                        session.itemPowerInfo(item.id)->powerBand : std::string{}))
                catalog.push_back(&item);
        }
        const int sortMode = masterItemFilter_.sort;
        std::sort(catalog.begin(), catalog.end(),
            [sortMode](const auto* left, const auto* right) {
                if (sortMode == 1 && left->category != right->category)
                    return left->category < right->category;
                if (sortMode == 2 && left->tier != right->tier)
                    return left->tier > right->tier;
                if (sortMode == 3 && left->value != right->value)
                    return left->value > right->value;
                return left->name < right->name;
            });
        std::unordered_map<std::string, int> ownedCounts;
        for (const auto& stack : draft_.inventory.stacks)
            ownedCounts[stack.itemId] += stack.quantity;
        ImGui::TextDisabled("Showing %d of %d items", static_cast<int>(catalog.size()),
            static_cast<int>(session.items().items().size()));
        ImGui::SameLine();
        ImGui::SetNextItemWidth(110.0f);
        ImGui::InputInt("Amount##master-item-add-qty", &masterItemAddQuantity_, 1, 10);
        masterItemAddQuantity_ = std::clamp(masterItemAddQuantity_, 1, 1000000);
        ImGui::SameLine();
        if (ImGui::Button(("Add " + std::to_string(masterItemAddQuantity_) +
                " of each filtered (" + std::to_string(catalog.size()) + ")").c_str())) {
            int added = 0;
            for (const auto* item : catalog)
                if (addToDraft(*item, masterItemAddQuantity_)) ++added;
            message_ = "Added " + std::to_string(masterItemAddQuantity_) + "x each of " +
                std::to_string(added) + " filtered item(s) to the pack.";
        }
        ImGui::SameLine();
        ImGui::TextDisabled("Carry weight is uncapped in Master Mode.");

        if (ImGui::BeginChild("master-item-list", ImVec2(0.0f, 280.0f), ImGuiChildFlags_Borders)) {
            if (ImGui::BeginTable("master-items", 4,
                ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp)) {
                ImGui::TableSetupColumn("Item");
                ImGui::TableSetupColumn("Category");
                ImGui::TableSetupColumn("Owned");
                ImGui::TableSetupColumn("Action");
                ImGui::TableHeadersRow();
                for (const auto* item : catalog) {
                    int owned = 0;
                    if (const auto ownedIt = ownedCounts.find(item->id);
                        ownedIt != ownedCounts.end())
                        owned = ownedIt->second;
                    ImGui::PushID(item->id.c_str());
                    ImGui::TableNextRow();
                    ImGui::TableNextColumn(); ImGui::TextUnformatted(item->name.c_str());
                    ImGui::TableNextColumn(); ImGui::TextUnformatted(item->category.c_str());
                    ImGui::TableNextColumn(); ImGui::Text("%d", owned);
                    ImGui::TableNextColumn();
                    const std::string addLabel = "Add x" + std::to_string(masterItemAddQuantity_);
                    if (ImGui::Button(addLabel.c_str())) {
                        if (addToDraft(*item, masterItemAddQuantity_))
                            message_ = "Added " + std::to_string(masterItemAddQuantity_) +
                                "x " + item->name + ".";
                        else
                            message_ = "Could not add " + item->name + ".";
                    }
                    ImGui::PopID();
                }
                ImGui::EndTable();
            }
        }
        ImGui::EndChild();
    }
}

void CharacterCreationScreen::draw(app::GameSession& session, app::AppScreen& screen) {
    ensureInitialized(session);

    const auto& data = session.data();
    const auto& races = data.races();
    const auto& backgrounds = data.backgrounds();
    const auto& templates = data.worldTemplates();
    if (races.empty() || backgrounds.empty()) {
        ImGui::TextWrapped("No character definitions are loaded.");
        return;
    }

    ImGui::SetNextWindowSize(ImVec2(1080, 760), ImGuiCond_FirstUseEver);
    beginMainScreen(masterMode_ ? "Master Mode - Character Creation" : "Character Creation - First Cultivation");
    pageHeader(masterMode_ ? "Master Mode" : "Character Creation",
        "Roll an origin, review your traits, and begin the journey");
    beginPanel("character-creation-panel", nullptr, ImVec2(0.0f, 0.0f), true);
    if (masterMode_) {
        ImGui::TextColored(tokens::Gold500,
            "Master Mode: roll or choose an origin, then freely edit attributes, characteristics, items, "
            "techniques, and methods before beginning.");
    } else {
        ImGui::TextWrapped("Choose an origin and background. Numeric attributes and potential grades are rolled separately; "
                           "lineage can pass grades, ranges, anatomy, senses, and rare outliers.");
    }

    {
        const char* steps[] = {"Origin", "Identity", "Traits", "Master"};
        const int stepCount = masterMode_ ? 4 : 3;
        step_ = std::clamp(step_, 0, stepCount - 1);
        for (int index = 0; index < stepCount; ++index) {
            if (index > 0) ImGui::SameLine();
            const bool active = step_ == index;
            if (active) {
                ImGui::PushStyleColor(ImGuiCol_Button, tokens::Gold700);
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, tokens::Gold500);
            }
            const std::string label = std::to_string(index + 1) + " " + steps[index];
            if (ImGui::Button(label.c_str())) step_ = index;
            if (active) ImGui::PopStyleColor(2);
        }
    }
    ImGui::Separator();

    bool regenerateRequested = false;
    if (step_ == 0) {
    if (!templates.empty()) {
        std::vector<const char*> templateNames;
        for (const auto& worldTemplate : templates) templateNames.push_back(worldTemplate.name.c_str());
        templateIndex_ = std::clamp(templateIndex_, 0, static_cast<int>(templateNames.size()) - 1);
        if (ImGui::Combo("World template", &templateIndex_, templateNames.data(),
                         static_cast<int>(templateNames.size()))) regenerateRequested = false;
    }

    if (ImGui::Checkbox("Use parent lineage", &useParents_)) {
        if (useParents_) rollParents(session);
        regenerateRequested = true;
    }

    if (!useParents_) {
        std::vector<const char*> raceNames;
        for (const auto& race : races) raceNames.push_back(race.name.c_str());
        raceIndex_ = std::clamp(raceIndex_, 0, static_cast<int>(raceNames.size()) - 1);
        if (ImGui::Combo("Race", &raceIndex_, raceNames.data(), static_cast<int>(raceNames.size()))) {
            subraceIndex_ = 0;
            regenerateRequested = true;
        }
        const auto& race = races[static_cast<std::size_t>(raceIndex_)];
        std::vector<const char*> subraceNames;
        for (const auto& subrace : race.subraces) subraceNames.push_back(subrace.name.c_str());
        subraceIndex_ = std::clamp(subraceIndex_, 0, static_cast<int>(subraceNames.size()) - 1);
        if (ImGui::Combo("Subrace", &subraceIndex_, subraceNames.data(),
                         static_cast<int>(subraceNames.size()))) regenerateRequested = true;
    } else {
        const auto comboRaceSubrace = [&](const char* label, int& raceIndex, int& subraceIndex) {
            std::vector<const char*> raceNames;
            for (const auto& race : races) raceNames.push_back(race.name.c_str());
            raceIndex = std::clamp(raceIndex, 0, static_cast<int>(raceNames.size()) - 1);
            const std::string raceLabel = std::string(label) + " race##" + label;
            bool changed = ImGui::Combo(raceLabel.c_str(), &raceIndex, raceNames.data(),
                                        static_cast<int>(raceNames.size()));
            const auto& race = races[static_cast<std::size_t>(raceIndex)];
            std::vector<const char*> subraceNames;
            for (const auto& subrace : race.subraces) subraceNames.push_back(subrace.name.c_str());
            subraceIndex = std::clamp(subraceIndex, 0, static_cast<int>(subraceNames.size()) - 1);
            const std::string subraceLabel = std::string(label) + " subrace##" + label;
            changed |= ImGui::Combo(subraceLabel.c_str(), &subraceIndex, subraceNames.data(),
                                    static_cast<int>(subraceNames.size()));
            return changed;
        };
        bool parentsChanged = comboRaceSubrace("Mother", motherRaceIndex_, motherSubraceIndex_);
        parentsChanged |= comboRaceSubrace("Father", fatherRaceIndex_, fatherSubraceIndex_);
        if (parentsChanged) {
            rollParents(session);
            regenerateRequested = true;
        }
        if (ImGui::Button("Roll new parents")) {
            rollParents(session);
            regenerateRequested = true;
        }
        ImGui::SameLine();
        systems::AncestryEngine ancestry(data, session.balance());
        const auto& motherRace = races[static_cast<std::size_t>(motherRaceIndex_)];
        const auto& fatherRace = races[static_cast<std::size_t>(fatherRaceIndex_)];
        if (ancestry.canPair(motherRace.id, fatherRace.id))
            ImGui::TextColored(tokens::Success, "Compatible lineage");
        else
            ImGui::TextColored(tokens::Cinnabar, "Incompatible lineage");
    }

    std::vector<const char*> backgroundNames;
    for (const auto& background : backgrounds) backgroundNames.push_back(background.name.c_str());
    backgroundIndex_ = std::clamp(backgroundIndex_, 0, static_cast<int>(backgroundNames.size()) - 1);
    if (ImGui::Combo("Background", &backgroundIndex_, backgroundNames.data(),
                     static_cast<int>(backgroundNames.size()))) regenerateRequested = true;
    }
    if (regenerateRequested) regenerate(session, false);
    if (step_ == 1) {
        ImGui::SetNextItemWidth(320.0f * uiScale());
        ImGui::InputText("Name", name_, sizeof(name_));
        ImGui::TextDisabled("Origin: %s | %s | Background: %s",
            draft_.raceName.c_str(), draft_.subraceName.c_str(), draft_.backgroundName.c_str());
        ImGui::TextDisabled("Attributes and potential grades were rolled for this origin. "
            "Use Traits to review them.");
        draft_.name = name_;
    }

    ImGui::Separator();
    if (step_ >= 2 && !draft_.attributes.empty()) {
        const auto derived = session.derived().compute(draft_);
        ImGui::Text("%s — %s", draft_.raceName.c_str(), draft_.subraceName.c_str());
        ImGui::SameLine();
        ImGui::TextDisabled("| Background: %s | Age %d / Lifespan %d", draft_.backgroundName.c_str(),
                            draft_.age, draft_.maximumLifespan);
        ImGui::TextDisabled("Potential grades are separate from numeric values. C is typical human potential.");
        ImGui::Text("Derived: Physical HP %.0f | Soul HP %.0f | Body Def %.1f | Soul Def %.1f | Speed %.2f | Move %.2f",
                    derived.maximumPhysicalHp, derived.maximumSoulHp, derived.bodyDefense,
                    derived.soulDefense, derived.attackSpeed, derived.movementSpeed);
        if (!draft_.ancestry.summary.empty()) ImGui::TextWrapped("Ancestry: %s", draft_.ancestry.summary.c_str());
        if (!draft_.history.empty()) ImGui::TextDisabled("%s", draft_.history.c_str());

        if (ImGui::BeginTable("attribute-table", 5,
            ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp)) {
            ImGui::TableSetupColumn("Core Attribute");
            ImGui::TableSetupColumn("Numeric");
            ImGui::TableSetupColumn("Potential");
            ImGui::TableSetupColumn("XP");
            ImGui::TableSetupColumn("Background Bonus");
            ImGui::TableHeadersRow();
            for (const auto& definition : data.attributes()) {
                const auto found = draft_.attributes.find(definition.id);
                if (found == draft_.attributes.end()) continue;
                const auto& state = found->second;
                ImGui::TableNextRow();
                ImGui::TableNextColumn(); ImGui::TextUnformatted(state.name.c_str());
                ImGui::TableNextColumn(); ImGui::Text("%.1f", core::effectiveAttributeValue(draft_, definition.id));
                ImGui::TableNextColumn();
                ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(
                    ImGui::GetColorU32(tokens::Paper100)), "%s", state.potentialGrade.c_str());
                ImGui::TableNextColumn(); ImGui::Text("%.1f", state.experience);
                ImGui::TableNextColumn();
                const auto bonus = backgrounds[static_cast<std::size_t>(backgroundIndex_)].attributeBonuses.find(definition.id);
                if (bonus != backgrounds[static_cast<std::size_t>(backgroundIndex_)].attributeBonuses.end())
                    ImGui::Text("+%.1f", bonus->second);
                else ImGui::TextDisabled("—");
            }
            ImGui::EndTable();
        }

        ImGui::Separator();
        ImGui::Text("Spiritual Root: %s grade | %.1f", draft_.spiritualRoot.grade.c_str(),
                    draft_.spiritualRoot.currentValue);
        if (draft_.spiritualRoot.neutral) ImGui::SameLine(0.0f, 16.0f), ImGui::TextDisabled("Neutral");
        else {
            ImGui::SameLine(0.0f, 16.0f);
            for (const auto& elementId : draft_.spiritualRoot.elementalLeanings) {
                if (const auto* element = data.element(elementId)) {
                    ImGui::SameLine();
                    ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(
                        ImGui::GetColorU32(tokens::Paper300)), "%s", element->name.c_str());
                }
            }
        }

        if (ImGui::CollapsingHeader("Elemental affinities")) {
            if (ImGui::BeginTable("affinity-table", 5, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg)) {
                ImGui::TableSetupColumn("Element"); ImGui::TableSetupColumn("Grade");
                ImGui::TableSetupColumn("Current"); ImGui::TableSetupColumn("Learning");
                ImGui::TableSetupColumn("Resist / Comp.");
                ImGui::TableHeadersRow();
                for (const auto& element : data.elements()) {
                    const auto affinity = draft_.affinities.find(element.id);
                    if (affinity == draft_.affinities.end()) continue;
                    ImGui::TableNextRow();
                    ImGui::TableNextColumn(); ImGui::TextUnformatted(element.name.c_str());
                    ImGui::TableNextColumn(); ImGui::TextUnformatted(affinity->second.grade.c_str());
                    ImGui::TableNextColumn(); ImGui::Text("%.1f", affinity->second.currentValue);
                    ImGui::TableNextColumn(); ImGui::Text("%.2f", affinity->second.learningSpeed);
                    ImGui::TableNextColumn(); ImGui::Text("%.2f / %.2f",
                        affinity->second.resistance, affinity->second.comprehension);
                }
                ImGui::EndTable();
            }
        }
        if (ImGui::CollapsingHeader("Anatomy")) {
            if (ImGui::BeginTable("anatomy-table", 4, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg)) {
                ImGui::TableSetupColumn("Node"); ImGui::TableSetupColumn("Category");
                ImGui::TableSetupColumn("Weight"); ImGui::TableSetupColumn("Integrity");
                ImGui::TableHeadersRow();
                for (const auto& [id, node] : draft_.anatomy.nodes) {
                    (void)id;
                    ImGui::TableNextRow();
                    ImGui::TableNextColumn(); ImGui::TextUnformatted(node.name.c_str());
                    ImGui::TableNextColumn(); ImGui::TextUnformatted(node.category.c_str());
                    ImGui::TableNextColumn(); ImGui::Text("%.2f", node.weight);
                    ImGui::TableNextColumn(); ImGui::Text("%.0f / %.0f%s", node.integrity,
                        node.maximumIntegrity, node.soulNode ? " (soul)" : "");
                }
                ImGui::EndTable();
            }
        }
    }

    if (masterMode_ && step_ == 3) drawMasterEditor(session);

    ImGui::Separator();
    if (!message_.empty()) ImGui::TextWrapped("%s", message_.c_str());
    if (rerollsRemaining() > 0) {
        ImGui::Text("Rerolls remaining: %d", rerollsRemaining());
        if (ImGui::Button("Reroll attributes and affinities")) regenerate(session, true);
    } else {
        ImGui::TextDisabled("No rerolls remaining");
    }
    if (!masterMode_)
        ImGui::Checkbox("Hardcore (permadeath, no manual saves)", &hardcore_);
    ImGui::SameLine();
    if (step_ > 0) {
        if (ImGui::Button("Back")) --step_;
        ImGui::SameLine();
    }
    if (step_ < (masterMode_ ? 3 : 2)) {
        if (ImGui::Button("Next")) ++step_;
        ImGui::SameLine();
    }
    ImGui::BeginDisabled(draft_.attributes.empty());
    if (ImGui::Button(masterMode_ ? "Begin Journey (Master Mode)" : "Begin Journey")) {
        const std::string templateId = templates.empty()
            ? "frontier" : templates[static_cast<std::size_t>(templateIndex_)].id;
        draft_.name = name_;
        core::syncGoldCoinsToInventory(draft_);
        session.beginNewGame(draft_, templateId, masterMode_, hardcore_ && !masterMode_);
        session.setStatus(masterMode_
            ? "The Master Mode journey begins with your edited character."
            : "The journey begins. Review the character sheet, then explore the world.");
        initialized_ = false;
        masterMode_ = false;
        screen = app::AppScreen::CharacterSheet;
    }
    ImGui::EndDisabled();
    disabledTooltip("Roll an origin before beginning the journey.");
    ImGui::SameLine();
    if (ImGui::Button("Back to Main Menu")) screen = app::AppScreen::MainMenu;
    endPanel();
    ImGui::End();
}

} // namespace terra::ui
