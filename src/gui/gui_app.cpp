#include "jarbis/gui/gui_app.hpp"

#include "jarbis/gui/gui_hud_bg.hpp"
#include "jarbis/gui/gui_theme_ctrl.hpp"
#include "jarbis/gui/gui_tray_icon.hpp"

#include "jarbis/commands/app_scanner.hpp"
#include "jarbis/commands/audio_mixer.hpp"
#include "jarbis/commands/game_scanner.hpp"
#include "jarbis/commands/scenario_store.hpp"
#include "jarbis/commands/scenario_runner.hpp"
#include "jarbis/commands/user_apps_store.hpp"
#include "jarbis/core/performance_profiles.hpp"
#include "jarbis/config.hpp"
#include "jarbis/ai/personality_profiles.hpp"
#include "jarbis/core/gui_engine.hpp"
#include "jarbis/core/event_bus.hpp"
#include "jarbis/gui/gui_dialogs.hpp"
#include "jarbis/gui/hud_paint.hpp"
#include "jarbis/gui/theme.hpp"
#include "jarbis/util/logger.hpp"
#include "jarbis/util/string_utils.hpp"
#include "jarbis/voice/voice_bridge.hpp"

#include <nlohmann/json.hpp>

#include <windows.h>
#include <shellapi.h>
#include <commctrl.h>
#include <commdlg.h>
#include <richedit.h>
#include <objidl.h>
#include <gdiplus.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#pragma comment(lib, "gdiplus.lib")
#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "comdlg32.lib")

namespace jarbis::gui {

namespace {

constexpr UINT WM_APP_REFRESH = WM_APP + 1;
constexpr UINT WM_TRAYICON = WM_APP + 2;
constexpr UINT WM_APP_MIC_DONE = WM_APP + 3;
constexpr UINT WM_APP_VOICE_PREVIEW_DONE = WM_APP + 4;
constexpr UINT WM_APP_VOICE_DOWNLOAD_DONE = WM_APP + 5;
constexpr UINT ID_TRAY = 1;
constexpr UINT_PTR ID_TIMER_ORB = 901;
constexpr UINT_PTR ID_TIMER_POLL = 902;
constexpr UINT_PTR ID_TIMER_BG = 903;

enum Page { PageDashboard, PageApps, PageScenarios, PageSettings, PageLogs, PageCount };

constexpr UINT_PTR ID_TIMER_LOGS = 904;

static const wchar_t* kNavLabels[] = {L"◉ Обзор", L"⬡ Ярлыки", L"⤴ Сценарии", L"⚙ Настройки", L"☰ Логи"};
constexpr wchar_t PAGE_CLASS[] = L"JArbisHudPage";
constexpr wchar_t SETTINGS_SCROLL_CLASS[] = L"JArbisSettingsScroll";
constexpr int SETTINGS_INNER_H = 1280;

struct SettingsScrollState {
    HWND inner = nullptr;
    int scroll_y = 0;
    int max_scroll = 0;
};

enum {
    IDC_NAV_BASE = 100,
    IDC_ORB = 200,
    IDC_STAT_ENGINE = 210,
    IDC_STAT_MODE = 211,
    IDC_STAT_APPS = 212,
    IDC_STAT_WAKE = 213,
    IDC_BTN_START = 220,
    IDC_BTN_STOP = 221,
    IDC_BTN_MIC = 222,
    IDC_LBL_USER = 230,
    IDC_LBL_ASSISTANT = 231,
    IDC_CMD_EDIT = 240,
    IDC_CMD_SEND = 241,
    IDC_EVENT_LOG = 242,
    IDC_BTN_CLEAR_LOG = 243,
    IDC_APPS_LIST = 300,
    IDC_BTN_SCAN_GAMES = 301,
    IDC_BTN_APP_ADD = 302,
    IDC_BTN_APP_DEL = 303,
    IDC_BTN_APP_IMPORT = 304,
    IDC_BTN_APP_DEL_SCAN = 305,
    IDC_APPS_SEARCH = 306,
    IDC_LBL_APPS_COUNT = 307,
    IDC_SCEN_LIST = 400,
    IDC_SCEN_NAME = 410,
    IDC_SCEN_DESC = 411,
    IDC_SCEN_TRIGGERS = 412,
    IDC_SCEN_STEPS = 413,
    IDC_SCEN_ENABLED = 414,
    IDC_BTN_SCEN_SAVE = 415,
    IDC_BTN_SCEN_NEW = 416,
    IDC_BTN_SCEN_DEL = 417,
    IDC_SCEN_STOP_ERR = 418,
    IDC_BTN_SCEN_RUN = 419,
    IDC_SCEN_STEP_LIST = 420,
    IDC_SCEN_STEP_TYPE = 421,
    IDC_SCEN_STEP_PARAM = 422,
    IDC_SCEN_STEP_DELAY = 423,
    IDC_BTN_STEP_ADD = 424,
    IDC_BTN_STEP_DEL = 425,
    IDC_SET_WAKE = 500,
    IDC_SET_MODEL = 501,
    IDC_SET_APIKEY = 502,
    IDC_SET_PERF = 504,
    IDC_SET_PERSONALITY = 505,
    IDC_BTN_RESCAN_APPS = 506,
    IDC_LBL_INDEX = 507,
    IDC_SET_OLLAMA_URL = 508,
    IDC_SET_OLLAMA_MODEL = 509,
    IDC_SET_SHARD_CONSENT = 510,
    IDC_SET_AUTO_START = 511,
    IDC_SET_MINIMIZE_TRAY = 512,
    IDC_LBL_ORB_STATUS = 234,
    IDC_LBL_MIC_STATUS = 235,
    IDC_SET_SAVE = 503,
    IDC_LOG_VIEW = 600,
    IDC_BTN_LOG_REFRESH = 601,
    IDC_BTN_LOG_EXPORT = 602,
    IDC_LBL_LOG_INFO = 603,
    IDC_PANEL_ORB = 610,
    IDC_PANEL_DIALOG = 611,
    IDC_MODE_FAST = 620,
    IDC_MODE_QUALITY = 621,
    IDC_MODE_HARD = 622,
    IDC_BTN_DELETE_INDEX = 623,
    IDC_BTN_DELETE_MANUAL = 624,
    IDC_LBL_MANUAL_COUNT = 625,
    IDC_SET_STT_MODEL = 630,
    IDC_SET_MIC = 631,
    IDC_SET_VOICE_PRESET = 632,
    IDC_SET_TTS_RATE = 633,
    IDC_SET_WAKE_ENGINE = 634,
    IDC_BTN_VOICE_PREVIEW = 635,
    IDC_BTN_VOICE_DOWNLOAD = 636,
    IDC_LBL_VOICE_STATUS = 637,
    IDC_BTN_SET_RESET = 638,
    IDC_SET_STT_FORCE_CPU = 639,
    IDC_SET_VOICE_BACKEND = 640,
    IDC_LBL_STT_STATUS = 641,
    IDC_BTN_LOG_TAIL = 642,
    IDC_BTN_MIC_TEST = 645,
    IDC_LBL_MIC_SETTING = 646,
    IDC_SET_AUDIO_OUT = 647,
    IDC_LBL_AUDIO_SETTING = 648,
};

struct AppUi {
    HWND hwnd = nullptr;
    HWND pages[PageCount]{};
    HWND hud_bg[PageCount]{};
    HWND nav_btns[PageCount]{};
    HWND top_title = nullptr;
    HWND lbl_personality_badge = nullptr;
    HWND lbl_voice_backend = nullptr;
    HWND orb = nullptr;
    HWND lbl_orb_status = nullptr;
    HWND lbl_mic_status = nullptr;
    float orb_phase = 0.f;
    float bg_phase = 0.f;
    bool mic_testing = false;
    std::string mic_test_result;
    std::wstring stat_values[4];
    COLORREF stat_accents[4]{};
    std::string perf_mode;
    HWND mode_cards[3]{};
    HWND panel_orb = nullptr;
    HWND panel_dialog = nullptr;
    HWND bubble_user = nullptr;
    HWND bubble_assistant = nullptr;
    std::wstring bubble_user_text = L"—";
    std::wstring bubble_assistant_text = L"—";
    HWND stat_labels[4]{};
    HWND cmd_edit = nullptr;
    HWND event_log = nullptr;
    size_t event_log_rendered = 0;
    size_t logs_rendered_count = 0;
    std::string logs_first_line;
    HWND apps_list = nullptr;
    HWND apps_search = nullptr;
    HWND lbl_apps_count = nullptr;
    HWND scen_list = nullptr;
    HWND scen_name = nullptr;
    HWND scen_desc = nullptr;
    HWND scen_triggers = nullptr;
    HWND scen_steps_list = nullptr;
    HWND scen_step_type = nullptr;
    HWND scen_step_param = nullptr;
    HWND scen_step_delay = nullptr;
    HWND scen_enabled = nullptr;
    HWND scen_stop_on_error = nullptr;
    std::vector<commands::ScenarioStep> scen_steps_buffer;
    std::string scen_selected_id;
    std::vector<std::string> scen_ids;
    std::vector<std::string> app_ids;
    HWND set_wake = nullptr;
    HWND set_model = nullptr;
    HWND set_apikey = nullptr;
    HWND set_personality = nullptr;
    HWND set_ollama_url = nullptr;
    HWND set_ollama_model = nullptr;
    HWND set_shard_consent = nullptr;
    HWND set_auto_start = nullptr;
    HWND set_minimize_tray = nullptr;
    HWND lbl_index_count = nullptr;
    HWND lbl_manual_count = nullptr;
    HWND settings_scroll = nullptr;
    HWND settings_inner = nullptr;
    HWND set_stt_model = nullptr;
    HWND set_stt_force_cpu = nullptr;
    HWND set_voice_backend = nullptr;
    HWND lbl_stt_status = nullptr;
    HWND lbl_version = nullptr;
    HWND lbl_mic_setting = nullptr;
    bool settings_mic_testing = false;
    HWND set_mic = nullptr;
    HWND set_voice_preset = nullptr;
    HWND set_tts_rate = nullptr;
    HWND set_wake_engine = nullptr;
    HWND lbl_voice_status = nullptr;
    HWND lbl_log_info = nullptr;
    bool logs_follow_tail = true;
    WNDPROC log_view_proc = nullptr;
    std::vector<voice::VoicePreset> voice_presets;
    std::vector<std::string> voice_preset_ids;
    bool voice_downloading = false;
    bool voice_previewing = false;
    std::vector<std::string> mic_device_ids;
    std::vector<std::string> output_device_ids;
    HWND set_audio_out = nullptr;
    HWND lbl_audio_setting = nullptr;
    HWND log_view = nullptr;
    core::GuiEngine engine;
    Page current = PageDashboard;
    NOTIFYICONDATAW tray{};
    bool tray_added = false;
    HICON tray_icon_idle = nullptr;
    HICON tray_icon_listen = nullptr;
    bool tray_listening = false;
    HFONT font_body = nullptr;
    HFONT font_heading = nullptr;
    HBRUSH brush_bg = nullptr;
    HBRUSH brush_panel = nullptr;
    ULONG_PTR gdi_token = 0;
};

AppUi* g_ui = nullptr;

static const wchar_t* kStatTitles[] = {L"ДВИЖОК", L"РЕЖИМ", L"ЯРЛЫКИ", L"WAKE-WORD"};
static const wchar_t* kStatIcons[] = {L"⏻", L"◆", L"⬡", L"◎"};

void refresh_logs(AppUi* ui);
void refresh_dashboard(AppUi* ui);
void reload_settings_form(AppUi* ui);
void reset_gui_settings_ui(AppUi* ui);
bool export_log_file(HWND hwnd);
void update_tray_icon(AppUi* ui);
void set_text(HWND hwnd, const std::wstring& text);

// Применяет выбранный микрофон без полного сохранения настроек
void apply_mic_selection(AppUi* ui) {
    if (!ui || !ui->set_mic) {
        return;
    }
    const int sel = static_cast<int>(SendMessageW(ui->set_mic, CB_GETCURSEL, 0, 0));
    if (sel < 0 || sel >= static_cast<int>(ui->mic_device_ids.size())) {
        return;
    }
    const std::string mic_id = ui->mic_device_ids[static_cast<size_t>(sel)];
    if (mic_id == config().stt_input_device) {
        return;
    }
    if (update_env_key("STT_INPUT_DEVICE", mic_id)) {
        reload_config();
        ui->engine.reload_runtime();
        if (ui->lbl_mic_setting) {
            wchar_t buf[128]{};
            SendMessageW(ui->set_mic, CB_GETLBTEXT, sel, reinterpret_cast<LPARAM>(buf));
            set_text(ui->lbl_mic_setting, std::wstring(L"✓ Микрофон: ") + buf + L" — применён");
        }
    }
}

std::wstring utf8_to_wide(const std::string& s) {
    if (s.empty()) {
        return {};
    }
    const int len = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, nullptr, 0);
    std::wstring out(len - 1, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, out.data(), len);
    return out;
}

std::string wide_to_utf8(const std::wstring& w) {
    if (w.empty()) {
        return {};
    }
    const int len = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), -1, nullptr, 0, nullptr, nullptr);
    std::string out(len - 1, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), -1, out.data(), len, nullptr, nullptr);
    return out;
}

COLORREF parse_color(const wchar_t* hex) {
    if (!hex || hex[0] != L'#') {
        return RGB(20, 20, 20);
    }
    const unsigned long v = wcstoul(hex + 1, nullptr, 16);
    return RGB((v >> 16) & 0xFF, (v >> 8) & 0xFF, v & 0xFF);
}

COLORREF parse_color_utf8(const char* hex) {
    return parse_color(utf8_to_wide(hex).c_str());
}

// Прокрутка длинной страницы настроек
LRESULT CALLBACK SettingsScrollProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    auto* st = reinterpret_cast<SettingsScrollState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    switch (msg) {
        case WM_ERASEBKGND:
            if (g_ui) {
                RECT rc;
                GetClientRect(hwnd, &rc);
                HBRUSH br = CreateSolidBrush(parse_color(theme::COLOR_BG));
                FillRect(reinterpret_cast<HDC>(wParam), &rc, br);
                DeleteObject(br);
                return 1;
            }
            break;
        case WM_SIZE:
            if (st && st->inner) {
                RECT rc;
                GetClientRect(hwnd, &rc);
                st->max_scroll = SETTINGS_INNER_H - rc.bottom;
                if (st->max_scroll < 0) {
                    st->max_scroll = 0;
                }
                if (st->scroll_y > st->max_scroll) {
                    st->scroll_y = st->max_scroll;
                    SetWindowPos(st->inner, nullptr, 0, -st->scroll_y, 0, 0, SWP_NOSIZE | SWP_NOZORDER);
                }
            }
            return 0;
        case WM_MOUSEWHEEL:
            if (st && st->inner) {
                const int delta = GET_WHEEL_DELTA_WPARAM(wParam);
                st->scroll_y -= delta / 4;
                if (st->scroll_y < 0) {
                    st->scroll_y = 0;
                }
                if (st->scroll_y > st->max_scroll) {
                    st->scroll_y = st->max_scroll;
                }
                SetWindowPos(st->inner, nullptr, 0, -st->scroll_y, 0, 0, SWP_NOSIZE | SWP_NOZORDER);
                return 0;
            }
            break;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

// Фон страниц — отдельный HWND под контролами (см. gui_hud_bg.cpp)
LRESULT CALLBACK PageWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == WM_ERASEBKGND) {
        return 1;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

HWND make_stat_tile(HWND parent, int id, int x, int y, int w, int h) {
    return CreateWindowExW(0, L"STATIC", L"", WS_CHILD | WS_VISIBLE | SS_OWNERDRAW, x, y, w, h, parent,
                           reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), nullptr, nullptr);
}

HWND make_panel(HWND parent, int id, int x, int y, int w, int h) {
    return CreateWindowExW(0, L"STATIC", L"", WS_CHILD | WS_VISIBLE | SS_OWNERDRAW, x, y, w, h, parent,
                           reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), nullptr, nullptr);
}

