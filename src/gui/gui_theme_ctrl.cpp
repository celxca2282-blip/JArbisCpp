#include "jarbis/gui/gui_theme_ctrl.hpp"

#include "jarbis/gui/theme.hpp"

#include <windows.h>
#include <commctrl.h>
#include <stdlib.h>

namespace jarbis::gui {

namespace {

COLORREF parse_hex(const wchar_t* hex) {
    if (!hex || hex[0] != L'#') {
        return RGB(16, 24, 34);
    }
    const unsigned long v = wcstoul(hex + 1, nullptr, 16);
    return RGB((v >> 16) & 0xFF, (v >> 8) & 0xFF, v & 0xFF);
}

void strip_client_edge(HWND hwnd) {
    const LONG_PTR ex = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
    if (ex & WS_EX_CLIENTEDGE) {
        SetWindowLongPtrW(hwnd, GWL_EXSTYLE, ex & ~WS_EX_CLIENTEDGE);
        SetWindowPos(hwnd, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_FRAMECHANGED);
    }
}

}  // namespace

void style_dark_edit(HWND hwnd) {
    if (!hwnd) {
        return;
    }
    strip_client_edge(hwnd);
    const COLORREF panel = parse_hex(theme::COLOR_PANEL);
    const COLORREF border = parse_hex(theme::COLOR_BORDER);
    SendMessageW(hwnd, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN, MAKELPARAM(4, 4));
    // Цвет рамки через WM_CTLCOLOREDIT на родителе; убираем белую рамку Win32
    (void)panel;
    (void)border;
}

void style_dark_listbox(HWND hwnd) {
    if (!hwnd) {
        return;
    }
    strip_client_edge(hwnd);
}

void style_dark_combobox(HWND hwnd) {
    if (!hwnd) {
        return;
    }
    strip_client_edge(hwnd);
}

}  // namespace jarbis::gui
