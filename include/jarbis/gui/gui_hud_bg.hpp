#pragma once

#include <windows.h>

namespace jarbis::gui {

// Регистрирует класс окна фона HUD (вызвать один раз при старте GUI)
bool register_hud_bg_class();

// Полноэкранный фон страницы; animated=true только для «Обзор»
HWND create_hud_background(HWND parent, bool animated);

void set_hud_background_animated(HWND hwnd, bool animated);
void set_hud_background_phase(HWND hwnd, float phase);

// Отправить фон на задний план под контролами
void send_hud_background_to_back(HWND hwnd);

}  // namespace jarbis::gui
