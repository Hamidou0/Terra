#pragma once

#include "app/GameSession.h"

#include <string>

namespace terra::ui {

class CharacterSheetScreen {
public:
    void draw(app::GameSession& session, app::AppScreen& screen);

private:
    int trainingTechniqueIndex_{0};
    int trainingContextIndex_{0};
    int trainingHours_{1};
    char creationName_[64]{};
    int creationElementIndex_{0};
    int creationRoleIndex_{0};
    float creationPhysical_{0.0f};
    float creationSoul_{0.0f};
    float creationDefenseP_{0.0f};
    float creationDefenseS_{0.0f};
    float creationSpeed_{1.0f};
    float creationQiCost_{0.0f};
    float creationStaminaCost_{0.0f};
    int affinityStudyIndex_{0};
    int affinityStudyHours_{1};
};

} // namespace terra::ui
