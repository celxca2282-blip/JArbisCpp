#include "jarbis/gui/gui_hud_bg.hpp"

#include "jarbis/gui/hud_paint.hpp"

namespace jarbis::gui {

namespace {

constexpr wchar_t HUD_BG_CLASS[] = L"JArbisHudBg";

struct HudBgState {
    bool animated = false;
    float phase = 0.f;
};

LRESULT CALLBACK HudBgWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    auto* st = reinterpret_cast<HudBgState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    switch (msg) {
        case WM_NCCREATE: {
            auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
            st = new HudBgState();
            st->animated = cs->lpCreateParams != nullptr;
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(st));
            return TRUE;
        }
        case WM_DESTROY:
            delete st;
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
            return 0;
        case WM_ERASEBKGND: {
            if (!st) {
                break;
            }
            RECT rc;
            GetClientRect(hwnd, &rc);
            paint_hud_background(reinterpret_cast<HDC>(wParam), rc, st->phase, st->animated);
            return 1;
        }
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

}  // namespace

bool register_hud_bg_class() {
    static bool registered = false;
    if (registered) {
        return true;
    }
    WNDCLASSW wc{};
    wc.lpfnWndProc = HudBgWndProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = HUD_BG_CLASS;
    wc.hbrBackground = nullptr;
    registered = RegisterClassW(&wc) != 0 || GetLastError() == ERROR_CLASS_ALREADY_EXISTS;
    return registered;
}

HWND create_hud_background(HWND parent, bool animated) {
    register_hud_bg_class();
    return CreateWindowExW(
        0, HUD_BG_CLASS, L"", WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS, 0, 0, 100, 100, parent,
        nullptr, GetModuleHandleW(nullptr), reinterpret_cast<LPVOID>(animated ? 1 : 0));
}

void set_hud_background_animated(HWND hwnd, bool animated) {
    auto* st = reinterpret_cast<HudBgState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (st) {
        st->animated = animated;
        InvalidateRect(hwnd, nullptr, FALSE);
    }
}

void set_hud_background_phase(HWND hwnd, float phase) {
    auto* st = reinterpret_cast<HudBgState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (st) {
        st->phase = phase;
    }
}

void send_hud_background_to_back(HWND hwnd) {
    if (hwnd) {
        SetWindowPos(hwnd, HWND_BOTTOM, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    }
}

}  // namespace jarbis::gui