HWND make_mode_card(HWND parent, int id, int x, int y, int w, int h) {
    return CreateWindowExW(0, L"BUTTON", L"", WS_CHILD | WS_VISIBLE | BS_OWNERDRAW | BS_PUSHBUTTON, x, y, w, h,
                           parent, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), nullptr, nullptr);
}

void layout_page_hud_bg(HWND page, HWND hud_bg) {
    if (!page || !hud_bg) {
        return;
    }
    RECT rc{};
    GetClientRect(page, &rc);
    SetWindowPos(hud_bg, HWND_BOTTOM, 0, 0, rc.right, rc.bottom, SWP_NOACTIVATE);
}

void select_perf_mode(AppUi* ui, const std::string& mode) {
    ui->perf_mode = core::normalize_performance_mode(mode);
    for (HWND card : ui->mode_cards) {
        if (card) {
            InvalidateRect(card, nullptr, FALSE);
        }
    }
}

void set_text(HWND hwnd, const std::wstring& text);

void refresh_settings_counts(AppUi* ui) {
    if (!ui) {
        return;
    }
    try {
        const auto count = commands::load_app_index().size();
        set_text(ui->lbl_index_count, L"Индекс приложений: " + std::to_wstring(count) + L" записей");
        if (ui->lbl_manual_count) {
            const int manual = commands::count_manual_apps();
            const int scanned = commands::count_scanned_apps();
            set_text(ui->lbl_manual_count,
                     L"Ручных ярлыков: " + std::to_wstring(manual) + L" · из скана: " + std::to_wstring(scanned));
        }
    } catch (...) {
    }
}

// Заполняет список микрофонов через Python-мост
void populate_mic_combo(AppUi* ui) {
    if (!ui || !ui->set_mic) {
        return;
    }
    SendMessageW(ui->set_mic, CB_RESETCONTENT, 0, 0);
    ui->mic_device_ids.clear();
    const auto devices = voice::list_input_devices();
    int selected = 0;
    for (size_t i = 0; i < devices.size(); ++i) {
        ui->mic_device_ids.push_back(devices[i].id);
        SendMessageW(ui->set_mic, CB_ADDSTRING, 0,
                     reinterpret_cast<LPARAM>(utf8_to_wide(devices[i].label).c_str()));
        if (devices[i].id == config().stt_input_device) {
            selected = static_cast<int>(i);
        }
    }
    SendMessageW(ui->set_mic, CB_SETCURSEL, selected, 0);
}

// Заполняет список устройств воспроизведения
void populate_output_combo(AppUi* ui) {
    if (!ui || !ui->set_audio_out) {
        return;
    }
    SendMessageW(ui->set_audio_out, CB_RESETCONTENT, 0, 0);
    ui->output_device_ids.clear();
    const auto devices = commands::list_output_devices();
    int selected = 0;
    for (size_t i = 0; i < devices.size(); ++i) {
        ui->output_device_ids.push_back(devices[i].id);
        SendMessageW(ui->set_audio_out, CB_ADDSTRING, 0,
                     reinterpret_cast<LPARAM>(utf8_to_wide(devices[i].label).c_str()));
        if (devices[i].id == config().audio_output_device) {
            selected = static_cast<int>(i);
        }
    }
    SendMessageW(ui->set_audio_out, CB_SETCURSEL, selected, 0);
}

// Применяет выбранное устройство вывода
void apply_output_selection(AppUi* ui) {
    if (!ui || !ui->set_audio_out) {
        return;
    }
    const int sel = static_cast<int>(SendMessageW(ui->set_audio_out, CB_GETCURSEL, 0, 0));
    if (sel < 0 || sel >= static_cast<int>(ui->output_device_ids.size())) {
        return;
    }
    const std::string dev_id = ui->output_device_ids[static_cast<size_t>(sel)];
    if (dev_id == config().audio_output_device) {
        return;
    }
    if (commands::set_default_output_device(dev_id) && update_env_key("AUDIO_OUTPUT_DEVICE", dev_id)) {
        reload_config();
        if (ui->lbl_audio_setting) {
            wchar_t buf[128]{};
            SendMessageW(ui->set_audio_out, CB_GETLBTEXT, sel, reinterpret_cast<LPARAM>(buf));
            set_text(ui->lbl_audio_setting, std::wstring(L"✓ Звук: ") + buf + L" — применён");
        }
    }
}

// Обновляет подпись статуса выбранного голоса
void update_voice_status_label(AppUi* ui) {
    if (!ui || !ui->lbl_voice_status) {
        return;
    }
    const int sel = static_cast<int>(SendMessageW(ui->set_voice_preset, CB_GETCURSEL, 0, 0));
    if (sel < 0 || sel >= static_cast<int>(ui->voice_presets.size())) {
        set_text(ui->lbl_voice_status, L"");
        return;
    }
    const auto& p = ui->voice_presets[static_cast<size_t>(sel)];
    std::wstring status;
    if (p.engine == "piper") {
        status = p.downloaded ? L"✓ Piper HD скачан — офлайн" : L"⚠ Нужно скачать Piper (~50 МБ)";
    } else if (p.engine == "edge") {
        status = L"● Edge-TTS HQ — нужен интернет";
    } else if (p.engine == "sapi") {
        status = L"○ Windows SAPI — встроенный, офлайн";
    } else {
        status = utf8_to_wide(p.label);
    }
    if (voice::uses_native_voice() && voice::preset_needs_python(p)) {
        status += L"  |  ⚠ В native-режиме недоступен — выберите Piper или VOICE_BACKEND=python";
    } else if (!voice::uses_native_voice() && p.engine == "edge") {
        status += L"  |  Требуется Python JArbis";
    }
    set_text(ui->lbl_voice_status, status);
}

// Заполняет комбо пресетов голосов через Python-мост
void populate_voice_presets(AppUi* ui) {
    if (!ui || !ui->set_voice_preset) {
        return;
    }
    SendMessageW(ui->set_voice_preset, CB_RESETCONTENT, 0, 0);
    ui->voice_presets.clear();
    ui->voice_preset_ids.clear();
    const auto presets = voice::list_voice_presets();
    for (const auto& p : presets) {
        ui->voice_presets.push_back(p);
        ui->voice_preset_ids.push_back(p.id);
        SendMessageW(ui->set_voice_preset, CB_ADDSTRING, 0,
                       reinterpret_cast<LPARAM>(utf8_to_wide(p.label).c_str()));
    }
    if (ui->voice_presets.empty()) {
        SendMessageW(ui->set_voice_preset, CB_ADDSTRING, 0,
                     reinterpret_cast<LPARAM>(utf8_to_wide(config().piper_voice).c_str()));
        ui->voice_preset_ids.push_back("fallback");
        voice::VoicePreset fallback;
        fallback.id = "fallback";
        fallback.label = config().piper_voice;
        fallback.engine = config().tts_engine;
        fallback.piper_voice = config().piper_voice;
        fallback.tts_voice = config().tts_voice;
        fallback.tts_rate = config().tts_rate;
        fallback.tts_pitch = config().tts_pitch;
        fallback.offline = true;
        fallback.downloaded = true;
        ui->voice_presets.push_back(fallback);
    }
    int selected = 0;
    for (size_t i = 0; i < ui->voice_presets.size(); ++i) {
        const auto& p = ui->voice_presets[i];
        if (p.engine == config().tts_engine && p.piper_voice == config().piper_voice &&
            p.tts_voice == config().tts_voice) {
            selected = static_cast<int>(i);
            break;
        }
    }
    if (selected == 0 && !ui->voice_presets.empty()) {
        for (size_t i = 0; i < ui->voice_presets.size(); ++i) {
            if (ui->voice_presets[i].piper_voice == config().piper_voice) {
                selected = static_cast<int>(i);
                break;
            }
        }
    }
    SendMessageW(ui->set_voice_preset, CB_SETCURSEL, selected, 0);
    if (selected >= 0 && selected < static_cast<int>(ui->voice_presets.size())) {
        set_text(ui->set_tts_rate, utf8_to_wide(ui->voice_presets[static_cast<size_t>(selected)].tts_rate));
    }
    update_voice_status_label(ui);
}

void refresh_stt_model_status(AppUi* ui) {
    if (!ui || !ui->lbl_stt_status) {
        return;
    }
    set_text(ui->lbl_stt_status, utf8_to_wide(voice::whisper_model_status_text()));
}

// Возвращает выбранный пресет или nullptr
const voice::VoicePreset* selected_voice_preset(const AppUi* ui) {
    if (!ui || !ui->set_voice_preset) {
        return nullptr;
    }
    const int sel = static_cast<int>(SendMessageW(ui->set_voice_preset, CB_GETCURSEL, 0, 0));
    if (sel < 0 || sel >= static_cast<int>(ui->voice_presets.size())) {
        return nullptr;
    }
    return &ui->voice_presets[static_cast<size_t>(sel)];
}

