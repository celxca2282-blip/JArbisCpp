#pragma once

#include "jarbis/core/gui_engine.hpp"

#include <deque>
#include <mutex>
#include <string>
#include <vector>

namespace jarbis::core {

// Типы событий ассистента (как в Python event_bus.py)
enum class EventType {
    StatusChanged,
    SttRaw,
    SttNormalized,
    Response,
    Error,
    LogLine,
    MicLevel,
    EngineStarted,
    EngineStopped,
    ScenarioStepStarted,
    ScenarioCompleted,
};

struct Event {
    EventType type = EventType::LogLine;
    AssistantStatus status = AssistantStatus::Idle;
    float level = 0.f;
    std::string text;
    // Метаданные сценариев для Python GUI
    int step_index = 0;
    int step_total = 0;
    std::string scenario_id;
    std::string scenario_name;
    bool scenario_success = true;
};

// Потокобезопасная очередь событий GUI ↔ движок
class EventBus {
public:
    static EventBus& instance();

    void publish(Event event);
    std::vector<Event> poll_all();

private:
    EventBus() = default;

    std::mutex mutex_;
    std::deque<Event> queue_;
    static constexpr size_t kMaxQueue = 200;
};

}  // namespace jarbis::core
