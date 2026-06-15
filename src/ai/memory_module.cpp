#include "jarbis/ai/memory_module.hpp"

#include "jarbis/config.hpp"
#include "jarbis/util/logger.hpp"

#include <nlohmann/json.hpp>

#include <filesystem>
#include <fstream>

namespace jarbis::ai {

namespace {

nlohmann::json load_profile() {
    try {
        const auto path = config().user_profile_path;
        if (!std::filesystem::exists(path)) {
            return nlohmann::json{{"user_info", nlohmann::json::object()}};
        }
        std::ifstream in(path);
        nlohmann::json j;
        in >> j;
        if (!j.is_object()) {
            return nlohmann::json{{"user_info", nlohmann::json::object()}};
        }
        if (!j.contains("user_info") || !j["user_info"].is_object()) {
            j["user_info"] = nlohmann::json::object();
        }
        return j;
    } catch (const std::exception& e) {
        JLOG_ERROR("load_profile: %s", e.what());
        return nlohmann::json{{"user_info", nlohmann::json::object()}};
    }
}

bool write_profile(const nlohmann::json& profile) {
    try {
        ensure_data_dirs();
        std::ofstream out(config().user_profile_path);
        out << profile.dump(2);
        return true;
    } catch (const std::exception& e) {
        JLOG_ERROR("write_profile: %s", e.what());
        return false;
    }
}

}  // namespace

bool save_memory_fact(const std::string& key, const std::string& value) {
    if (key.empty() || value.empty()) {
        return false;
    }
    auto profile = load_profile();
    profile["user_info"][key] = value;
    if (write_profile(profile)) {
        JLOG_INFO("Память: %s = %s", key.c_str(), value.c_str());
        return true;
    }
    return false;
}

std::string get_memory_string() {
    const auto profile = load_profile();
    const auto& info = profile["user_info"];
    if (!info.is_object() || info.empty()) {
        return "Известные факты о пользователе: нет сохранённых данных.";
    }
    std::string out = "Известные факты о пользователе:\n";
    for (auto it = info.begin(); it != info.end(); ++it) {
        out += "- " + it.key() + ": " + it.value().get<std::string>() + "\n";
    }
    return out;
}

std::string clear_user_memory() {
    try {
        if (write_profile(nlohmann::json{{"user_info", nlohmann::json::object()}})) {
            JLOG_INFO("Профиль пользователя очищен");
            return "Вся память о вас успешно стёрта, сэр. Локальный профиль пуст.";
        }
    } catch (const std::exception& e) {
        JLOG_ERROR("clear_user_memory: %s", e.what());
    }
    return "Не удалось очистить профиль, сэр.";
}

}  // namespace jarbis::ai
