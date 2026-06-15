#include "jarbis/gui/gui_tray_icon.hpp"

#include "jarbis/gui/theme.hpp"

#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>
#include <stdlib.h>

#pragma comment(lib, "gdiplus.lib")

namespace jarbis::gui {

namespace {

COLORREF parse_hex(const wchar_t* hex) {
    if (!hex || hex[0] != L'#') {
        return RGB(0, 212, 255);
    }
    const unsigned long v = wcstoul(hex + 1, nullptr, 16);
    return RGB((v >> 16) & 0xFF, (v >> 8) & 0xFF, v & 0xFF);
}

ULONG_PTR g_gdi_token = 0;
int g_gdi_refs = 0;

void ensure_gdiplus() {
    if (g_gdi_refs == 0) {
        Gdiplus::GdiplusStartupInput input;
        Gdiplus::GdiplusStartup(&g_gdi_token, &input, nullptr);
    }
    ++g_gdi_refs;
}

void release_gdiplus() {
    --g_gdi_refs;
    if (g_gdi_refs == 0 && g_gdi_token != 0) {
        Gdiplus::GdiplusShutdown(g_gdi_token);
        g_gdi_token = 0;
    }
}

}  // namespace

HICON create_tray_icon(bool listening) {
    try {
        ensure_gdiplus();
        constexpr int sz = 32;
        Gdiplus::Bitmap bmp(sz, sz, PixelFormat32bppARGB);
        Gdiplus::Graphics g(&bmp);
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        g.Clear(Gdiplus::Color(0, 0, 0, 0));

        const COLORREF accent = parse_hex(theme::COLOR_ACCENT);
        const COLORREF dim = parse_hex(theme::COLOR_ACCENT_DIM);
        const COLORREF core = listening ? accent : dim;

        Gdiplus::SolidBrush glow(Gdiplus::Color(listening ? 48 : 28, GetRValue(core), GetGValue(core),
                                                  GetBValue(core)));
        g.FillEllipse(&glow, 0, 0, sz, sz);

        Gdiplus::SolidBrush fill(Gdiplus::Color(255, GetRValue(core), GetGValue(core), GetBValue(core)));
        g.FillEllipse(&fill, 6, 6, sz - 12, sz - 12);

        if (listening) {
            Gdiplus::Pen ring(Gdiplus::Color(180, 255, 255, 255), 1.5f);
            g.DrawEllipse(&ring, 3, 3, sz - 6, sz - 6);
        }

        HICON icon = nullptr;
        if (bmp.GetHICON(&icon) != Gdiplus::Ok) {
            return LoadIconW(nullptr, IDI_APPLICATION);
        }
        return icon;
    } catch (...) {
        return LoadIconW(nullptr, IDI_APPLICATION);
    }
}

void destroy_tray_icon(HICON icon) {
    if (icon && icon != LoadIconW(nullptr, IDI_APPLICATION)) {
        DestroyIcon(icon);
    }
    release_gdiplus();
}

}  // namespace jarbis::gui
