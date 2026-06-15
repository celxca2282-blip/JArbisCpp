#include "jarbis/commands/command_registry.hpp"

#include <sstream>

namespace jarbis::commands {

const std::vector<LocalPhrase>& local_phrases() {
    static const std::vector<LocalPhrase> phrases = {
        {"get_time", {"сколько времени", "который час", "какое время", "сколько сейчас времени"}},
        {"get_weather",
         {"какая погода", "погода", "погоду", "температура на улице", "на улице"}},
        {"lock_pc", {"заблокируй компьютер", "заблокируй пк", "lock pc", "заблокируй систему"}},
        {"open_explorer", {"открой проводник", "запусти проводник"}},
        {"open_settings",
         {"открой настройки", "открыть настройки", "настройки windows", "системные настройки"}},
        {"open_settings_bluetooth",
         {"настройки bluetooth", "настройки блютуз", "открой bluetooth", "открой блютуз"}},
        {"open_settings_wifi",
         {"настройки вайфай", "настройки wi fi", "настройки wifi", "настройки вай фай", "открой вайфай"}},
        {"open_settings_sound", {"настройки звука", "настройки звук", "открой настройки звука"}},
        {"open_settings_display", {"настройки дисплея", "настройки экрана", "настройки display"}},
        {"open_settings_privacy",
         {"настройки конфиденциальности", "настройки приватности", "настройки privacy"}},
        {"open_settings_apps", {"настройки приложений", "настройки apps", "настройки appsfeatures"}},
        {"open_settings_personalization",
         {"настройки персонализации", "настройки оформления", "настройки personalization"}},
        {"open_settings_update", {"настройки обновления", "настройки windows update", "центр обновления"}},
        {"open_settings_network", {"настройки сети", "настройки network", "настройки интернета"}},
        {"open_settings_power", {"настройки питания", "настройки сна", "настройки powersleep"}},
        {"open_settings_storage", {"настройки памяти", "настройки хранилища", "настройки storage"}},
        {"open_settings_datetime", {"настройки даты", "настройки времени", "настройки dateandtime"}},
        {"open_settings_notifications",
         {"настройки уведомлений", "открой уведомления", "открою уведомления"}},
        {"open_settings_troubleshoot",
         {"устранение неполадок", "средство устранения неполадок", "открой устранение неполадок"}},
        {"open_calculator", {"открой калькулятор", "запусти калькулятор"}},
        {"open_notepad", {"открой блокнот", "запусти блокнот"}},
        {"open_cmd", {"открой cmd", "открой консоль", "командная строка", "терминал"}},
        {"open_task_manager", {"диспетчер задач", "открой диспетчер задач", "task manager"}},
        {"open_browser", {"открой браузер", "запусти браузер", "открывай браузер"}},
        {"open_paint", {"открой paint", "открой паинт", "запусти paint", "запусти паинт"}},
        {"media_play_pause",
         {"пауза", "ваузы", "паузы", "затушка", "поставь на паузу", "продолжи", "продолжен", "лей",
          "плей", "воспроизведение"}},
        {"media_next", {"следующий трек", "переключи песню", "включи следующий"}},
        {"volume_mute", {"выключи звук", "муте", "выключи музыку", "без звука"}},
        {"clear_memory",
         {"очисти мою память", "забудь меня", "сотри профиль", "удали данные обо мне", "очисти память"}},
        {"start_work", {"начать работу", "рабочий режим", "start work"}},
    };
    return phrases;
}

const std::vector<std::pair<std::vector<std::string>, std::string>>& fuzzy_rules() {
    static const std::vector<std::pair<std::vector<std::string>, std::string>> rules = {
        {{"уведомлен"}, "open_settings_notifications"},
        {{"неполад", "устранен", "troubleshoot"}, "open_settings_troubleshoot"},
        {{"персонал", "оформлен", "personalization"}, "open_settings_personalization"},
        {{"wifi", "вай", "wi fi"}, "open_settings_wifi"},
        {{"bluetooth", "блюту"}, "open_settings_bluetooth"},
        {{"звук"}, "open_settings_sound"},
        {{"экран", "дисплей", "display"}, "open_settings_display"},
        {{"приложен", "appsfeatures"}, "open_settings_apps"},
        {{"обновлен", "windowsupdate"}, "open_settings_update"},
        {{"настройки сети", "settings network"}, "open_settings_network"},
        {{"питани", "powersleep", "настройки сна"}, "open_settings_power"},
        {{"хранилищ", "storage"}, "open_settings_storage"},
        {{"dateandtime", "настройки даты", "настройки времени"}, "open_settings_datetime"},
        {{"конфиденциаль", "приватност", "privacy"}, "open_settings_privacy"},
    };
    return rules;
}

std::string settings_target(const std::string& command_id) {
    static const std::vector<std::pair<std::string, std::string>> map = {
        {"open_settings", ""},
        {"open_settings_wifi", "network-wifi"},
        {"open_settings_bluetooth", "bluetooth"},
        {"open_settings_display", "display"},
        {"open_settings_sound", "sound"},
        {"open_settings_privacy", "privacy"},
        {"open_settings_apps", "appsfeatures"},
        {"open_settings_update", "windowsupdate"},
        {"open_settings_network", "network"},
        {"open_settings_power", "powersleep"},
        {"open_settings_storage", "storagesense"},
        {"open_settings_datetime", "dateandtime"},
        {"open_settings_notifications", "notifications"},
        {"open_settings_troubleshoot", "troubleshoot"},
        {"open_settings_personalization", "personalization"},
    };
    for (const auto& [id, target] : map) {
        if (id == command_id) {
            return target;
        }
    }
    return "";
}

std::string settings_response(const std::string& command_id) {
    static const std::vector<std::pair<std::string, std::string>> responses = {
        {"open_settings", "Открываю настройки Windows, сэр."},
        {"open_settings_wifi", "Открываю настройки Wi‑Fi, сэр."},
        {"open_settings_bluetooth", "Открываю настройки Bluetooth, сэр."},
        {"open_settings_display", "Открываю настройки экрана, сэр."},
        {"open_settings_sound", "Открываю настройки звука, сэр."},
        {"open_settings_privacy", "Открываю настройки конфиденциальности, сэр."},
        {"open_settings_apps", "Открываю настройки приложений, сэр."},
        {"open_settings_personalization", "Открываю настройки персонализации, сэр."},
        {"open_settings_update", "Открываю центр обновления Windows, сэр."},
        {"open_settings_network", "Открываю настройки сети, сэр."},
        {"open_settings_power", "Открываю настройки питания и сна, сэр."},
        {"open_settings_storage", "Открываю настройки хранилища, сэр."},
        {"open_settings_datetime", "Открываю настройки даты и времени, сэр."},
        {"open_settings_notifications", "Открываю настройки уведомлений, сэр."},
        {"open_settings_troubleshoot", "Открываю средство устранения неполадок, сэр."},
        {"open_explorer", "Открываю проводник, сэр."},
        {"open_calculator", "Открываю калькулятор, сэр."},
        {"open_notepad", "Открываю блокнот, сэр."},
        {"open_cmd", "Открываю командную строку, сэр."},
        {"open_task_manager", "Открываю диспетчер задач, сэр."},
        {"open_paint", "Открываю Paint, сэр."},
        {"open_browser", "Открываю браузер, сэр."},
    };
    for (const auto& [id, text] : responses) {
        if (id == command_id) {
            return text;
        }
    }
    return "Открываю настройки Windows, сэр.";
}

std::string build_llm_commands_section() {
    std::ostringstream oss;
    oss << "9. Доступные команды:\n"
        << "[EXEC:open_browser], [EXEC:lock_pc], [EXEC:get_weather], [EXEC:media_play_pause],\n"
        << "[EXEC:media_next], [EXEC:volume_mute], [EXEC:volume_X], где X — число от 0 до 100.\n"
        << "Звуковая матрица: [EXEC:app_volume_discord_40], [EXEC:app_mute_spotify],\n"
        << "[EXEC:app_unmute_discord], [EXEC:list_audio_sessions],\n"
        << "[EXEC:audio_device_headphones], [EXEC:audio_device_speakers].\n"
        << "Формат app_volume: app_volume_<имя>_<0-100>, имя латиницей: discord, chrome, steam, spotify, game.\n"
        << "10. Если пользователь просит «начать работу» — [EXEC:start_work].\n"
        << "11. Точечное открытие Windows (один подходящий тег):\n"
        << "[EXEC:open_explorer], [EXEC:open_settings], [EXEC:open_calculator], [EXEC:open_notepad],\n"
        << "[EXEC:open_cmd], [EXEC:open_task_manager], [EXEC:open_paint],\n"
        << "[EXEC:open_settings_wifi] — Wi‑Fi; [EXEC:open_settings_bluetooth] — Bluetooth;\n"
        << "[EXEC:open_settings_display] — экран; [EXEC:open_settings_sound] — звук;\n"
        << "[EXEC:open_settings_notifications] — уведомления;\n"
        << "[EXEC:open_settings_personalization] — персонализация;\n"
        << "[EXEC:open_settings_update] — обновления; [EXEC:open_settings_network] — сеть;\n"
        << "[EXEC:open_settings_power] — питание; [EXEC:open_settings_storage] — хранилище;\n"
        << "[EXEC:open_settings_datetime] — дата/время; [EXEC:open_settings_privacy] — конфиденциальность;\n"
        << "[EXEC:open_settings_troubleshoot] — устранение неполадок.\n"
        << "Пример: «открой bluetooth» → [EXEC:open_settings_bluetooth].\n"
        << "18. Программы (Discord, Steam, Telegram, Cursor) — [OPEN_APP:название латиницей].\n"
        << "19. Закрыть/свернуть: [CLOSE_APP:discord], [MINIMIZE_APP:spotify].\n"
        << "20. Не используй [SEARCH:] для открытия приложений.\n"
        << "21. Теги в квадратных скобках: [EXEC:...], [OPEN_APP:...], [CLOSE_APP:...], [MINIMIZE_APP:...], [SEARCH:...].\n"
        << "22. «плеер» / «mumu» → [OPEN_APP:mumu player], не media_play_pause.\n"
        << "23. «vanguard» → [OPEN_APP:riot client].\n"
        << "24. «яндекс музыка» → [OPEN_APP:yandex music]. capcut → [OPEN_APP:capcut].\n"
        << "25. Не выдумывай пути к .exe — только [OPEN_APP:имя].\n"
        << "26. [SAVE_MEMORY:...] только при «меня зовут», «запомни что».\n"
        << "27. Обращайся «сэр». Одна команда за ответ.\n"
        << "28. Клавиатура: [EXEC:keyboard_press:ctrl+c], [EXEC:keyboard_hold:shift], [EXEC:keyboard_release:shift].\n"
        << "29. Мышь: [EXEC:mouse_click:left], [EXEC:mouse_scroll:down], [EXEC:mouse_hold:right].\n"
        << "30. Окна: [EXEC:restore_all_windows], [EXEC:resize_window:smaller|bigger].\n";
    return oss.str();
}

}  // namespace jarbis::commands
