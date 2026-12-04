#pragma once

#include "app/GameSession.h"

#include <string>

namespace terra::ui {

class CharacterSheetScreen {
public:
    void draw(app::GameSession& session, app::AppScreen& screen);

private:
    int trainingTechniqueIndex_{0};
    int trainingHours_{1};
    std::string activeTrainingTechniqueId_;
    int activeTrainingTotalHours_{0};
    int activeTrainingCompletedHours_{0};
    std::string lastTrainingMessage_;
    int affinityStudyIndex_{0};
    int affinityStudyHours_{1};
    std::string lastAffinityMessage_;
};

} // namespace terra::ui
