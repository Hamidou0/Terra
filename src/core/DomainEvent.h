#pragma once

#include <string>

namespace terra::core {

enum class DomainEventType {
    CharacterCreated,
    Meditation,
    Breakthrough,
    MethodChanged,
    Training,
    AffinityStudy,
    Food,
    Combat,
    Item,
    World,
    Save,
    Load,
    Custom
};

struct DomainEvent {
    long long day{};
    DomainEventType type{DomainEventType::Custom};
    std::string message;
};

} // namespace terra::core
