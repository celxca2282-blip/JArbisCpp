#pragma once

#include <windows.h>

namespace jarbis::gui {

// Рисует HUD-фон: сетка, опционально анимированный сканлайн
void paint_hud_background(HDC hdc, const RECT& rc, float phase, bool animated = true);

// Плитка метрики на dashboard
void paint_stat_tile(HDC hdc, const RECT& rc, const wchar_t* icon, const wchar_t* title,
                     const wchar_t* value, COLORREF accent);

// Рамка панели (орб, диалог)
void paint_panel_frame(HDC hdc, const RECT& rc, bool accent = false);

// Карточка режима FAST / QUALITY / HARD
void paint_mode_card(HDC hdc, const RECT& rc, const wchar_t* icon, const wchar_t* title,
                     const wchar_t* tagline, const wchar_t* hint, COLORREF accent, bool selected);

// Кнопка бокового меню
void paint_nav_item(HDC hdc, const RECT& rc, const wchar_t* label, bool selected);

// Пузырь реплики STT / ответ (как Python conversation_bubble)
void paint_conversation_bubble(HDC hdc, const RECT& rc, const wchar_t* body, bool is_user);

}  // namespace jarbis::gui
