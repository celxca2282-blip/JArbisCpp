#include "jarbis/core/event_bus.hpp"

namespace jarbis::core {

EventBus& EventBus::instance() {
    static EventBus bus;
    return bus;
}

void EventBus::publish(Event event) {
    std::lock_guard<std::mutex> lock(mutex_);
    queue_.push_back(std::move(event));
    while (queue_.size() > kMaxQueue) {
        queue_.pop_front();
    }
}

std::vector<Event> EventBus::poll_all() {
    std::lock_guard<std::mutex> lock(mutex_);
    std::vector<Event> out;
    out.reserve(queue_.size());
    while (!queue_.empty()) {
        out.push_back(std::move(queue_.front()));
        queue_.pop_front();
    }
    return out;
}

}  // namespace jarbis::core
