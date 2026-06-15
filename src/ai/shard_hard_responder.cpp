#include "jarbis/ai/shard_hard_responder.hpp"

#include "jarbis/ai/ollama_client.hpp"
#include "jarbis/config.hpp"
#include "jarbis/util/logger.hpp"
#include "jarbis/util/string_utils.hpp"

#include <nlohmann/json.hpp>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <random>
#include <unordered_map>
#include <vector>

namespace jarbis::ai {

namespace {

// Запрещённые темы в пуле (без regex — безопасно для UTF-8)
const char* kBlockedWords[] = {
    "мам", "мать", "бат", "отец", "родител", "бабуш", "дедуш", "сестр", "брат", "семь",
};

const std::unordered_map<std::string, std::vector<std::string>> kDefaultLines = {
    {"startup", {"Shard Hard активен. Заполните data/shard_hard_lines.json своими фразами."}},
    {"command_ok", {"Готово. Дальше без меня справитесь, наверное."}},
    {"command_fail", {"Не вышло. Попробуйте ещё раз."}},
    {"unknown", {"Не понял. Скажите проще или добавьте фразы в локальный пул."}},
    {"no_pool",
     {"Локальный пул пуст. Скопируйте data/shard_hard_lines.json.example "
      "в data/shard_hard_lines.json и добавьте свои фразы."}},
};

struct PoolCache {
    std::unordered_map<std::string, std::vector<std::string>> categories;
    double mtime = 0.0;
    bool from_file = false;
};

PoolCache g_pool;
bool g_pool_loaded = false;

// Проверяет строку на запрещённые слова
bool filter_line(const std::string& line) {
    if (line.empty()) {
        return false;
    }
    const auto lower = strutil::to_lower(line);
    for (const char* word : kBlockedWords) {
        if (strutil::contains_substr(lower, word)) {
            return false;
        }
    }
    return true;
}

double file_mtime(const std::filesystem::path& path) {
    try {
        if (!std::filesystem::exists(path)) {
            return 0.0;
        }
        return static_cast<double>(
            std::chrono::duration_cast<std::chrono::seconds>(
                std::filesystem::last_write_time(path).time_since_epoch())
                .count());
    } catch (...) {
        return 0.0;
    }
}

// Загружает JSON-пул с кэшем по mtime
const PoolCache& load_pool(bool force = false) {
    const auto path = config().data_dir / "shard_hard_lines.json";
    const double mtime = file_mtime(path);

    if (!force && g_pool_loaded && g_pool.mtime == mtime) {
        return g_pool;
    }

    g_pool = {};
    g_pool.mtime = mtime;

    if (!std::filesystem::exists(path)) {
        for (const auto& [key, lines] : kDefaultLines) {
            g_pool.categories[key] = lines;
        }
        g_pool_loaded = true;
        return g_pool;
    }

    try {
        std::ifstream in(path);
        nlohmann::json j;
        in >> j;
        if (j.contains("categories") && j["categories"].is_object()) {
            for (auto it = j["categories"].begin(); it != j["categories"].end(); ++it) {
                if (!it.value().is_array()) {
                    continue;
                }
                std::vector<std::string> lines;
                for (const auto& item : it.value()) {
                    const auto line = strutil::trim(item.get<std::string>());
                    if (!line.empty() && filter_line(line)) {
                        lines.push_back(line);
                    }
                }
                if (!lines.empty()) {
                    g_pool.categories[it.key()] = std::move(lines);
                }
            }
        }
        g_pool.from_file = true;
        JLOG_INFO("Загружен shard_hard пул: %zu категорий", g_pool.categories.size());
    } catch (const std::exception& e) {
        JLOG_WARN("shard_hard_lines: %s", e.what());
        for (const auto& [key, lines] : kDefaultLines) {
            g_pool.categories[key] = lines;
        }
    }

    g_pool_loaded = true;
    return g_pool;
}

std::string pick_random(const std::vector<std::string>& lines) {
    if (lines.empty()) {
        return {};
    }
    static std::mt19937 rng{std::random_device{}()};
    std::uniform_int_distribution<size_t> dist(0, lines.size() - 1);
    return lines[dist(rng)];
}

// Случайная фраза из категории с fallback
std::string pick_line(const std::string& category, const std::string& fallback = "unknown") {
    const auto& pool = load_pool();
    const std::string keys[] = {category, fallback, "unknown", "no_pool"};
    for (const auto& key : keys) {
        auto it = pool.categories.find(key);
        if (it != pool.categories.end() && !it->second.empty()) {
            return pick_random(it->second);
        }
        auto def = kDefaultLines.find(key);
        if (def != kDefaultLines.end() && !def->second.empty()) {
            return pick_random(def->second);
        }
    }
    return kDefaultLines.at("unknown").front();
}

}  // namespace

bool shard_hard_pool_is_empty() {
    const auto path = config().data_dir / "shard_hard_lines.json";
    if (!std::filesystem::exists(path)) {
        return true;
    }
    const auto& pool = load_pool();
    return pool.categories.empty();
}

std::string shard_hard_startup_line() {
    return pick_line("startup", "unknown");
}

std::string shard_hard_respond(const std::string& user_text, const std::string* local_result,
                               bool local_failed) {
    if (local_failed) {
        return pick_line("command_fail");
    }

    if (local_result != nullptr) {
        const auto& pool = load_pool();
        auto it = pool.categories.find("command_ok");
        if (it != pool.categories.end() && !it->second.empty()) {
            return pick_line("command_ok");
        }
        return *local_result;
    }

    // Свободная фраза: Ollama, иначе пул
    if (ollama_is_available()) {
        const auto ollama_text = ollama_chat(user_text);
        if (!ollama_text.empty() && filter_line(ollama_text)) {
            return ollama_text;
        }
    }

    if (shard_hard_pool_is_empty()) {
        return pick_line("no_pool");
    }

    return pick_line("unknown");
}

}  // namespace jarbis::ai