HFONT make_font(int height, bool bold = false) {
    return CreateFontW(
        height, 0, 0, 0, bold ? FW_BOLD : FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
        OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
}

void set_text(HWND hwnd, const std::wstring& text) {
    SetWindowTextW(hwnd, text.c_str());
}

std::wstring get_text(HWND hwnd) {
    const int len = GetWindowTextLengthW(hwnd);
    std::wstring buf(len + 1, L'\0');
    GetWindowTextW(hwnd, buf.data(), len + 1);
    buf.resize(len);
    return buf;
}

HWND make_label(HWND parent, const wchar_t* text, int x, int y, int w, int h, HFONT font, DWORD style = 0) {
    HWND hwnd = CreateWindowExW(
        0, L"STATIC", text, WS_CHILD | WS_VISIBLE | style, x, y, w, h, parent, nullptr, nullptr, nullptr);
    SendMessageW(hwnd, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
    return hwnd;
}

HWND make_button(HWND parent, const wchar_t* text, int id, int x, int y, int w, int h, HFONT font) {
    HWND hwnd = CreateWindowExW(
        0, L"BUTTON", text, WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, x, y, w, h, parent,
        reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), nullptr, nullptr);
    SendMessageW(hwnd, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
    return hwnd;
}

HWND make_nav_button(HWND parent, const wchar_t* text, int id, int x, int y, int w, int h, HFONT font) {
    HWND hwnd = CreateWindowExW(
        0, L"BUTTON", text, WS_CHILD | WS_VISIBLE | BS_OWNERDRAW | BS_PUSHBUTTON, x, y, w, h, parent,
        reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), nullptr, nullptr);
    SendMessageW(hwnd, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
    return hwnd;
}

HWND make_bubble(HWND parent, int id, int x, int y, int w, int h) {
    return CreateWindowExW(0, L"STATIC", L"", WS_CHILD | WS_VISIBLE | SS_OWNERDRAW, x, y, w, h, parent,
                           reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), nullptr, nullptr);
}

HWND make_combo(HWND parent, int id, int x, int y, int w, int drop_h, HFONT font) {
    HWND hwnd = CreateWindowExW(0, L"COMBOBOX", L"", WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST, x, y, w, drop_h,
                                parent, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), nullptr, nullptr);
    SendMessageW(hwnd, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
    style_dark_combobox(hwnd);
    return hwnd;
}

HWND make_edit(HWND parent, int id, int x, int y, int w, int h, HFONT font, bool multiline = false) {
    DWORD style = WS_CHILD | WS_VISIBLE | WS_BORDER | ES_AUTOHSCROLL;
    if (multiline) {
        style = WS_CHILD | WS_VISIBLE | WS_BORDER | ES_MULTILINE | ES_AUTOVSCROLL | WS_VSCROLL | ES_READONLY;
    }
    HWND hwnd = CreateWindowExW(0, L"EDIT", L"", style, x, y, w, h, parent,
                                reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), nullptr, nullptr);
    SendMessageW(hwnd, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
    style_dark_edit(hwnd);
    return hwnd;
}

void append_edit(HWND hwnd, const std::wstring& line) {
    const int len = GetWindowTextLengthW(hwnd);
    SendMessageW(hwnd, EM_SETSEL, len, len);
    std::wstring text = line + L"\r\n";
    SendMessageW(hwnd, EM_REPLACESEL, FALSE, reinterpret_cast<LPARAM>(text.c_str()));
}

// Цвет строки лога по уровню (как Python logs_page)
COLORREF log_line_text_color(const std::string& line) {
    const auto low = strutil::to_lower(line);
    if (strutil::contains_substr(low, "error") || strutil::contains_substr(low, "ошибка")) {
        return parse_color(theme::COLOR_ERROR);
    }
    if (strutil::contains_substr(low, "warn") || strutil::contains_substr(low, "warning")) {
        return parse_color(theme::COLOR_WARNING);
    }
    if (line.rfind("Ответ:", 0) == 0) {
        return parse_color(theme::COLOR_SUCCESS);
    }
    if (line.rfind("STT:", 0) == 0 || line.rfind("STT ", 0) == 0) {
        return parse_color(theme::COLOR_ACCENT);
    }
    return parse_color(theme::COLOR_TEXT_DIM);
}

// Проверяет, прокручен ли RichEdit к концу
bool rich_edit_is_at_bottom(HWND hwnd) {
    const int lines = static_cast<int>(SendMessageW(hwnd, EM_GETLINECOUNT, 0, 0));
    if (lines <= 1) {
        return true;
    }
    const int first = static_cast<int>(SendMessageW(hwnd, EM_GETFIRSTVISIBLELINE, 0, 0));
    RECT rc{};
    GetClientRect(hwnd, &rc);
    HFONT font = reinterpret_cast<HFONT>(SendMessageW(hwnd, WM_GETFONT, 0, 0));
    HDC hdc = GetDC(hwnd);
    TEXTMETRICW tm{};
    if (font) {
        SelectObject(hdc, font);
    }
    GetTextMetricsW(hdc, &tm);
    ReleaseDC(hwnd, hdc);
    const int line_h = std::max(12, static_cast<int>(tm.tmHeight + tm.tmExternalLeading));
    const int visible = std::max(1, static_cast<int>(rc.bottom) / line_h);
    return first + visible >= lines;
}

void scroll_rich_to_end(HWND hwnd) {
    const int len = GetWindowTextLengthW(hwnd);
    SendMessageW(hwnd, EM_SETSEL, len, len);
    SendMessageW(hwnd, EM_SCROLLCARET, 0, 0);
}

HWND make_rich_edit(HWND parent, int id, int x, int y, int w, int h, HFONT font) {
    HWND hwnd = CreateWindowExW(
        0, L"RichEdit20W", L"",
        WS_CHILD | WS_VISIBLE | ES_MULTILINE | ES_AUTOVSCROLL | WS_VSCROLL | ES_READONLY, x, y, w, h, parent,
        reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), nullptr, nullptr);
    SendMessageW(hwnd, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
    SendMessageW(hwnd, EM_SETBKGNDCOLOR, 0, static_cast<LPARAM>(parse_color(theme::COLOR_PANEL)));
    CHARFORMAT2W cf{};
    cf.cbSize = sizeof(cf);
    cf.dwMask = CFM_COLOR;
    cf.crTextColor = parse_color(theme::COLOR_TEXT_SEC);
    SendMessageW(hwnd, EM_SETCHARFORMAT, SCF_ALL, reinterpret_cast<LPARAM>(&cf));
    return hwnd;
}

// Добавляет цветную строку в RichEdit
void append_rich_line(HWND hwnd, const std::wstring& text, COLORREF color) {
    CHARFORMAT2W cf{};
    cf.cbSize = sizeof(cf);
    cf.dwMask = CFM_COLOR;
    cf.crTextColor = color;
    const int len = GetWindowTextLengthW(hwnd);
    SendMessageW(hwnd, EM_SETSEL, len, len);
    SendMessageW(hwnd, EM_SETCHARFORMAT, SCF_SELECTION, reinterpret_cast<LPARAM>(&cf));
    std::wstring chunk = text + L"\r\n";
    SendMessageW(hwnd, EM_REPLACESEL, FALSE, reinterpret_cast<LPARAM>(chunk.c_str()));
}

// Заполняет RichEdit логом с подсветкой error/warn
void fill_rich_log(HWND hwnd, const std::vector<std::string>& lines, bool scroll_to_end = true) {
    SendMessageW(hwnd, WM_SETREDRAW, FALSE, 0);
    SetWindowTextW(hwnd, L"");
    for (const auto& line : lines) {
        append_rich_line(hwnd, utf8_to_wide(line), log_line_text_color(line));
    }
    SendMessageW(hwnd, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(hwnd, nullptr, TRUE);
    if (scroll_to_end) {
        scroll_rich_to_end(hwnd);
    }
}

// Добавляет только новые строки; при обрезке буфера — полная перерисовка
void sync_rich_log(HWND hwnd, const std::vector<std::string>& lines, size_t& rendered,
                   bool scroll_to_end) {
    if (!hwnd) {
        return;
    }
    if (rendered > lines.size()) {
        fill_rich_log(hwnd, lines, scroll_to_end);
        rendered = lines.size();
        return;
    }
    if (rendered == lines.size()) {
        return;
    }
    SendMessageW(hwnd, WM_SETREDRAW, FALSE, 0);
    for (size_t i = rendered; i < lines.size(); ++i) {
        append_rich_line(hwnd, utf8_to_wide(lines[i]), log_line_text_color(lines[i]));
    }
    SendMessageW(hwnd, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(hwnd, nullptr, TRUE);
    rendered = lines.size();
    if (scroll_to_end) {
        scroll_rich_to_end(hwnd);
    }
}

// Подкласс log_view: отключает автоскролл при ручной прокрутке
LRESULT CALLBACK LogViewSubclass(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    auto* ui = reinterpret_cast<AppUi*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (!ui || !ui->log_view_proc) {
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }
    const LRESULT result = CallWindowProcW(ui->log_view_proc, hwnd, msg, wParam, lParam);
    if (msg == WM_VSCROLL || msg == WM_MOUSEWHEEL) {
        ui->logs_follow_tail = rich_edit_is_at_bottom(hwnd);
    } else if (msg == WM_KEYDOWN) {
        if (wParam == VK_END) {
            ui->logs_follow_tail = true;
        } else if (wParam == VK_PRIOR || wParam == VK_NEXT || wParam == VK_UP || wParam == VK_DOWN ||
                   wParam == VK_HOME) {
            ui->logs_follow_tail = rich_edit_is_at_bottom(hwnd);
        }
    }
    return result;
}

void attach_log_view_subclass(AppUi* ui) {
    if (!ui || !ui->log_view || ui->log_view_proc) {
        return;
    }
    SetWindowLongPtrW(ui->log_view, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(ui));
    ui->log_view_proc = reinterpret_cast<WNDPROC>(SetWindowLongPtrW(
        ui->log_view, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(LogViewSubclass)));
}

std::vector<std::string> split_csv(const std::wstring& raw) {
    std::vector<std::string> out;
    std::wstring part;
    for (wchar_t ch : raw) {
        if (ch == L',' || ch == L';' || ch == L'\n') {
            const auto t = wide_to_utf8(part);
            const auto n = strutil::trim(t);
            if (!n.empty()) {
                out.push_back(strutil::normalize_text(n));
            }
            part.clear();
        } else {
            part += ch;
        }
    }
    const auto t = wide_to_utf8(part);
    const auto n = strutil::trim(t);
    if (!n.empty()) {
        out.push_back(strutil::normalize_text(n));
    }
    return out;
}

// Путь/URL ярлыка для поиска (как Python target_label)
std::string app_target_label(const commands::UserApp& app) {
    if (app.action_type == "url") {
        return app.url;
    }
    if (app.action_type == "folder") {
        return app.folder_path;
    }
    return app.exe_path;
}

bool app_matches_search(const commands::UserApp& app, const std::string& query_lower) {
    if (query_lower.empty()) {
        return true;
    }
    const auto name = strutil::to_lower(app.display_name);
    const auto target = strutil::to_lower(app_target_label(app));
    return strutil::contains_substr(name, query_lower) || strutil::contains_substr(target, query_lower);
}

void refresh_apps_list(AppUi* ui) {
    if (!ui || !ui->apps_list) {
        return;
    }
    std::string query;
    if (ui->apps_search) {
        query = strutil::to_lower(strutil::trim(wide_to_utf8(get_text(ui->apps_search))));
    }
    const auto all = commands::load_user_apps();
    SendMessageW(ui->apps_list, LB_RESETCONTENT, 0, 0);
    ui->app_ids.clear();
    int visible = 0;
    for (const auto& app : all) {
        if (!app_matches_search(app, query)) {
            continue;
        }
        ++visible;
        ui->app_ids.push_back(app.id);
        std::wstring line = utf8_to_wide(app.display_name) + L"  [" + utf8_to_wide(app.action_type) + L"]";
        if (app.source == "game_scan") {
            line += L"  {скан}";
        }
        SendMessageW(ui->apps_list, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(line.c_str()));
    }
    if (ui->lbl_apps_count) {
        if (query.empty()) {
            set_text(ui->lbl_apps_count, std::to_wstring(all.size()) + L" ярлыков");
        } else {
            set_text(ui->lbl_apps_count,
                     std::to_wstring(visible) + L" из " + std::to_wstring(all.size()) + L" ярлыков");
        }
    }
}

std::wstring step_summary(const commands::ScenarioStep& st) {
    std::wstring s = utf8_to_wide(st.type) + L": ";
    if (st.type == "delay") {
        s += std::to_wstring(st.delay_sec) + L" сек";
    } else if (st.type == "url") {
        s += utf8_to_wide(st.url);
    } else if (st.type == "command") {
        s += utf8_to_wide(st.command_id);
    } else if (st.type == "user_app") {
        s += utf8_to_wide(st.user_app_id);
    } else {
        s += utf8_to_wide(st.path.empty() ? st.query : st.path);
    }
    return s;
}

void refresh_step_list(AppUi* ui) {
    SendMessageW(ui->scen_steps_list, LB_RESETCONTENT, 0, 0);
    for (const auto& st : ui->scen_steps_buffer) {
        const auto line = step_summary(st);
        SendMessageW(ui->scen_steps_list, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(line.c_str()));
    }
}

void load_step_to_form(AppUi* ui, int index) {
    if (index < 0 || index >= static_cast<int>(ui->scen_steps_buffer.size())) {
        return;
    }
    const auto& st = ui->scen_steps_buffer[static_cast<size_t>(index)];
    const std::wstring type = utf8_to_wide(st.type);
    for (int i = 0; i < 6; ++i) {
        wchar_t buf[32]{};
        SendMessageW(ui->scen_step_type, CB_GETLBTEXT, i, reinterpret_cast<LPARAM>(buf));
        if (type == buf) {
            SendMessageW(ui->scen_step_type, CB_SETCURSEL, i, 0);
            break;
        }
    }
    std::wstring param;
    if (st.type == "url") {
        param = utf8_to_wide(st.url);
    } else if (st.type == "command") {
        param = utf8_to_wide(st.command_id);
    } else if (st.type == "user_app") {
        param = utf8_to_wide(st.user_app_id);
    } else if (st.type == "app_index") {
        param = utf8_to_wide(st.query);
    } else {
        param = utf8_to_wide(st.path);
    }
    set_text(ui->scen_step_param, param);
    set_text(ui->scen_step_delay, std::to_wstring(st.delay_sec));
}

void save_step_from_form(AppUi* ui) {
    const int sel = static_cast<int>(SendMessageW(ui->scen_steps_list, LB_GETCURSEL, 0, 0));
    if (sel < 0 || sel >= static_cast<int>(ui->scen_steps_buffer.size())) {
        return;
    }
    auto& st = ui->scen_steps_buffer[static_cast<size_t>(sel)];
    const int type_sel = static_cast<int>(SendMessageW(ui->scen_step_type, CB_GETCURSEL, 0, 0));
    wchar_t type_buf[32]{};
    SendMessageW(ui->scen_step_type, CB_GETLBTEXT, type_sel, reinterpret_cast<LPARAM>(type_buf));
    st.type = wide_to_utf8(type_buf);
    const auto param = wide_to_utf8(get_text(ui->scen_step_param));
    st.path.clear();
    st.url.clear();
    st.query.clear();
    st.command_id.clear();
    st.user_app_id.clear();
    if (st.type == "url") {
        st.url = param;
    } else if (st.type == "command") {
        st.command_id = param;
    } else if (st.type == "user_app") {
        st.user_app_id = param;
    } else if (st.type == "app_index") {
        st.query = param;
    } else if (st.type == "exe") {
        st.path = param;
    } else if (st.type == "delay") {
        try {
            st.delay_sec = std::stod(wide_to_utf8(get_text(ui->scen_step_delay)));
        } catch (...) {
            st.delay_sec = 1.0;
        }
    }
    refresh_step_list(ui);
    SendMessageW(ui->scen_steps_list, LB_SETCURSEL, sel, 0);
}

void load_scenario_form(AppUi* ui, const commands::Scenario& sc) {
    ui->scen_selected_id = sc.id;
    set_text(ui->scen_name, utf8_to_wide(sc.name));
    set_text(ui->scen_desc, utf8_to_wide(sc.description));
    std::wstring triggers;
    for (const auto& t : sc.voice_triggers) {
        if (!triggers.empty()) {
            triggers += L", ";
        }
        triggers += utf8_to_wide(t);
    }
    set_text(ui->scen_triggers, triggers);
    ui->scen_steps_buffer = sc.steps;
    refresh_step_list(ui);
    if (!ui->scen_steps_buffer.empty()) {
        SendMessageW(ui->scen_steps_list, LB_SETCURSEL, 0, 0);
        load_step_to_form(ui, 0);
    }
    SendMessageW(ui->scen_enabled, BM_SETCHECK, sc.enabled ? BST_CHECKED : BST_UNCHECKED, 0);
    if (ui->scen_stop_on_error) {
        SendMessageW(ui->scen_stop_on_error, BM_SETCHECK, sc.stop_on_error ? BST_CHECKED : BST_UNCHECKED, 0);
    }
}

void refresh_scenarios_list(AppUi* ui) {
    SendMessageW(ui->scen_list, LB_RESETCONTENT, 0, 0);
    ui->scen_ids.clear();
    for (const auto& sc : commands::load_scenarios()) {
        ui->scen_ids.push_back(sc.id);
        SendMessageW(ui->scen_list, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(utf8_to_wide(sc.name).c_str()));
    }
}

bool save_scenario_from_form(AppUi* ui, HWND hwnd) {
    save_step_from_form(ui);
    commands::Scenario sc;
    sc.id = ui->scen_selected_id;
    sc.name = wide_to_utf8(get_text(ui->scen_name));
    sc.description = wide_to_utf8(get_text(ui->scen_desc));
    sc.enabled = SendMessageW(ui->scen_enabled, BM_GETCHECK, 0, 0) == BST_CHECKED;
    sc.stop_on_error =
        ui->scen_stop_on_error && SendMessageW(ui->scen_stop_on_error, BM_GETCHECK, 0, 0) == BST_CHECKED;
    for (const auto& t : split_csv(get_text(ui->scen_triggers))) {
        sc.voice_triggers.push_back(t);
    }
    sc.steps = ui->scen_steps_buffer;
    if (sc.steps.empty()) {
        MessageBoxW(hwnd, L"Добавьте хотя бы один шаг.", L"Ошибка", MB_ICONERROR);
        return false;
    }
    std::pair<std::optional<commands::Scenario>, std::string> result;
    if (sc.id.empty()) {
        result = commands::add_scenario(sc);
    } else {
        result = commands::update_scenario(sc);
    }
    if (!result.second.empty()) {
        MessageBoxW(hwnd, utf8_to_wide(result.second).c_str(), L"Ошибка", MB_ICONERROR);
        return false;
    }
    refresh_scenarios_list(ui);
    return true;
}

void show_page(AppUi* ui, Page page) {
    if (ui->current == PageLogs && page != PageLogs) {
        KillTimer(ui->hwnd, ID_TIMER_LOGS);
    }
    ui->current = page;
    for (int i = 0; i < PageCount; ++i) {
        ShowWindow(ui->pages[i], (i == static_cast<int>(page)) ? SW_SHOW : SW_HIDE);
        if (ui->nav_btns[i]) {
            InvalidateRect(ui->nav_btns[i], nullptr, FALSE);
        }
    }
    if (ui->hud_bg[PageDashboard]) {
        set_hud_background_animated(ui->hud_bg[PageDashboard], page == PageDashboard);
    }
    static const wchar_t* titles[] = {L"Центр управления", L"Ярлыки", L"Сценарии", L"Настройки", L"Логи"};
    static const wchar_t* subs[] = {
        L"Статус ассистента в реальном времени",
        L"Программы и голосовые триггеры",
        L"Цепочки автоматизации",
        L"Голос, STT, LLM",
        L"data/jarvis.log",
    };
    set_text(ui->top_title, std::wstring(titles[page]) + L"\n" + subs[page]);
    if (page == PageApps) {
        refresh_apps_list(ui);
    }
    if (page == PageScenarios) {
        refresh_scenarios_list(ui);
    }
    if (page == PageLogs) {
        refresh_logs(ui);
        SetTimer(ui->hwnd, ID_TIMER_LOGS, 2000, nullptr);
    }
    if (page == PageSettings) {
        refresh_settings_counts(ui);
        populate_mic_combo(ui);
    populate_output_combo(ui);
        populate_voice_presets(ui);
        refresh_stt_model_status(ui);
    }
}

void refresh_logs(AppUi* ui) {
    if (!ui || !ui->log_view) {
        return;
    }
    try {
        const auto path = config().log_file;
        std::vector<std::string> lines;
        if (std::filesystem::exists(path)) {
            std::ifstream in(path);
            std::string line;
            while (std::getline(in, line)) {
                lines.push_back(line);
            }
            if (lines.size() > 500) {
                lines.erase(lines.begin(), lines.end() - 500);
            }
        }
        if (lines.empty()) {
            SetWindowTextW(ui->log_view, L"# Файл лога пока не создан.\r\n# Запустите ассистент для записи событий.\r\n");
            ui->logs_rendered_count = 0;
            ui->logs_first_line.clear();
        } else {
            const bool follow = ui->logs_follow_tail || rich_edit_is_at_bottom(ui->log_view);
            const bool rotated = ui->logs_rendered_count > lines.size() ||
                                 (!ui->logs_first_line.empty() && lines[0] != ui->logs_first_line);
            if (rotated || ui->logs_rendered_count == 0) {
                fill_rich_log(ui->log_view, lines, follow);
                ui->logs_rendered_count = lines.size();
                ui->logs_first_line = lines.front();
            } else if (lines.size() > ui->logs_rendered_count) {
                sync_rich_log(ui->log_view, lines, ui->logs_rendered_count, follow);
                ui->logs_first_line = lines.front();
            }
            ui->logs_follow_tail = follow;
        }
        if (ui->lbl_log_info) {
            if (!lines.empty()) {
                const std::wstring mode = ui->logs_follow_tail ? L" · LIVE авто" : L" · пауза";
                set_text(ui->lbl_log_info,
                         L"jarvis.log · " + std::to_wstring(lines.size()) + L" строк" + mode);
            } else {
                set_text(ui->lbl_log_info, L"лог не найден");
            }
        }
    } catch (...) {
        set_text(ui->log_view, L"# ошибка чтения лога");
    }
}

// Экспорт jarvis.log в выбранный файл
bool export_log_file(HWND hwnd) {
    try {
        const auto src = config().log_file;
        if (!std::filesystem::exists(src)) {
            MessageBoxW(hwnd, L"Файл лога не найден.", L"Экспорт", MB_ICONWARNING);
            return false;
        }
        wchar_t file_buf[MAX_PATH] = L"jarvis_export.log";
        OPENFILENAMEW ofn{};
        ofn.lStructSize = sizeof(ofn);
        ofn.hwndOwner = hwnd;
        ofn.lpstrFilter = L"Log (*.log)\0*.log\0Все файлы (*.*)\0*.*\0";
        ofn.lpstrFile = file_buf;
        ofn.nMaxFile = MAX_PATH;
        ofn.Flags = OFN_OVERWRITEPROMPT;
        ofn.lpstrDefExt = L"log";
        if (!GetSaveFileNameW(&ofn)) {
            return false;
        }
        std::filesystem::copy_file(src, file_buf, std::filesystem::copy_options::overwrite_existing);
        MessageBoxW(hwnd, (L"Сохранено: " + std::wstring(file_buf)).c_str(), L"Экспорт", MB_OK);
        return true;
    } catch (const std::exception& e) {
        MessageBoxW(hwnd, utf8_to_wide(e.what()).c_str(), L"Ошибка экспорта", MB_ICONERROR);
        return false;
    }
}

// Перечитывает поля настроек из config() после сброса
void reload_settings_form(AppUi* ui) {
    if (!ui) {
        return;
    }
    set_text(ui->set_wake, utf8_to_wide(config().wake_word_name));
    set_text(ui->set_model, utf8_to_wide(config().model_name));
    set_text(ui->set_apikey, utf8_to_wide(config().api_key));
    set_text(ui->set_tts_rate, utf8_to_wide(config().tts_rate));
    set_text(ui->set_ollama_url, utf8_to_wide(config().ollama_base_url));
    set_text(ui->set_ollama_model, utf8_to_wide(config().ollama_model));
    if (ui->set_stt_force_cpu) {
        SendMessageW(ui->set_stt_force_cpu, BM_SETCHECK, config().stt_force_cpu ? BST_CHECKED : BST_UNCHECKED, 0);
    }
    const auto wake_eng = utf8_to_wide(config().wake_word_engine);
    if (ui->set_wake_engine) {
        SendMessageW(ui->set_wake_engine, CB_SETCURSEL, 0, 0);
        (void)wake_eng;
    }
    const auto stt_model = utf8_to_wide(config().stt_model_name);
    if (ui->set_stt_model) {
        int stt_sel = 3;
        for (int i = 0; i < 5; ++i) {
            wchar_t buf[32]{};
            SendMessageW(ui->set_stt_model, CB_GETLBTEXT, i, reinterpret_cast<LPARAM>(buf));
            if (stt_model == buf) {
                stt_sel = i;
                break;
            }
        }
        SendMessageW(ui->set_stt_model, CB_SETCURSEL, stt_sel, 0);
    }
    ui->perf_mode = config().performance_mode;
    select_perf_mode(ui, ui->perf_mode);
    const auto pers = utf8_to_wide(config().personality_mode);
    if (ui->set_personality) {
        if (pers == L"shard_soft") {
            SendMessageW(ui->set_personality, CB_SETCURSEL, 1, 0);
        } else if (pers == L"shard_hard") {
            SendMessageW(ui->set_personality, CB_SETCURSEL, 2, 0);
        } else {
            SendMessageW(ui->set_personality, CB_SETCURSEL, 0, 0);
        }
    }
    if (ui->set_shard_consent) {
        SendMessageW(ui->set_shard_consent, BM_SETCHECK, config().shard_hard_consent ? BST_CHECKED : BST_UNCHECKED,
                     0);
    }
    if (ui->set_auto_start) {
        SendMessageW(ui->set_auto_start, BM_SETCHECK, config().auto_start_assistant ? BST_CHECKED : BST_UNCHECKED, 0);
    }
    if (ui->set_minimize_tray) {
        SendMessageW(ui->set_minimize_tray, BM_SETCHECK, config().minimize_to_tray ? BST_CHECKED : BST_UNCHECKED, 0);
    }
    populate_mic_combo(ui);
    populate_output_combo(ui);
    populate_voice_presets(ui);
    refresh_settings_counts(ui);
}

void reset_gui_settings_ui(AppUi* ui) {
    if (!ui) {
        return;
    }
    const int ans = MessageBoxW(ui->hwnd, L"Сбросить GUI-настройки (gui_settings.json)?\n.env не изменится.",
                                L"Сброс настроек", MB_YESNO | MB_ICONQUESTION);
    if (ans != IDYES) {
        return;
    }
    if (!reset_gui_settings()) {
        MessageBoxW(ui->hwnd, L"Не удалось сбросить настройки.", L"Ошибка", MB_ICONERROR);
        return;
    }
    reload_settings_form(ui);
    ui->engine.reload_runtime();
    refresh_dashboard(ui);
    MessageBoxW(ui->hwnd, L"GUI-настройки сброшены. Используются значения из .env.", L"JArbis", MB_OK);
}

void refresh_dashboard(AppUi* ui) {
    const auto st = ui->engine.snapshot();
    const bool running = ui->engine.is_running();
    ui->stat_values[0] = running ? utf8_to_wide(core::status_label_ru(st.status)) : L"Остановлен";
    ui->stat_accents[0] =
        running ? parse_color(theme::COLOR_SUCCESS) : parse_color(theme::COLOR_TEXT_DIM);
    const auto [badge, color_hex] = core::get_mode_badge();
    ui->stat_values[1] = utf8_to_wide(badge);
    ui->stat_accents[1] = parse_color_utf8(color_hex.c_str());
    ui->stat_values[2] = std::to_wstring(commands::load_user_apps().size());
    ui->stat_accents[2] = parse_color(theme::COLOR_PURPLE);
    ui->stat_values[3] = utf8_to_wide(config().wake_word_name);
    ui->stat_accents[3] = parse_color(theme::COLOR_WARNING);
    for (int i = 0; i < 4; ++i) {
        if (ui->stat_labels[i]) {
            InvalidateRect(ui->stat_labels[i], nullptr, FALSE);
        }
    }
    ui->bubble_user_text =
        utf8_to_wide(st.last_stt_normalized.empty() ? st.last_stt_raw : st.last_stt_normalized);
    if (ui->bubble_user_text.empty()) {
        ui->bubble_user_text = L"—";
    }
    ui->bubble_assistant_text =
        st.last_response.empty() ? std::wstring(L"—") : utf8_to_wide(st.last_response);
    if (ui->bubble_user) {
        InvalidateRect(ui->bubble_user, nullptr, FALSE);
    }
    if (ui->bubble_assistant) {
        InvalidateRect(ui->bubble_assistant, nullptr, FALSE);
    }
    if (ui->lbl_orb_status) {
        const auto label = running ? utf8_to_wide(core::status_label_ru(st.status)) : std::wstring(L"Остановлен");
        set_text(ui->lbl_orb_status, label);
    }
    sync_rich_log(ui->event_log, st.event_log, ui->event_log_rendered, true);
    InvalidateRect(ui->orb, nullptr, TRUE);
    if (ui->lbl_personality_badge) {
        const auto [p_badge, p_color] = ai::get_personality_badge();
        set_text(ui->lbl_personality_badge, utf8_to_wide(p_badge));
        InvalidateRect(ui->lbl_personality_badge, nullptr, TRUE);
    }
    if (ui->lbl_voice_backend) {
        const auto backend = voice::active_backend_label();
        std::wstring voice_badge = L"◆ OFFLINE";
        if (backend.find("native") != std::string::npos) {
            voice_badge = L"◆ NATIVE";
        } else if (backend.find("python") != std::string::npos) {
            voice_badge = L"◆ PYTHON";
        } else if (backend.find("unavailable") != std::string::npos) {
            voice_badge = L"◆ NO VOICE";
        }
        set_text(ui->lbl_voice_backend, voice_badge);
        InvalidateRect(ui->lbl_voice_backend, nullptr, TRUE);
    }
}

void save_env_settings(AppUi* ui) {
    try {
        const auto env_path = config().env_path;
        std::wstring wake = get_text(ui->set_wake);
        std::wstring model = get_text(ui->set_model);
        std::wstring key = get_text(ui->set_apikey);

        wchar_t pers_buf[32]{};
        const int pers_sel = static_cast<int>(SendMessageW(ui->set_personality, CB_GETCURSEL, 0, 0));
        SendMessageW(ui->set_personality, CB_GETLBTEXT, pers_sel, reinterpret_cast<LPARAM>(pers_buf));
        std::string personality = wide_to_utf8(pers_buf);
        bool consent = SendMessageW(ui->set_shard_consent, BM_GETCHECK, 0, 0) == BST_CHECKED;

        if (personality == "shard_hard" && !consent) {
            const int age = MessageBoxW(
                ui->hwnd,
                L"Режим Shard Hard может содержать грубые оскорбления.\n"
                L"Только 18+. OpenRouter отключён.\n\n"
                L"Подтверждаете, что вам 18+?",
                L"Shard Hard — 18+", MB_YESNO | MB_ICONWARNING);
            if (age != IDYES) {
                personality = "normal";
            } else {
                bool ok = true;
                for (int step = 1; step <= 3 && ok; ++step) {
                    wchar_t msg[256];
                    swprintf_s(msg, L"Включение Shard Hard (локальные фразы / Ollama).\n\nПодтверждение %d из 3",
                               step);
                    if (MessageBoxW(ui->hwnd, msg, L"Shard Hard", MB_OKCANCEL) != IDOK) {
                        ok = false;
                    }
                }
                if (ok) {
                    consent = true;
                    SendMessageW(ui->set_shard_consent, BM_SETCHECK, BST_CHECKED, 0);
                } else {
                    personality = "normal";
                    SendMessageW(ui->set_personality, CB_SETCURSEL, 0, 0);
                }
            }
        }
        if (personality != "shard_hard") {
            consent = false;
            SendMessageW(ui->set_shard_consent, BM_SETCHECK, BST_UNCHECKED, 0);
        }

        std::vector<std::string> lines;
        if (std::filesystem::exists(env_path)) {
            std::ifstream in(env_path);
            std::string line;
            while (std::getline(in, line)) {
                if (line.rfind("WAKE_WORD_NAME=", 0) == 0 || line.rfind("WAKE_WORD_ENGINE=", 0) == 0 ||
                    line.rfind("MODEL_NAME=", 0) == 0 || line.rfind("OPENAI_API_KEY=", 0) == 0 ||
                    line.rfind("PERFORMANCE_MODE=", 0) == 0 || line.rfind("PERSONALITY_MODE=", 0) == 0 ||
                    line.rfind("OLLAMA_BASE_URL=", 0) == 0 || line.rfind("OLLAMA_MODEL=", 0) == 0 ||
                    line.rfind("STT_MODEL_NAME=", 0) == 0 || line.rfind("STT_INPUT_DEVICE=", 0) == 0 ||
                    line.rfind("AUDIO_OUTPUT_DEVICE=", 0) == 0 ||
                    line.rfind("STT_FORCE_CPU=", 0) == 0 ||
                    line.rfind("TTS_ENGINE=", 0) == 0 || line.rfind("PIPER_VOICE=", 0) == 0 ||
                    line.rfind("VOICE_BACKEND=", 0) == 0 || line.rfind("TTS_VOICE=", 0) == 0 || line.rfind("TTS_RATE=", 0) == 0 ||
                    line.rfind("TTS_PITCH=", 0) == 0 || line.rfind("STT_SILENCE_DURATION_SEC=", 0) == 0 ||
                    line.rfind("STT_POST_ACTIVATION_DELAY_SEC=", 0) == 0 || line.rfind("STT_BEAM_SIZE=", 0) == 0 ||
                    line.rfind("STT_RETRY_ON_LOW_CONFIDENCE=", 0) == 0 ||
                    line.rfind("STT_WAIT_SPEECH_TIMEOUT_SEC=", 0) == 0 ||
                    line.rfind("STT_MAX_RECORD_DURATION_SEC=", 0) == 0 ||
                    line.rfind("STT_LOW_CONFIDENCE_THRESHOLD=", 0) == 0) {
                    continue;
                }
                lines.push_back(line);
            }
        }

        wchar_t stt_buf[32]{};
        const int stt_sel = static_cast<int>(SendMessageW(ui->set_stt_model, CB_GETCURSEL, 0, 0));
        SendMessageW(ui->set_stt_model, CB_GETLBTEXT, stt_sel, reinterpret_cast<LPARAM>(stt_buf));
        const std::string quality_stt = wide_to_utf8(stt_buf);

        const std::string wake_engine = "vosk";

        const int mic_sel = static_cast<int>(SendMessageW(ui->set_mic, CB_GETCURSEL, 0, 0));
        std::string mic_id;
        if (mic_sel >= 0 && mic_sel < static_cast<int>(ui->mic_device_ids.size())) {
            mic_id = ui->mic_device_ids[static_cast<size_t>(mic_sel)];
        }

        const int out_sel = static_cast<int>(SendMessageW(ui->set_audio_out, CB_GETCURSEL, 0, 0));
        std::string out_id;
        if (out_sel >= 0 && out_sel < static_cast<int>(ui->output_device_ids.size())) {
            out_id = ui->output_device_ids[static_cast<size_t>(out_sel)];
        }

        const auto* voice_preset = selected_voice_preset(ui);
        const std::string tts_engine = voice_preset ? voice_preset->engine : config().tts_engine;
        const std::string piper_voice = voice_preset ? voice_preset->piper_voice : config().piper_voice;
        const std::string tts_voice = voice_preset ? voice_preset->tts_voice : config().tts_voice;
        const std::string tts_pitch = voice_preset ? voice_preset->tts_pitch : config().tts_pitch;

        wchar_t vb_buf[16]{};
        const int vb_sel = static_cast<int>(SendMessageW(ui->set_voice_backend, CB_GETCURSEL, 0, 0));
        SendMessageW(ui->set_voice_backend, CB_GETLBTEXT, vb_sel, reinterpret_cast<LPARAM>(vb_buf));
        const std::string voice_backend = wide_to_utf8(vb_buf);

        if (voice_preset && voice::preset_needs_python(*voice_preset) &&
            (voice_backend == "native" || voice_backend == "auto")) {
            const int ans = MessageBoxW(
                ui->hwnd,
                L"Выбран Edge-TTS — в native/auto он не работает.\n"
                L"Переключите бэкенд на «python» или выберите Piper/SAPI.\n\n"
                L"Сохранить всё равно?",
                L"Голосовой бэкенд", MB_YESNO | MB_ICONWARNING);
            if (ans != IDYES) {
                return;
            }
        }

        lines.push_back("WAKE_WORD_NAME=" + wide_to_utf8(wake));
        lines.push_back("WAKE_WORD_ENGINE=" + wake_engine);
        lines.push_back("MODEL_NAME=" + wide_to_utf8(model));
        lines.push_back("OPENAI_API_KEY=" + wide_to_utf8(key));
        lines.push_back("TTS_ENGINE=" + tts_engine);
        lines.push_back("VOICE_BACKEND=" + voice_backend);
        lines.push_back("PIPER_VOICE=" + piper_voice);
        lines.push_back("TTS_VOICE=" + tts_voice);
        lines.push_back("TTS_RATE=" + wide_to_utf8(get_text(ui->set_tts_rate)));
        lines.push_back("TTS_PITCH=" + tts_pitch);
        lines.push_back("STT_INPUT_DEVICE=" + mic_id);
        lines.push_back("AUDIO_OUTPUT_DEVICE=" + out_id);
        lines.push_back("STT_FORCE_CPU=" + std::string(ui->set_stt_force_cpu &&
                                                         SendMessageW(ui->set_stt_force_cpu, BM_GETCHECK, 0, 0) ==
                                                             BST_CHECKED
                                                     ? "true"
                                                     : "false"));
        const std::string old_mode = config().performance_mode;
        const std::string new_mode = ui->perf_mode.empty() ? old_mode : ui->perf_mode;

        if (new_mode == core::MODE_FAST && old_mode != core::MODE_FAST) {
            if (MessageBoxW(ui->hwnd,
                            L"Whisper small, без LLM.\n"
                            L"Только локальные команды и открытие приложений.\n\n"
                            L"Продолжить?",
                            L"⚡ Быстрый режим", MB_OKCANCEL | MB_ICONINFORMATION) != IDOK) {
                select_perf_mode(ui, old_mode);
                return;
            }
        } else if (new_mode == core::MODE_HARD && old_mode != core::MODE_HARD) {
            if (MessageBoxW(ui->hwnd,
                            L"Максимальная точность STT: medium+, повтор при «не расслышал».\n"
                            L"Может быть медленнее на CPU. LLM включён.\n\n"
                            L"Продолжить?",
                            L"🔥 Хард режим", MB_OKCANCEL | MB_ICONINFORMATION) != IDOK) {
                select_perf_mode(ui, old_mode);
                return;
            }
        }

        lines.push_back("PERFORMANCE_MODE=" + new_mode);
        core::set_performance_mode(new_mode);
        for (const auto& [stt_key, stt_val] : core::stt_env_overrides(new_mode, quality_stt)) {
            lines.push_back(stt_key + "=" + stt_val);
        }
        lines.push_back("PERSONALITY_MODE=" + personality);
        lines.push_back("OLLAMA_BASE_URL=" + wide_to_utf8(get_text(ui->set_ollama_url)));
        lines.push_back("OLLAMA_MODEL=" + wide_to_utf8(get_text(ui->set_ollama_model)));
        std::ofstream out(env_path);
        for (const auto& l : lines) {
            out << l << "\n";
        }

        nlohmann::json payload;
        payload["WAKE_WORD_NAME"] = wide_to_utf8(wake);
        payload["WAKE_WORD_ENGINE"] = wake_engine;
        payload["MODEL_NAME"] = wide_to_utf8(model);
        payload["OPENAI_API_KEY"] = wide_to_utf8(key);
        payload["TTS_ENGINE"] = tts_engine;
        payload["VOICE_BACKEND"] = voice_backend;
        payload["PIPER_VOICE"] = piper_voice;
        payload["TTS_VOICE"] = tts_voice;
        payload["TTS_RATE"] = wide_to_utf8(get_text(ui->set_tts_rate));
        payload["TTS_PITCH"] = tts_pitch;
        payload["STT_MODEL_NAME"] = quality_stt;
        payload["STT_INPUT_DEVICE"] = mic_id;
        payload["STT_FORCE_CPU"] = ui->set_stt_force_cpu &&
                                   SendMessageW(ui->set_stt_force_cpu, BM_GETCHECK, 0, 0) == BST_CHECKED;
        payload["performance_mode"] = new_mode;
        payload["personality_mode"] = personality;
        payload["shard_hard_consent"] = consent;
        payload["auto_start_assistant"] = SendMessageW(ui->set_auto_start, BM_GETCHECK, 0, 0) == BST_CHECKED;
        payload["minimize_to_tray"] = SendMessageW(ui->set_minimize_tray, BM_GETCHECK, 0, 0) == BST_CHECKED;
        payload["OLLAMA_BASE_URL"] = wide_to_utf8(get_text(ui->set_ollama_url));
        payload["OLLAMA_MODEL"] = wide_to_utf8(get_text(ui->set_ollama_model));
        save_gui_settings(payload);

        reload_config();
        ui->engine.reload_runtime();
        populate_voice_presets(ui);
        refresh_stt_model_status(ui);
        if (config().auto_start_assistant && !ui->engine.is_running()) {
            ui->engine.start();
        }
        refresh_dashboard(ui);
        MessageBoxW(ui->hwnd, L"Сохранено (.env + gui_settings.json).", L"JArbis", MB_OK);
    } catch (const std::exception& e) {
        MessageBoxW(ui->hwnd, utf8_to_wide(e.what()).c_str(), L"Ошибка", MB_ICONERROR);
    }
}

void show_tray_hint_once(HWND hwnd) {
    try {
        const auto flag = config().data_dir / ".tray_hint_shown";
        if (std::filesystem::exists(flag)) {
            return;
        }
        MessageBoxW(hwnd,
                    L"Окно свёрнуто в системный трей (справа внизу, у часов).\n\n"
                    L"Клик по иконке JArbis — открыть снова.\n"
                    L"ПКМ по иконке → «Выход» — полностью закрыть программу.",
                    L"JArbis в трее", MB_OK | MB_ICONINFORMATION);
        std::ofstream out(flag);
        out << "1";
    } catch (...) {
    }
}

// Обрабатывает события из EventBus (как poll_events в Python GUI)
void poll_gui_events(AppUi* ui) {
    if (!ui) {
        return;
    }
    bool refresh = false;
    for (const auto& ev : core::EventBus::instance().poll_all()) {
        switch (ev.type) {
            case core::EventType::MicLevel:
                InvalidateRect(ui->orb, nullptr, FALSE);
                break;
            case core::EventType::StatusChanged:
            case core::EventType::Response:
            case core::EventType::LogLine:
            case core::EventType::EngineStarted:
            case core::EventType::ScenarioStepStarted:
            case core::EventType::ScenarioCompleted:
                refresh = true;
                break;
            default:
                break;
        }
    }
    if (refresh) {
        if (ui->current == PageLogs) {
            refresh_logs(ui);
        } else if (ui->current == PageDashboard) {
            refresh_dashboard(ui);
        }
        update_tray_icon(ui);
    }
}

void update_tray_icon(AppUi* ui) {
    if (!ui || !ui->tray_added) {
        return;
    }
    const auto st = ui->engine.snapshot();
    const bool listen =
        ui->engine.is_running() &&
        (st.status == core::AssistantStatus::Listening || st.status == core::AssistantStatus::Wake ||
         st.status == core::AssistantStatus::Speaking);
    if (listen == ui->tray_listening) {
        return;
    }
    ui->tray_listening = listen;
    ui->tray.hIcon = listen ? ui->tray_icon_listen : ui->tray_icon_idle;
    Shell_NotifyIconW(NIM_MODIFY, &ui->tray);
}

void add_tray(AppUi* ui) {
    ui->tray_icon_idle = create_tray_icon(false);
    ui->tray_icon_listen = create_tray_icon(true);
    ui->tray.cbSize = sizeof(ui->tray);
    ui->tray.hWnd = ui->hwnd;
    ui->tray.uID = ID_TRAY;
    ui->tray.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
    ui->tray.uCallbackMessage = WM_TRAYICON;
    ui->tray.hIcon = ui->tray_icon_idle;
    ui->tray_listening = false;
    wcscpy_s(ui->tray.szTip, L"JArbis");
    Shell_NotifyIconW(NIM_ADD, &ui->tray);
    ui->tray_added = true;
}

void remove_tray(AppUi* ui) {
    if (ui->tray_added) {
        Shell_NotifyIconW(NIM_DELETE, &ui->tray);
        ui->tray_added = false;
    }
    destroy_tray_icon(ui->tray_icon_idle);
    destroy_tray_icon(ui->tray_icon_listen);
    ui->tray_icon_idle = nullptr;
    ui->tray_icon_listen = nullptr;
}

COLORREF orb_color(core::AssistantStatus s) {
    switch (s) {
        case core::AssistantStatus::Listening:
            return parse_color(theme::COLOR_ACCENT);
        case core::AssistantStatus::Thinking:
            return parse_color(theme::COLOR_PURPLE);
        case core::AssistantStatus::Speaking:
            return parse_color(theme::COLOR_SUCCESS);
        case core::AssistantStatus::Error:
            return parse_color(theme::COLOR_ERROR);
        case core::AssistantStatus::Wake:
            return parse_color(theme::COLOR_WARNING);
        default:
            return RGB(30, 51, 72);
    }
}

// Параметры анимации орба по статусу
struct OrbAnimProfile {
    float speed;
    float pulse;
    int ripples;
    bool bars;
};

OrbAnimProfile orb_profile(core::AssistantStatus s) {
    switch (s) {
        case core::AssistantStatus::Wake:
            return {0.14f, 0.18f, 2, false};
        case core::AssistantStatus::Listening:
            return {0.11f, 0.16f, 4, true};
        case core::AssistantStatus::Thinking:
            return {0.09f, 0.08f, 0, false};
        case core::AssistantStatus::Speaking:
            return {0.13f, 0.14f, 3, true};
        case core::AssistantStatus::Error:
            return {0.06f, 0.12f, 0, false};
        default:
            return {0.045f, 0.07f, 0, false};
    }
}

// Рисует анимированный орб (пульс, кольца, уровень микрофона)
void draw_orb(Gdiplus::Graphics& g, const RECT& rc, core::AssistantStatus status, float phase,
              float mic_level) {
    const int cx = (rc.left + rc.right) / 2;
    const int cy = (rc.top + rc.bottom) / 2;
    const OrbAnimProfile prof = orb_profile(status);
    const COLORREF base = orb_color(status);
    const BYTE r = GetRValue(base);
    const BYTE gr = GetGValue(base);
    const BYTE b = GetBValue(base);

    g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);

    const float pulse = prof.pulse * std::sin(phase);
    const int base_r = 52 + static_cast<int>(pulse * 40);

    // Кольца-волны
    for (int i = 0; i < prof.ripples; ++i) {
        const float t = std::fmod(phase * 0.7f + i * 0.35f, 1.0f);
        const int ring_r = base_r + static_cast<int>(t * 28);
        const int alpha = static_cast<int>((1.0f - t) * 90);
        Gdiplus::Pen pen(Gdiplus::Color(alpha, r, gr, b), 2.0f);
        g.DrawEllipse(&pen, cx - ring_r, cy - ring_r, ring_r * 2, ring_r * 2);
    }

    // Уровень микрофона (реальный из STT или имитация)
    if (prof.bars) {
        float level = mic_level;
        if (level <= 0.f) {
            level = 0.35f + 0.45f * (0.5f + 0.5f * std::sin(phase * 2.2f));
        }
        for (int i = -2; i <= 2; ++i) {
            const int bar_h = static_cast<int>(8 + level * 22 * (1.0f - std::abs(i) * 0.2f));
            Gdiplus::SolidBrush bar(Gdiplus::Color(180, r, gr, b));
            g.FillRectangle(&bar, cx + i * 10 - 3, cy + base_r / 2 + 6, 6, bar_h);
        }
    }

    // Основной круг
    Gdiplus::SolidBrush brush(Gdiplus::Color(255, r, gr, b));
    g.FillEllipse(&brush, cx - base_r, cy - base_r, base_r * 2, base_r * 2);

    // Внутреннее свечение
    Gdiplus::SolidBrush glow(Gdiplus::Color(60, 255, 255, 255));
    const int inner = base_r / 2;
    g.FillEllipse(&glow, cx - inner, cy - inner, inner * 2, inner * 2);
}

void build_dashboard(HWND parent, AppUi* ui, HFONT body, HFONT heading) {
    const int pad = 16;
    for (int i = 0; i < 4; ++i) {
        ui->stat_labels[i] =
            make_stat_tile(parent, IDC_STAT_ENGINE + i, pad + i * 185, pad, 175, 58);
        ui->stat_values[i] = L"—";
    }

    ui->panel_orb = make_panel(parent, IDC_PANEL_ORB, pad, 88, 168, 248);
    ui->panel_dialog = make_panel(parent, IDC_PANEL_DIALOG, pad + 184, 88, 560, 248);

    ui->orb = CreateWindowExW(
        0, L"STATIC", L"", WS_CHILD | WS_VISIBLE | SS_OWNERDRAW, pad + 14, 108, 140, 140, parent,
        reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_ORB)), nullptr, nullptr);
    ui->lbl_orb_status = make_label(parent, L"Ожидание", pad + 14, 252, 140, 22, body, SS_CENTER);

    make_button(parent, L"▶ Старт", IDC_BTN_START, pad + 14, 278, 72, 30, body);
    make_button(parent, L"■ Стоп", IDC_BTN_STOP, pad + 92, 278, 72, 30, body);
    make_button(parent, L"🎤 Микрофон", IDC_BTN_MIC, pad + 14, 314, 150, 30, body);

    make_label(parent, L"СТАТУС АССИСТЕНТА", pad + 14, 94, 140, 16, body);
    make_label(parent, L"ДИАЛОГ", pad + 200, 98, 120, 16, body);
    ui->bubble_user = make_bubble(parent, IDC_LBL_USER, pad + 200, 118, 528, 58);
    ui->bubble_assistant = make_bubble(parent, IDC_LBL_ASSISTANT, pad + 200, 184, 528, 58);
    ui->lbl_mic_status = make_label(parent, L"", pad + 200, 252, 520, 22, body);

    make_label(parent, L"ТЕКСТОВАЯ КОМАНДА", pad, 352, 200, 20, body);
    ui->cmd_edit = make_edit(parent, IDC_CMD_EDIT, pad, 374, 600, 28, body);
    make_button(parent, L"→", IDC_CMD_SEND, pad + 610, 374, 40, 28, body);

    make_label(parent, L"ЛЕНТА СОБЫТИЙ", pad, 414, 200, 20, body);
    make_button(parent, L"Очистить", IDC_BTN_CLEAR_LOG, pad + 620, 412, 90, 26, body);
    ui->event_log = make_rich_edit(parent, IDC_EVENT_LOG, pad, 436, 700, 110, body);
}

