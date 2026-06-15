#pragma once

#include <windows.h>

#include <string>

namespace jarbis::gui {

// Форма добавления ярлыка
struct AddAppForm {
    std::wstring display_name;
    std::wstring action_type = L"exe";  // exe | url | folder
    std::wstring target_path;
    std::wstring voice_triggers;
};

// Модальный диалог добавления ярлыка
bool show_add_app_dialog(HWND parent, AddAppForm& form);

// Диалог выбора .exe
bool browse_exe_file(HWND parent, std::wstring& path);

// Диалог выбора папки
bool browse_folder(HWND parent, std::wstring& path);

}  // namespace jarbis::gui
