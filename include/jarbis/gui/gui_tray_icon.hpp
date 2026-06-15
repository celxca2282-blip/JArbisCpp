#pragma once

#include <windows.h>

namespace jarbis::gui {

// Создаёт иконку трея (idle / активное прослушивание). Вызывающий код владеет HICON.
HICON create_tray_icon(bool listening);

// Освобождает иконку, созданную create_tray_icon
void destroy_tray_icon(HICON icon);

}  // namespace jarbis::gui