void build_apps_page(HWND parent, AppUi* ui, HFONT body) {
    make_label(parent, L"Поиск:", 16, 14, 56, 22, body);
    ui->apps_search = make_edit(parent, IDC_APPS_SEARCH, 76, 12, 360, 24, body);
    ui->lbl_apps_count = make_label(parent, L"0 ярлыков", 450, 14, 260, 22, body);
    ui->apps_list = CreateWindowExW(
        0, L"LISTBOX", L"", WS_CHILD | WS_VISIBLE | LBS_NOTIFY | WS_VSCROLL, 16, 44, 700, 432, parent,
        reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_APPS_LIST)), nullptr, nullptr);
    SendMessageW(ui->apps_list, WM_SETFONT, reinterpret_cast<WPARAM>(body), TRUE);
    style_dark_listbox(ui->apps_list);
    make_button(parent, L"+ Добавить", IDC_BTN_APP_ADD, 16, 486, 110, 32, body);
    make_button(parent, L"Удалить", IDC_BTN_APP_DEL, 132, 486, 100, 32, body);
    make_button(parent, L"Импорт игр", IDC_BTN_APP_IMPORT, 240, 486, 110, 32, body);
    make_button(parent, L"Скан игр", IDC_BTN_SCAN_GAMES, 358, 486, 100, 32, body);
    make_button(parent, L"Удалить скан", IDC_BTN_APP_DEL_SCAN, 466, 486, 120, 32, body);
}

void build_scenarios_page(HWND parent, AppUi* ui, HFONT body) {
    ui->scen_list = CreateWindowExW(
        0, L"LISTBOX", L"", WS_CHILD | WS_VISIBLE | LBS_NOTIFY | WS_VSCROLL, 16, 16, 200, 500, parent,
        reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_SCEN_LIST)), nullptr, nullptr);
    SendMessageW(ui->scen_list, WM_SETFONT, reinterpret_cast<WPARAM>(body), TRUE);
    style_dark_listbox(ui->scen_list);

    int x = 230;
    make_label(parent, L"Название:", x, 16, 80, 20, body);
    ui->scen_name = make_edit(parent, IDC_SCEN_NAME, x + 90, 14, 480, 24, body);
    make_label(parent, L"Описание:", x, 48, 80, 20, body);
    ui->scen_desc = make_edit(parent, IDC_SCEN_DESC, x + 90, 46, 480, 24, body);
    make_label(parent, L"Триггеры:", x, 80, 80, 20, body);
    ui->scen_triggers = make_edit(parent, IDC_SCEN_TRIGGERS, x + 90, 78, 480, 24, body);
    ui->scen_enabled = CreateWindowExW(
        0, L"BUTTON", L"Включён", WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, x, 110, 120, 24, parent,
        reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_SCEN_ENABLED)), nullptr, nullptr);
    SendMessageW(ui->scen_enabled, WM_SETFONT, reinterpret_cast<WPARAM>(body), TRUE);
    SendMessageW(ui->scen_enabled, BM_SETCHECK, BST_CHECKED, 0);
    ui->scen_stop_on_error = CreateWindowExW(
        0, L"BUTTON", L"Стоп при ошибке", WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, x + 130, 110, 160, 24,
        parent, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_SCEN_STOP_ERR)), nullptr, nullptr);
    SendMessageW(ui->scen_stop_on_error, WM_SETFONT, reinterpret_cast<WPARAM>(body), TRUE);
    make_label(parent, L"Шаги:", x, 140, 60, 20, body);
    ui->scen_steps_list = CreateWindowExW(
        0, L"LISTBOX", L"", WS_CHILD | WS_VISIBLE | LBS_NOTIFY | WS_VSCROLL, x, 162, 280, 180, parent,
        reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_SCEN_STEP_LIST)), nullptr, nullptr);
    SendMessageW(ui->scen_steps_list, WM_SETFONT, reinterpret_cast<WPARAM>(body), TRUE);
    style_dark_listbox(ui->scen_steps_list);

    const int ex = x + 300;
    make_label(parent, L"Тип:", ex, 162, 40, 20, body);
    ui->scen_step_type = make_combo(parent, IDC_SCEN_STEP_TYPE, ex + 45, 160, 160, 140, body);
    for (const wchar_t* t : {L"delay", L"url", L"app_index", L"command", L"exe", L"user_app"}) {
        SendMessageW(ui->scen_step_type, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(t));
    }
    SendMessageW(ui->scen_step_type, CB_SETCURSEL, 0, 0);
    make_label(parent, L"Параметр:", ex, 198, 70, 20, body);
    ui->scen_step_param = make_edit(parent, IDC_SCEN_STEP_PARAM, ex + 75, 196, 255, 24, body);
    make_label(parent, L"Пауза (сек):", ex, 232, 90, 20, body);
    ui->scen_step_delay = make_edit(parent, IDC_SCEN_STEP_DELAY, ex + 95, 230, 80, 24, body);
    set_text(ui->scen_step_delay, L"1");
    make_button(parent, L"+ Шаг", IDC_BTN_STEP_ADD, ex, 268, 80, 28, body);
    make_button(parent, L"− Шаг", IDC_BTN_STEP_DEL, ex + 88, 268, 80, 28, body);

    make_button(parent, L"Сохранить", IDC_BTN_SCEN_SAVE, x, 472, 100, 32, body);
    make_button(parent, L"Выполнить", IDC_BTN_SCEN_RUN, x + 108, 472, 100, 32, body);
    make_button(parent, L"Новый", IDC_BTN_SCEN_NEW, x + 216, 472, 80, 32, body);
    make_button(parent, L"Удалить", IDC_BTN_SCEN_DEL, x + 304, 472, 90, 32, body);
}

void build_settings_page(HWND parent, AppUi* ui, HFONT body) {
    int y = 16;
    make_label(parent, L"ГОЛОС И STT", 20, y, 200, 22, body);
    y += 28;
    make_label(parent, L"Whisper:", 20, y, 120, 22, body);
    ui->set_stt_model = make_combo(parent, IDC_SET_STT_MODEL, 150, y - 2, 200, 160, body);
    for (const wchar_t* m : {L"tiny", L"base", L"small", L"medium", L"large-v3"}) {
        SendMessageW(ui->set_stt_model, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(m));
    }
    const auto stt_model = utf8_to_wide(config().stt_model_name);
    int stt_sel = 3;
    for (int i = 0; i < 5; ++i) {
        wchar_t buf[32]{};
        SendMessageW(ui->set_stt_model, CB_GETLBTEXT, i, reinterpret_cast<LPARAM>(buf));
        if (stt_model == buf) {
            stt_sel = i;
            break;
        }
    }
    SendMessageW(ui->set_stt_model, CB_SETCURSEL, stt_sel, 0);
    y += 28;
    ui->lbl_stt_status = make_label(parent, L"", 150, y, 520, 22, body);
    refresh_stt_model_status(ui);
    y += 28;
    ui->set_stt_force_cpu = CreateWindowExW(
        0, L"BUTTON", L"Whisper только CPU (STT_FORCE_CPU)", WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, 150, y, 320,
        24, parent, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_SET_STT_FORCE_CPU)), nullptr, nullptr);
    SendMessageW(ui->set_stt_force_cpu, WM_SETFONT, reinterpret_cast<WPARAM>(body), TRUE);
    SendMessageW(ui->set_stt_force_cpu, BM_SETCHECK, config().stt_force_cpu ? BST_CHECKED : BST_UNCHECKED, 0);
    y += 32;
    make_label(parent, L"Микрофон:", 20, y, 120, 22, body);
    ui->set_mic = make_combo(parent, IDC_SET_MIC, 150, y - 2, 400, 200, body);
    make_button(parent, L"🎤 Тест", IDC_BTN_MIC_TEST, 560, y - 2, 80, 26, body);
    ui->lbl_mic_setting = make_label(parent, L"", 150, y + 28, 500, 22, body);
    y += 56;
    make_label(parent, L"Звук (вывод):", 20, y, 120, 22, body);
    ui->set_audio_out = make_combo(parent, IDC_SET_AUDIO_OUT, 150, y - 2, 400, 200, body);
    ui->lbl_audio_setting = make_label(parent, L"", 150, y + 28, 500, 22, body);
    y += 56;
    make_label(parent, L"Wake-word:", 20, y, 120, 22, body);
    ui->set_wake = make_edit(parent, IDC_SET_WAKE, 150, y, 400, 26, body);
    set_text(ui->set_wake, utf8_to_wide(config().wake_word_name));
    y += 40;
    make_label(parent, L"Wake движок:", 20, y, 120, 22, body);
    ui->set_wake_engine = make_combo(parent, IDC_SET_WAKE_ENGINE, 150, y - 2, 200, 120, body);
    SendMessageW(ui->set_wake_engine, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"vosk (native)"));
    SendMessageW(ui->set_wake_engine, CB_SETCURSEL, 0, 0);
    make_label(parent, L"openWakeWord — в C++ позже", 360, y, 260, 22, body);
    y += 40;
    make_label(parent, L"Бэкенд голоса:", 20, y, 120, 22, body);
    ui->set_voice_backend = make_combo(parent, IDC_SET_VOICE_BACKEND, 150, y - 2, 200, 120, body);
    SendMessageW(ui->set_voice_backend, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"auto"));
    SendMessageW(ui->set_voice_backend, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"native"));
    SendMessageW(ui->set_voice_backend, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"python"));
    const auto vb = utf8_to_wide(config().voice_backend);
    int vb_sel = 0;
    if (vb == L"native") {
        vb_sel = 1;
    } else if (vb == L"python") {
        vb_sel = 2;
    }
    SendMessageW(ui->set_voice_backend, CB_SETCURSEL, vb_sel, 0);
    y += 40;
    make_label(parent, L"Голос TTS:", 20, y, 120, 22, body);
    ui->set_voice_preset = make_combo(parent, IDC_SET_VOICE_PRESET, 150, y - 2, 400, 280, body);
    y += 36;
    ui->lbl_voice_status = make_label(parent, L"", 150, y, 500, 22, body);
    y += 28;
    make_button(parent, L"▶ Прослушать", IDC_BTN_VOICE_PREVIEW, 150, y, 140, 28, body);
    make_button(parent, L"⬇ Скачать Piper", IDC_BTN_VOICE_DOWNLOAD, 300, y, 160, 28, body);
    y += 40;
    make_label(parent, L"TTS скорость:", 20, y, 120, 22, body);
    ui->set_tts_rate = make_edit(parent, IDC_SET_TTS_RATE, 150, y, 120, 26, body);
    set_text(ui->set_tts_rate, utf8_to_wide(config().tts_rate));
    y += 48;
    make_label(parent, L"LLM И РЕЖИМ", 20, y, 200, 22, body);
    y += 28;
    make_label(parent, L"Модель LLM:", 20, y, 120, 22, body);
    ui->set_model = make_edit(parent, IDC_SET_MODEL, 150, y, 400, 26, body);
    set_text(ui->set_model, utf8_to_wide(config().model_name));
    y += 40;
    make_label(parent, L"API key:", 20, y, 120, 22, body);
    ui->set_apikey = make_edit(parent, IDC_SET_APIKEY, 150, y, 400, 26, body);
    set_text(ui->set_apikey, utf8_to_wide(config().api_key));
    y += 40;
    make_label(parent, L"РЕЖИМ РАБОТЫ", 20, y, 200, 22, body);
    y += 28;
    ui->perf_mode = config().performance_mode;
    const int card_w = 220;
    const int card_h = 110;
    ui->mode_cards[0] = make_mode_card(parent, IDC_MODE_FAST, 20, y, card_w, card_h);
    ui->mode_cards[1] = make_mode_card(parent, IDC_MODE_QUALITY, 20 + card_w + 12, y, card_w, card_h);
    ui->mode_cards[2] = make_mode_card(parent, IDC_MODE_HARD, 20 + (card_w + 12) * 2, y, card_w, card_h);
    y += card_h + 16;
    make_label(parent, L"Личность:", 20, y, 120, 22, body);
    ui->set_personality = make_combo(parent, IDC_SET_PERSONALITY, 150, y - 2, 200, 120, body);
    SendMessageW(ui->set_personality, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"normal"));
    SendMessageW(ui->set_personality, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"shard_soft"));
    SendMessageW(ui->set_personality, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"shard_hard"));
    const auto pers = utf8_to_wide(config().personality_mode);
    if (pers == L"shard_soft") {
        SendMessageW(ui->set_personality, CB_SETCURSEL, 1, 0);
    } else if (pers == L"shard_hard") {
        SendMessageW(ui->set_personality, CB_SETCURSEL, 2, 0);
    } else {
        SendMessageW(ui->set_personality, CB_SETCURSEL, 0, 0);
    }
    y += 36;
    ui->set_shard_consent = CreateWindowExW(
        0, L"BUTTON", L"Согласие 18+ (shard_hard)", WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, 150, y, 320,
        24, parent, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_SET_SHARD_CONSENT)), nullptr, nullptr);
    SendMessageW(ui->set_shard_consent, WM_SETFONT, reinterpret_cast<WPARAM>(body), TRUE);
    SendMessageW(ui->set_shard_consent, BM_SETCHECK, config().shard_hard_consent ? BST_CHECKED : BST_UNCHECKED, 0);
    y += 40;
    ui->set_auto_start = CreateWindowExW(0, L"BUTTON", L"Автозапуск ассистента", WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX,
                                         150, y, 320, 24, parent,
                                         reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_SET_AUTO_START)), nullptr,
                                         nullptr);
    SendMessageW(ui->set_auto_start, WM_SETFONT, reinterpret_cast<WPARAM>(body), TRUE);
    SendMessageW(ui->set_auto_start, BM_SETCHECK, config().auto_start_assistant ? BST_CHECKED : BST_UNCHECKED, 0);
    y += 32;
    ui->set_minimize_tray = CreateWindowExW(
        0, L"BUTTON", L"Сворачивать в трей при закрытии", WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, 150, y, 360,
        24, parent, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_SET_MINIMIZE_TRAY)), nullptr, nullptr);
    SendMessageW(ui->set_minimize_tray, WM_SETFONT, reinterpret_cast<WPARAM>(body), TRUE);
    SendMessageW(ui->set_minimize_tray, BM_SETCHECK, config().minimize_to_tray ? BST_CHECKED : BST_UNCHECKED, 0);
    y += 40;
    make_label(parent, L"Ollama URL:", 20, y, 120, 22, body);
    ui->set_ollama_url = make_edit(parent, IDC_SET_OLLAMA_URL, 150, y, 400, 26, body);
    set_text(ui->set_ollama_url, utf8_to_wide(config().ollama_base_url));
    y += 40;
    make_label(parent, L"Ollama модель:", 20, y, 120, 22, body);
    ui->set_ollama_model = make_edit(parent, IDC_SET_OLLAMA_MODEL, 150, y, 400, 26, body);
    set_text(ui->set_ollama_model, utf8_to_wide(config().ollama_model));
    y += 50;
    ui->lbl_index_count = make_label(parent, L"Индекс приложений: …", 20, y, 500, 22, body);
    y += 28;
    make_button(parent, L"Пересканировать Пуск", IDC_BTN_RESCAN_APPS, 150, y, 180, 32, body);
    make_button(parent, L"Удалить индекс", IDC_BTN_DELETE_INDEX, 340, y, 140, 32, body);
    y += 40;
    ui->lbl_manual_count = make_label(parent, L"Ручных ярлыков: …", 20, y, 500, 22, body);
    y += 28;
    make_button(parent, L"Удалить ручные ярлыки", IDC_BTN_DELETE_MANUAL, 150, y, 200, 32, body);
    y += 45;
    make_button(parent, L"Сохранить .env", IDC_SET_SAVE, 150, y, 160, 32, body);
    make_button(parent, L"Сброс GUI", IDC_BTN_SET_RESET, 320, y, 140, 32, body);
    y += 40;
    ui->lbl_version = make_label(parent,
                                 (std::wstring(L"JArbis C++ v") + utf8_to_wide(config().version)).c_str(), 20,
                                 y, 560, 22, body);
    populate_mic_combo(ui);
    populate_output_combo(ui);
    populate_voice_presets(ui);
    refresh_settings_counts(ui);
}

void build_logs_page(HWND parent, AppUi* ui, HFONT body) {
    ui->lbl_log_info = make_label(parent, L"jarvis.log · LIVE", 16, 20, 360, 22, body);
    make_button(parent, L"▼ Вниз", IDC_BTN_LOG_TAIL, 380, 16, 80, 30, body);
    make_button(parent, L"Экспорт", IDC_BTN_LOG_EXPORT, 520, 16, 90, 30, body);
    make_button(parent, L"Обновить", IDC_BTN_LOG_REFRESH, 620, 16, 100, 30, body);
    ui->log_view = make_rich_edit(parent, IDC_LOG_VIEW, 16, 54, 704, 490, body);
    attach_log_view_subclass(ui);
}

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    AppUi* ui = reinterpret_cast<AppUi*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));

    switch (msg) {
        case WM_CREATE: {
            auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
            ui = static_cast<AppUi*>(cs->lpCreateParams);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(ui));
            ui->hwnd = hwnd;
            ui->font_body = make_font(-14);
            ui->font_heading = make_font(-18, true);
            ui->brush_bg = CreateSolidBrush(parse_color(theme::COLOR_BG));
            ui->brush_panel = CreateSolidBrush(parse_color(theme::COLOR_PANEL));

            LoadLibraryW(L"Msftedit.dll");

            ui->engine.set_on_state_changed([ui, hwnd]() { PostMessageW(hwnd, WM_APP_REFRESH, 0, 0); });

            // Sidebar
            for (int i = 0; i < PageCount; ++i) {
                ui->nav_btns[i] = make_nav_button(hwnd, kNavLabels[i], IDC_NAV_BASE + i, 8, 60 + i * 40,
                                                  theme::SIDEBAR_WIDTH - 16, 34, ui->font_body);
            }

            ui->top_title = make_label(hwnd, L"JArbis HUD", 0, 0, 600, 40, ui->font_heading);
            SetWindowPos(ui->top_title, nullptr, theme::SIDEBAR_WIDTH + 20, 12, 600, 40, SWP_NOZORDER);
            ui->lbl_personality_badge =
                make_label(hwnd, L"NORMAL", theme::SIDEBAR_WIDTH + 620, 18, 120, 24, ui->font_body);
            ui->lbl_voice_backend =
                make_label(hwnd, L"VOICE", theme::SIDEBAR_WIDTH + 480, 18, 130, 24, ui->font_body);

            const int cx = theme::SIDEBAR_WIDTH + 12;
            const int cy = theme::TOPBAR_HEIGHT + 8;
            const int cw = 760;
            const int ch = 560;
            for (int i = 0; i < PageCount; ++i) {
                ui->pages[i] = CreateWindowExW(
                    0, PAGE_CLASS, L"", WS_CHILD | WS_CLIPCHILDREN | (i == 0 ? WS_VISIBLE : 0), cx, cy, cw,
                    ch, hwnd, nullptr, GetModuleHandleW(nullptr), nullptr);
                ui->hud_bg[i] = create_hud_background(ui->pages[i], i == PageDashboard);
            }
            build_dashboard(ui->pages[PageDashboard], ui, ui->font_body, ui->font_heading);
            build_apps_page(ui->pages[PageApps], ui, ui->font_body);
            build_scenarios_page(ui->pages[PageScenarios], ui, ui->font_body);
            {
                RECT prc{};
                GetClientRect(ui->pages[PageSettings], &prc);
                auto* scroll_st = new SettingsScrollState();
                ui->settings_scroll =
                    CreateWindowExW(0, SETTINGS_SCROLL_CLASS, L"",
                                    WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN, 0, 0, prc.right, prc.bottom,
                                    ui->pages[PageSettings], nullptr, GetModuleHandleW(nullptr), nullptr);
                SetWindowLongPtrW(ui->settings_scroll, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(scroll_st));
                scroll_st->inner = CreateWindowExW(
                    0, PAGE_CLASS, L"", WS_CHILD | WS_VISIBLE, 0, 0, prc.right, SETTINGS_INNER_H,
                    ui->settings_scroll, nullptr, GetModuleHandleW(nullptr), nullptr);
                ui->settings_inner = scroll_st->inner;
                scroll_st->max_scroll = SETTINGS_INNER_H - prc.bottom;
                if (scroll_st->max_scroll < 0) {
                    scroll_st->max_scroll = 0;
                }
                build_settings_page(scroll_st->inner, ui, ui->font_body);
            }
            build_logs_page(ui->pages[PageLogs], ui, ui->font_body);
            for (int i = 0; i < PageCount; ++i) {
                layout_page_hud_bg(ui->pages[i], ui->hud_bg[i]);
                send_hud_background_to_back(ui->hud_bg[i]);
            }
            add_tray(ui);
            SetTimer(hwnd, ID_TIMER_ORB, 33, nullptr);
            SetTimer(hwnd, ID_TIMER_POLL, 80, nullptr);
            SetTimer(hwnd, ID_TIMER_BG, 50, nullptr);
            ui->perf_mode = config().performance_mode;
            refresh_dashboard(ui);
            if (config().auto_start_assistant) {
                ui->engine.start();
                refresh_dashboard(ui);
            }
            return 0;
        }
        case WM_SIZE: {
            if (!ui) {
                break;
            }
            RECT rc;
            GetClientRect(hwnd, &rc);
            const int cx = theme::SIDEBAR_WIDTH + 12;
            const int cy = theme::TOPBAR_HEIGHT + 8;
            const int cw = rc.right - cx - 12;
            const int ch = rc.bottom - cy - 12;
            for (int i = 0; i < PageCount; ++i) {
                SetWindowPos(ui->pages[i], nullptr, cx, cy, cw, ch, SWP_NOZORDER);
                layout_page_hud_bg(ui->pages[i], ui->hud_bg[i]);
            }
            if (ui->settings_scroll) {
                SetWindowPos(ui->settings_scroll, nullptr, 0, 0, cw, ch, SWP_NOZORDER);
                auto* scroll_st = reinterpret_cast<SettingsScrollState*>(
                    GetWindowLongPtrW(ui->settings_scroll, GWLP_USERDATA));
                if (scroll_st && scroll_st->inner) {
                    SetWindowPos(scroll_st->inner, nullptr, 0, -scroll_st->scroll_y, cw, SETTINGS_INNER_H,
                                 SWP_NOZORDER);
                    scroll_st->max_scroll = SETTINGS_INNER_H - ch;
                    if (scroll_st->max_scroll < 0) {
                        scroll_st->max_scroll = 0;
                    }
                }
            }
            return 0;
        }
        case WM_ERASEBKGND:
            if (ui) {
                RECT rc;
                GetClientRect(hwnd, &rc);
                paint_hud_background(reinterpret_cast<HDC>(wParam), rc, ui->bg_phase, false);
                return 1;
            }
            break;
        case WM_DRAWITEM: {
            const auto* dis = reinterpret_cast<DRAWITEMSTRUCT*>(lParam);
            if (!ui) {
                break;
            }
            if (dis->CtlID >= IDC_NAV_BASE && dis->CtlID < IDC_NAV_BASE + PageCount) {
                const int idx = dis->CtlID - IDC_NAV_BASE;
                paint_nav_item(dis->hDC, dis->rcItem, kNavLabels[idx],
                               ui->current == static_cast<Page>(idx));
                return TRUE;
            }
            if (dis->CtlID == IDC_ORB) {
                const auto st = ui->engine.snapshot();
                Gdiplus::Graphics g(dis->hDC);
                draw_orb(g, dis->rcItem, st.status, ui->orb_phase, st.mic_level);
                return TRUE;
            }
            if (dis->CtlID >= IDC_STAT_ENGINE && dis->CtlID <= IDC_STAT_WAKE) {
                const int idx = dis->CtlID - IDC_STAT_ENGINE;
                paint_stat_tile(dis->hDC, dis->rcItem, kStatIcons[idx], kStatTitles[idx],
                                ui->stat_values[idx].c_str(), ui->stat_accents[idx]);
                return TRUE;
            }
            if (dis->CtlID == IDC_PANEL_ORB) {
                paint_panel_frame(dis->hDC, dis->rcItem, true);
                return TRUE;
            }
            if (dis->CtlID == IDC_PANEL_DIALOG) {
                paint_panel_frame(dis->hDC, dis->rcItem, false);
                return TRUE;
            }
            if (dis->CtlID == IDC_LBL_USER) {
                paint_conversation_bubble(dis->hDC, dis->rcItem, ui->bubble_user_text.c_str(), true);
                return TRUE;
            }
            if (dis->CtlID == IDC_LBL_ASSISTANT) {
                paint_conversation_bubble(dis->hDC, dis->rcItem, ui->bubble_assistant_text.c_str(), false);
                return TRUE;
            }
            if (dis->CtlID >= IDC_MODE_FAST && dis->CtlID <= IDC_MODE_HARD) {
                const char* mode_id = dis->CtlID == IDC_MODE_FAST   ? core::MODE_FAST
                                      : dis->CtlID == IDC_MODE_HARD ? core::MODE_HARD
                                                                    : core::MODE_QUALITY;
                const auto& info = core::mode_ui_info(mode_id);
                const bool selected = core::normalize_performance_mode(ui->perf_mode) == mode_id;
                paint_mode_card(dis->hDC, dis->rcItem, utf8_to_wide(info.icon).c_str(),
                                utf8_to_wide(info.title).c_str(), utf8_to_wide(info.tagline).c_str(),
                                utf8_to_wide(info.hint).c_str(), parse_color_utf8(info.color), selected);
                return TRUE;
            }
            break;
        }
        case WM_TIMER:
            if (wParam == ID_TIMER_ORB && ui) {
                const auto st = ui->engine.snapshot();
                const OrbAnimProfile prof = orb_profile(st.status);
                ui->orb_phase += prof.speed;
                InvalidateRect(ui->orb, nullptr, FALSE);
            } else if (wParam == ID_TIMER_BG && ui) {
                ui->bg_phase += 0.04f;
                if (ui->current == PageDashboard && ui->hud_bg[PageDashboard]) {
                    set_hud_background_phase(ui->hud_bg[PageDashboard], ui->bg_phase);
                    InvalidateRect(ui->hud_bg[PageDashboard], nullptr, FALSE);
                }
            } else if (wParam == ID_TIMER_POLL && ui) {
                poll_gui_events(ui);
            } else if (wParam == ID_TIMER_LOGS && ui && ui->current == PageLogs) {
                refresh_logs(ui);
            }
            return 0;
        case WM_CTLCOLOREDIT: {
            if (!ui) {
                break;
            }
            auto* hdc = reinterpret_cast<HDC>(wParam);
            const COLORREF panel = parse_color(theme::COLOR_PANEL);
            SetBkMode(hdc, OPAQUE);
            SetBkColor(hdc, panel);
            SetTextColor(hdc, parse_color(theme::COLOR_TEXT));
            return reinterpret_cast<LRESULT>(ui->brush_panel);
        }
        case WM_CTLCOLORLISTBOX: {
            if (!ui) {
                break;
            }
            auto* hdc = reinterpret_cast<HDC>(wParam);
            const COLORREF panel = parse_color(theme::COLOR_PANEL);
            SetBkMode(hdc, OPAQUE);
            SetBkColor(hdc, panel);
            SetTextColor(hdc, parse_color(theme::COLOR_TEXT));
            return reinterpret_cast<LRESULT>(ui->brush_panel);
        }
        case WM_CTLCOLORSTATIC: {
            if (!ui) {
                break;
            }
            auto* hdc = reinterpret_cast<HDC>(wParam);
            const HWND ctrl = reinterpret_cast<HWND>(lParam);
            const LONG style = GetWindowLongW(ctrl, GWL_STYLE);
            if (style & SS_OWNERDRAW) {
                SetBkMode(hdc, TRANSPARENT);
                return reinterpret_cast<LRESULT>(GetStockObject(NULL_BRUSH));
            }
            const COLORREF top = parse_color(theme::COLOR_BG);
            const COLORREF panel = parse_color(theme::COLOR_PANEL);
            if (ctrl == ui->top_title || ctrl == ui->lbl_personality_badge || ctrl == ui->lbl_voice_backend ||
                ctrl == ui->lbl_log_info) {
                SetBkMode(hdc, OPAQUE);
                SetBkColor(hdc, top);
                SetTextColor(hdc, parse_color(theme::COLOR_TEXT_SEC));
                return reinterpret_cast<LRESULT>(ui->brush_bg);
            }
            SetBkMode(hdc, OPAQUE);
            SetBkColor(hdc, panel);
            SetTextColor(hdc, parse_color(theme::COLOR_TEXT_SEC));
            return reinterpret_cast<LRESULT>(ui->brush_panel);
        }
        case WM_CTLCOLORBTN: {
            if (!ui) {
                break;
            }
            auto* hdc = reinterpret_cast<HDC>(wParam);
            SetBkMode(hdc, OPAQUE);
            SetBkColor(hdc, parse_color(theme::COLOR_PANEL));
            SetTextColor(hdc, parse_color(theme::COLOR_TEXT_SEC));
            return reinterpret_cast<LRESULT>(ui->brush_panel);
        }
        case WM_APP_MIC_DONE:
            if (ui) {
                ui->mic_testing = false;
                ui->settings_mic_testing = false;
                EnableWindow(GetDlgItem(hwnd, IDC_BTN_MIC), TRUE);
                EnableWindow(GetDlgItem(hwnd, IDC_BTN_MIC_TEST), TRUE);
                const std::wstring msg = utf8_to_wide(ui->mic_test_result);
                if (wParam == 1 && ui->lbl_mic_setting) {
                    set_text(ui->lbl_mic_setting, msg);
                } else {
                    set_text(ui->lbl_mic_status, msg);
                }
                refresh_dashboard(ui);
            }
            return 0;
        case WM_APP_VOICE_PREVIEW_DONE:
            if (ui) {
                ui->voice_previewing = false;
                EnableWindow(GetDlgItem(hwnd, IDC_BTN_VOICE_PREVIEW), TRUE);
            }
            return 0;
        case WM_APP_VOICE_DOWNLOAD_DONE:
            if (ui) {
                ui->voice_downloading = false;
                EnableWindow(GetDlgItem(hwnd, IDC_BTN_VOICE_DOWNLOAD), TRUE);
                populate_voice_presets(ui);
                MessageBoxW(hwnd, utf8_to_wide(ui->mic_test_result).c_str(), L"Скачивание голоса",
                            ui->mic_test_result.find("успеш") != std::string::npos ? MB_OK : MB_ICONWARNING);
            }
            return 0;
        case WM_APP_REFRESH:
            if (ui) {
                if (ui->current == PageLogs) {
                    refresh_logs(ui);
                } else {
                    refresh_dashboard(ui);
                }
            }
            return 0;
        case WM_TRAYICON:
            if (lParam == WM_LBUTTONDBLCLK) {
                ShowWindow(hwnd, SW_SHOW);
                SetForegroundWindow(hwnd);
            } else if (lParam == WM_RBUTTONUP && ui) {
                POINT pt;
                GetCursorPos(&pt);
                HMENU menu = CreatePopupMenu();
                AppendMenuW(menu, MF_STRING, 1, L"Открыть");
                const wchar_t* engine_label = ui->engine.is_running() ? L"■ Остановить движок" : L"▶ Запустить движок";
                AppendMenuW(menu, MF_STRING, 3, engine_label);
                const wchar_t* mute_label = ui->engine.tts_muted() ? L"🔊 Включить звук" : L"🔇 Без звука";
                AppendMenuW(menu, MF_STRING, 4, mute_label);
                AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
                AppendMenuW(menu, MF_STRING, 2, L"Выход");
                SetForegroundWindow(hwnd);
                const UINT cmd = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON, pt.x, pt.y, 0, hwnd, nullptr);
                DestroyMenu(menu);
                if (cmd == 1) {
                    ShowWindow(hwnd, SW_SHOW);
                    SetForegroundWindow(hwnd);
                } else if (cmd == 3) {
                    if (ui->engine.is_running()) {
                        ui->engine.stop();
                    } else {
                        ui->engine.start();
                    }
                    refresh_dashboard(ui);
                } else if (cmd == 4) {
                    ui->engine.set_tts_muted(!ui->engine.tts_muted());
                    refresh_dashboard(ui);
                } else if (cmd == 2) {
                    ui->engine.stop();
                    remove_tray(ui);
                    DestroyWindow(hwnd);
                }
            }
            return 0;
        case WM_KEYDOWN:
            if (ui && wParam == 'S' && (GetKeyState(VK_CONTROL) & 0x8000) && ui->current == PageSettings) {
                save_env_settings(ui);
                return 0;
            }
            break;
        case WM_COMMAND: {
            if (!ui) {
                break;
            }
            const int id = LOWORD(wParam);
            if (id >= IDC_NAV_BASE && id < IDC_NAV_BASE + PageCount) {
                show_page(ui, static_cast<Page>(id - IDC_NAV_BASE));
                return 0;
            }
            if (id == IDC_BTN_START) {
                ui->engine.start();
                refresh_dashboard(ui);
                return 0;
            }
            if (id == IDC_BTN_STOP) {
                ui->engine.stop();
                refresh_dashboard(ui);
                return 0;
            }
            if (id == IDC_BTN_MIC) {
                if (ui->mic_testing) {
                    return 0;
                }
                ui->mic_testing = true;
                EnableWindow(GetDlgItem(hwnd, IDC_BTN_MIC), FALSE);
                set_text(ui->lbl_mic_status, L"Скажите фразу в течение 4 секунд…");
                ui->engine.request_mic_test([ui, hwnd](const std::string& result) {
                    ui->mic_test_result = result;
                    PostMessageW(hwnd, WM_APP_MIC_DONE, 0, 0);
                });
                return 0;
            }
            if (id == IDC_CMD_SEND) {
                const auto text = wide_to_utf8(get_text(ui->cmd_edit));
                SetWindowTextW(ui->cmd_edit, L"");
                ui->engine.submit_text(text);
                return 0;
            }
            if (id == IDC_BTN_SCAN_GAMES) {
                const auto games = commands::scan_games();
                std::wstring games_msg = L"Найдено игр: " + std::to_wstring(games.size());
                MessageBoxW(hwnd, games_msg.c_str(), L"Скан игр", MB_OK);
                return 0;
            }
            if (id == IDC_BTN_APP_ADD) {
                AddAppForm form;
                form.voice_triggers = L"открой , запусти ";
                if (show_add_app_dialog(hwnd, form)) {
                    const auto triggers = split_csv(form.voice_triggers);
                    const auto [app, err] = commands::add_shortcut(
                        wide_to_utf8(form.display_name), wide_to_utf8(form.action_type), triggers,
                        wide_to_utf8(form.action_type) == "exe" ? wide_to_utf8(form.target_path) : "",
                        wide_to_utf8(form.action_type) == "url" ? wide_to_utf8(form.target_path) : "",
                        wide_to_utf8(form.action_type) == "folder" ? wide_to_utf8(form.target_path) : "");
                    if (!err.empty()) {
                        MessageBoxW(hwnd, utf8_to_wide(err).c_str(), L"Ошибка", MB_ICONERROR);
                    } else {
                        refresh_apps_list(ui);
                    }
                }
                return 0;
            }
            if (id == IDC_BTN_APP_DEL) {
                const int sel = static_cast<int>(SendMessageW(ui->apps_list, LB_GETCURSEL, 0, 0));
                if (sel >= 0 && sel < static_cast<int>(ui->app_ids.size())) {
                    commands::delete_user_app(ui->app_ids[static_cast<size_t>(sel)]);
                    refresh_apps_list(ui);
                }
                return 0;
            }
            if (id == IDC_BTN_APP_IMPORT) {
                const auto games = commands::scan_games();
                const int added = commands::import_game_candidates(games);
                std::wstring msg = L"Импортировано игр: " + std::to_wstring(added);
                MessageBoxW(hwnd, msg.c_str(), L"Импорт", MB_OK);
                refresh_apps_list(ui);
                return 0;
            }
            if (id == IDC_BTN_APP_DEL_SCAN) {
                const int count = commands::count_scanned_apps();
                if (count == 0) {
                    MessageBoxW(hwnd, L"Нет ярлыков из скана игр.", L"Ярлыки", MB_OK);
                    return 0;
                }
                if (MessageBoxW(hwnd,
                                (L"Удалить ярлыки из скана игр (" + std::to_wstring(count) +
                                 L" шт.)?\nРучные ярлыки не затронуты.")
                                    .c_str(),
                                L"Удаление скана", MB_YESNO | MB_ICONWARNING) != IDYES) {
                    return 0;
                }
                const int removed = commands::delete_scanned_apps();
                refresh_apps_list(ui);
                refresh_settings_counts(ui);
                refresh_dashboard(ui);
                MessageBoxW(hwnd, (L"Удалено: " + std::to_wstring(removed)).c_str(), L"Ярлыки", MB_OK);
                return 0;
            }
            if (id == IDC_SCEN_LIST && HIWORD(wParam) == LBN_SELCHANGE) {
                const int sel = static_cast<int>(SendMessageW(ui->scen_list, LB_GETCURSEL, 0, 0));
                if (sel >= 0 && sel < static_cast<int>(ui->scen_ids.size())) {
                    if (auto sc = commands::get_scenario_by_id(ui->scen_ids[static_cast<size_t>(sel)])) {
                        load_scenario_form(ui, *sc);
                    }
                }
                return 0;
            }
            if (id == IDC_BTN_SCEN_SAVE) {
                save_scenario_from_form(ui, hwnd);
                return 0;
            }
            if (id == IDC_BTN_SCEN_RUN) {
                if (ui->scen_selected_id.empty()) {
                    MessageBoxW(hwnd, L"Выберите сценарий.", L"JArbis", MB_OK);
                    return 0;
                }
                const auto result = commands::run_scenario(ui->scen_selected_id);
                ui->engine.append_log(result);
                MessageBoxW(hwnd, utf8_to_wide(result).c_str(), L"Сценарий", MB_OK);
                refresh_dashboard(ui);
                return 0;
            }
            if (id == IDC_BTN_SCEN_NEW) {
                ui->scen_selected_id.clear();
                commands::Scenario empty;
                empty.enabled = true;
                commands::ScenarioStep delay_step;
                delay_step.type = "delay";
                delay_step.delay_sec = 1.0;
                empty.steps.push_back(delay_step);
                load_scenario_form(ui, empty);
                return 0;
            }
            if (id == IDC_BTN_SCEN_DEL) {
                if (!ui->scen_selected_id.empty()) {
                    commands::delete_scenario(ui->scen_selected_id);
                    ui->scen_selected_id.clear();
                    ui->scen_steps_buffer.clear();
                    refresh_scenarios_list(ui);
                    set_text(ui->scen_name, L"");
                    set_text(ui->scen_desc, L"");
                    set_text(ui->scen_triggers, L"");
                    refresh_step_list(ui);
                }
                return 0;
            }
            if (id == IDC_SCEN_STEP_LIST && HIWORD(wParam) == LBN_SELCHANGE) {
                const int sel = static_cast<int>(SendMessageW(ui->scen_steps_list, LB_GETCURSEL, 0, 0));
                load_step_to_form(ui, sel);
                return 0;
            }
            if (id == IDC_BTN_STEP_ADD) {
                save_step_from_form(ui);
                commands::ScenarioStep st;
                st.type = "delay";
                st.delay_sec = 1.0;
                ui->scen_steps_buffer.push_back(st);
                refresh_step_list(ui);
                const int last = static_cast<int>(ui->scen_steps_buffer.size()) - 1;
                SendMessageW(ui->scen_steps_list, LB_SETCURSEL, last, 0);
                load_step_to_form(ui, last);
                return 0;
            }
            if (id == IDC_BTN_STEP_DEL) {
                const int sel = static_cast<int>(SendMessageW(ui->scen_steps_list, LB_GETCURSEL, 0, 0));
                if (sel >= 0 && sel < static_cast<int>(ui->scen_steps_buffer.size())) {
                    ui->scen_steps_buffer.erase(ui->scen_steps_buffer.begin() + sel);
                    refresh_step_list(ui);
                }
                return 0;
            }
            if (id == IDC_BTN_RESCAN_APPS) {
                const auto entries = commands::build_app_index(true);
                if (commands::save_app_index(entries)) {
                    refresh_settings_counts(ui);
                    MessageBoxW(hwnd, (L"Пересканировано: " + std::to_wstring(entries.size()) + L" приложений").c_str(),
                                L"Индекс", MB_OK);
                } else {
                    MessageBoxW(hwnd, L"Не удалось сохранить индекс.", L"Ошибка", MB_ICONERROR);
                }
                return 0;
            }
            if (id == IDC_BTN_DELETE_INDEX) {
                if (MessageBoxW(hwnd,
                                L"Удалить файл индекса приложений?\n"
                                L"Джарвис перестанет знать установленные программы до пересканирования.",
                                L"Удаление индекса", MB_YESNO | MB_ICONWARNING) != IDYES) {
                    return 0;
                }
                const auto [ok, msg] = commands::delete_app_index();
                MessageBoxW(hwnd, utf8_to_wide(msg).c_str(), ok ? L"Индекс" : L"Ошибка",
                            ok ? MB_OK : MB_ICONERROR);
                refresh_settings_counts(ui);
                return 0;
            }
            if (id == IDC_BTN_DELETE_MANUAL) {
                const int count = commands::count_manual_apps();
                if (count == 0) {
                    MessageBoxW(hwnd, L"Нет ручных ярлыков для удаления.", L"Ярлыки", MB_OK);
                    return 0;
                }
                if (MessageBoxW(hwnd,
                                (L"Удалить все ручные ярлыки (" + std::to_wstring(count) +
                                 L" шт.)?\nЯрлыки из скана игр не затронуты.")
                                    .c_str(),
                                L"Удаление ярлыков", MB_YESNO | MB_ICONWARNING) != IDYES) {
                    return 0;
                }
                const int removed = commands::delete_manual_apps();
                refresh_apps_list(ui);
                refresh_settings_counts(ui);
                refresh_dashboard(ui);
                MessageBoxW(hwnd, (L"Удалено: " + std::to_wstring(removed)).c_str(), L"Ярлыки", MB_OK);
                return 0;
            }
            if (id == IDC_MODE_FAST) {
                select_perf_mode(ui, core::MODE_FAST);
                return 0;
            }
            if (id == IDC_MODE_QUALITY) {
                select_perf_mode(ui, core::MODE_QUALITY);
                return 0;
            }
            if (id == IDC_MODE_HARD) {
                select_perf_mode(ui, core::MODE_HARD);
                return 0;
            }
            if (id == IDC_APPS_SEARCH && HIWORD(wParam) == EN_CHANGE) {
                refresh_apps_list(ui);
                return 0;
            }
            if (id == IDC_SET_VOICE_BACKEND && HIWORD(wParam) == CBN_SELCHANGE) {
                populate_voice_presets(ui);
                refresh_dashboard(ui);
                return 0;
            }
            if (id == IDC_SET_MIC && HIWORD(wParam) == CBN_SELCHANGE) {
                apply_mic_selection(ui);
                return 0;
            }
            if (id == IDC_SET_AUDIO_OUT && HIWORD(wParam) == CBN_SELCHANGE) {
                apply_output_selection(ui);
                return 0;
            }
            if (id == IDC_BTN_MIC_TEST) {
                if (ui->settings_mic_testing || ui->mic_testing) {
                    return 0;
                }
                apply_mic_selection(ui);
                ui->settings_mic_testing = true;
                EnableWindow(GetDlgItem(hwnd, IDC_BTN_MIC_TEST), FALSE);
                set_text(ui->lbl_mic_setting, L"Скажите фразу в течение 4 секунд…");
                ui->engine.request_mic_test([ui, hwnd](const std::string& result) {
                    ui->mic_test_result = result;
                    PostMessageW(hwnd, WM_APP_MIC_DONE, 1, 0);
                });
                return 0;
            }
            if (id == IDC_SET_VOICE_PRESET && HIWORD(wParam) == CBN_SELCHANGE) {
                const int sel = static_cast<int>(SendMessageW(ui->set_voice_preset, CB_GETCURSEL, 0, 0));
                if (sel >= 0 && sel < static_cast<int>(ui->voice_presets.size())) {
                    set_text(ui->set_tts_rate,
                             utf8_to_wide(ui->voice_presets[static_cast<size_t>(sel)].tts_rate));
                }
                update_voice_status_label(ui);
                return 0;
            }
            if (id == IDC_BTN_VOICE_PREVIEW) {
                if (ui->voice_previewing) {
                    return 0;
                }
                const int sel = static_cast<int>(SendMessageW(ui->set_voice_preset, CB_GETCURSEL, 0, 0));
                if (sel < 0 || sel >= static_cast<int>(ui->voice_preset_ids.size())) {
                    return 0;
                }
                const std::string preset_id = ui->voice_preset_ids[static_cast<size_t>(sel)];
                if (preset_id == "fallback") {
                    MessageBoxW(hwnd, L"Каталог голосов недоступен. Проверьте Python JArbis.", L"JArbis",
                                MB_ICONWARNING);
                    return 0;
                }
                const auto* preset = selected_voice_preset(ui);
                if (preset && voice::uses_native_voice() && voice::preset_needs_python(*preset)) {
                    MessageBoxW(hwnd,
                                L"Этот пресет (Edge-TTS) работает только с VOICE_BACKEND=python.\n"
                                L"Выберите Piper/SAPI или переключите бэкенд в настройках.",
                                L"JArbis", MB_OK | MB_ICONWARNING);
                    return 0;
                }
                ui->voice_previewing = true;
                EnableWindow(GetDlgItem(hwnd, IDC_BTN_VOICE_PREVIEW), FALSE);
                std::thread([ui, hwnd, preset_id]() {
                    voice::preview_voice_preset(preset_id);
                    PostMessageW(hwnd, WM_APP_VOICE_PREVIEW_DONE, 0, 0);
                }).detach();
                return 0;
            }
            if (id == IDC_BTN_VOICE_DOWNLOAD) {
                if (ui->voice_downloading) {
                    return 0;
                }
                const auto* preset = selected_voice_preset(ui);
                if (!preset) {
                    return 0;
                }
                if (preset->engine != "piper") {
                    MessageBoxW(hwnd,
                                L"Скачивание доступно только для Piper HD (офлайн).\n"
                                L"Edge-TTS работает онлайн без загрузки.",
                                L"JArbis", MB_OK | MB_ICONINFORMATION);
                    return 0;
                }
                if (preset->downloaded) {
                    MessageBoxW(hwnd, L"Модель Piper уже скачана.", L"JArbis", MB_OK | MB_ICONINFORMATION);
                    return 0;
                }
                const std::string piper_id = preset->piper_voice;
                ui->voice_downloading = true;
                EnableWindow(GetDlgItem(hwnd, IDC_BTN_VOICE_DOWNLOAD), FALSE);
                std::thread([ui, hwnd, piper_id]() {
                    const bool ok = voice::download_piper_voice(piper_id);
                    ui->mic_test_result = ok ? "Скачивание успешно завершено." : "Не удалось скачать модель Piper.";
                    PostMessageW(hwnd, WM_APP_VOICE_DOWNLOAD_DONE, 0, 0);
                }).detach();
                return 0;
            }
            if (id == IDC_SET_SAVE) {
                save_env_settings(ui);
                return 0;
            }
            if (id == IDC_BTN_CLEAR_LOG) {
                ui->engine.clear_event_log();
                SetWindowTextW(ui->event_log, L"");
                ui->event_log_rendered = 0;
                return 0;
            }
            if (id == IDC_BTN_LOG_REFRESH) {
                refresh_logs(ui);
                return 0;
            }
            if (id == IDC_BTN_LOG_TAIL) {
                ui->logs_follow_tail = true;
                refresh_logs(ui);
                return 0;
            }
            if (id == IDC_BTN_LOG_EXPORT) {
                export_log_file(hwnd);
                return 0;
            }
            if (id == IDC_BTN_SET_RESET) {
                reset_gui_settings_ui(ui);
                return 0;
            }
            break;
        }
        case WM_CLOSE:
            if (ui) {
                if (config().minimize_to_tray) {
                    ShowWindow(hwnd, SW_HIDE);
                    show_tray_hint_once(hwnd);
                } else {
                    DestroyWindow(hwnd);
                }
                return 0;
            }
            break;
        case WM_DESTROY:
            if (ui) {
                KillTimer(hwnd, ID_TIMER_ORB);
                KillTimer(hwnd, ID_TIMER_POLL);
                KillTimer(hwnd, ID_TIMER_BG);
                KillTimer(hwnd, ID_TIMER_LOGS);
                if (ui->settings_scroll) {
                    auto* scroll_st = reinterpret_cast<SettingsScrollState*>(
                        GetWindowLongPtrW(ui->settings_scroll, GWLP_USERDATA));
                    delete scroll_st;
                }
                ui->engine.stop();
                remove_tray(ui);
                DeleteObject(ui->font_body);
                DeleteObject(ui->font_heading);
                DeleteObject(ui->brush_bg);
                DeleteObject(ui->brush_panel);
            }
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

}  // namespace

int run_gui() {
    try {
        jarbis::ensure_data_dirs();
        jarbis::init_logging();
        jarbis::gui::register_hud_bg_class();
        JLOG_INFO("JArbis GUI старт v%s", jarbis::config().version.c_str());

        Gdiplus::GdiplusStartupInput gdi_input;
        ULONG_PTR gdi_token = 0;
        if (Gdiplus::GdiplusStartup(&gdi_token, &gdi_input, nullptr) != Gdiplus::Ok) {
            return 1;
        }

        INITCOMMONCONTROLSEX icc{sizeof(icc), ICC_STANDARD_CLASSES};
        InitCommonControlsEx(&icc);

        AppUi ui;
        g_ui = &ui;

        WNDCLASSW wc{};
        wc.lpfnWndProc = WndProc;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.lpszClassName = L"JArbisHudWindow";
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hbrBackground = nullptr;
        RegisterClassW(&wc);

        WNDCLASSW page_wc{};
        page_wc.lpfnWndProc = PageWndProc;
        page_wc.hInstance = wc.hInstance;
        page_wc.lpszClassName = PAGE_CLASS;
        page_wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        page_wc.hbrBackground = nullptr;
        RegisterClassW(&page_wc);

        WNDCLASSW scroll_wc{};
        scroll_wc.lpfnWndProc = SettingsScrollProc;
        scroll_wc.hInstance = wc.hInstance;
        scroll_wc.lpszClassName = SETTINGS_SCROLL_CLASS;
        scroll_wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        scroll_wc.hbrBackground = nullptr;
        RegisterClassW(&scroll_wc);

        HWND hwnd = CreateWindowExW(
            WS_CLIPCHILDREN, wc.lpszClassName,
            (std::wstring(L"JArbis — голосовой ассистент (v") + utf8_to_wide(jarbis::config().version) + L")")
                .c_str(),
            WS_OVERLAPPEDWINDOW, CW_USEDEFAULT,
            CW_USEDEFAULT, 1200, 800, nullptr, nullptr, wc.hInstance, &ui);
        if (!hwnd) {
            Gdiplus::GdiplusShutdown(gdi_token);
            return 1;
        }

        ShowWindow(hwnd, SW_SHOW);
        UpdateWindow(hwnd);

        MSG win_msg;
        while (GetMessageW(&win_msg, nullptr, 0, 0)) {
            if (win_msg.message == WM_KEYDOWN && win_msg.wParam == VK_RETURN &&
                GetFocus() == ui.cmd_edit) {
                SendMessageW(hwnd, WM_COMMAND, IDC_CMD_SEND, 0);
                continue;
            }
            TranslateMessage(&win_msg);
            DispatchMessageW(&win_msg);
        }

        Gdiplus::GdiplusShutdown(gdi_token);
        g_ui = nullptr;
        return static_cast<int>(win_msg.wParam);
    } catch (const std::exception& e) {
        MessageBoxW(nullptr, utf8_to_wide(e.what()).c_str(), L"JArbis — ошибка", MB_ICONERROR);
        return 1;
    }
}

}  // namespace jarbis::gui
