#include "jarbis/gui/hud_paint.hpp"
#include "jarbis/gui/theme.hpp"

#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>

#include <cmath>

#pragma comment(lib, "gdiplus.lib")

namespace jarbis::gui {

namespace {

COLORREF parse_hex(const wchar_t* hex) {
    if (!hex || hex[0] != L'#') {
        return RGB(16, 24, 34);
    }
    const unsigned long v = wcstoul(hex + 1, nullptr, 16);
    return RGB((v >> 16) & 0xFF, (v >> 8) & 0xFF, v & 0xFF);
}

Gdiplus::Color gdi_color(COLORREF c, BYTE alpha = 255) {
    return Gdiplus::Color(alpha, GetRValue(c), GetGValue(c), GetBValue(c));
}

void fill_round_rect(Gdiplus::Graphics& g, const Gdiplus::Rect& r, COLORREF fill, COLORREF border,
                     int radius = 8) {
    (void)radius;
    Gdiplus::SolidBrush brush(gdi_color(fill));
    g.FillRectangle(&brush, r);
    Gdiplus::Pen pen(gdi_color(border), 1.0f);
    g.DrawRectangle(&pen, r.X, r.Y, r.Width - 1, r.Height - 1);
}

}  // namespace

void paint_hud_background(HDC hdc, const RECT& rc, float phase, bool animated) {
    const int w = rc.right - rc.left;
    const int h = rc.bottom - rc.top;
    if (w <= 0 || h <= 0) {
        return;
    }

    Gdiplus::Graphics g(hdc);
    g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);

    const COLORREF bg = parse_hex(theme::COLOR_BG);
    Gdiplus::SolidBrush bg_brush(gdi_color(bg));
    g.FillRectangle(&bg_brush, 0, 0, w, h);

    if (!animated) {
        // Статичная сетка без сканлайна — для страниц с контролами (логи, настройки)
        const COLORREF grid = RGB(20, 32, 48);
        Gdiplus::Pen grid_pen(gdi_color(grid), 1.0f);
        constexpr int grid_step = 48;
        for (int x = 0; x <= w; x += grid_step) {
            g.DrawLine(&grid_pen, x, 0, x, h);
        }
        for (int y = 0; y <= h; y += grid_step) {
            g.DrawLine(&grid_pen, 0, y, w, y);
        }
        return;
    }

    // Vignette
    for (int i = 8; i > 0; --i) {
        const float t = static_cast<float>(i) / 8.f;
        const int gray = static_cast<int>(5 + t * 8);
        const COLORREF c = RGB(gray, gray + 2, gray + 4);
        const int side = w < h ? w : h;
        const int pad = static_cast<int>((1.f - t) * side * 0.12f);
        Gdiplus::Pen pen(gdi_color(c), 1.0f);
        g.DrawRectangle(&pen, pad, pad, w - pad * 2, h - pad * 2);
    }

    // Сетка
    const COLORREF grid = RGB(20, 32, 48);
    Gdiplus::Pen grid_pen(gdi_color(grid), 1.0f);
    constexpr int grid_step = 48;
    for (int x = 0; x <= w; x += grid_step) {
        g.DrawLine(&grid_pen, x, 0, x, h);
    }
    for (int y = 0; y <= h; y += grid_step) {
        g.DrawLine(&grid_pen, 0, y, w, y);
    }

    // Сканлайн
    const float scan_t = 0.5f + 0.5f * std::sin(phase);
    const int scan_y = static_cast<int>(scan_t * h);
    const COLORREF accent = parse_hex(theme::COLOR_ACCENT);
    Gdiplus::Pen scan1(gdi_color(accent, 24), 2.0f);
    Gdiplus::Pen scan2(gdi_color(accent, 10), 1.0f);
    g.DrawLine(&scan1, 0, scan_y, w, scan_y);
    g.DrawLine(&scan2, 0, scan_y + 1, w, scan_y + 1);

    // Подсветка зоны sidebar
    const COLORREF sidebar_tint = parse_hex(theme::COLOR_ACCENT);
    Gdiplus::SolidBrush side(gdi_color(sidebar_tint, 8));
    g.FillRectangle(&side, 0, 0, theme::SIDEBAR_WIDTH, h);

    // Угловые маркеры
    const COLORREF corner = parse_hex(L"#0a3048");
    Gdiplus::Pen corner_pen(gdi_color(corner), 2.0f);
    constexpr int corner_len = 28;
    const int marks[][4] = {{12, 12, 1, 1}, {w - 12, 12, -1, 1}, {12, h - 12, 1, -1}, {w - 12, h - 12, -1, -1}};
    for (const auto& m : marks) {
        g.DrawLine(&corner_pen, m[0], m[1], m[0] + m[2] * corner_len, m[1]);
        g.DrawLine(&corner_pen, m[0], m[1], m[0], m[1] + m[3] * corner_len);
    }
}

void paint_stat_tile(HDC hdc, const RECT& rc, const wchar_t* icon, const wchar_t* title,
                     const wchar_t* value, COLORREF accent) {
    Gdiplus::Graphics g(hdc);
    g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    g.SetTextRenderingHint(Gdiplus::TextRenderingHintClearTypeGridFit);

    const Gdiplus::Rect box(rc.left, rc.top, rc.right - rc.left, rc.bottom - rc.top);
    fill_round_rect(g, box, parse_hex(theme::COLOR_PANEL), parse_hex(theme::COLOR_BORDER));

    Gdiplus::FontFamily ff(L"Segoe UI");
    Gdiplus::Font font_icon(&ff, 14, Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font font_cap(&ff, 10, Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font font_val(&ff, 16, Gdiplus::FontStyleBold, Gdiplus::UnitPixel);

    Gdiplus::SolidBrush br_icon(gdi_color(accent));
    Gdiplus::SolidBrush br_dim(gdi_color(parse_hex(theme::COLOR_TEXT_DIM)));
    Gdiplus::SolidBrush br_val(gdi_color(accent == 0 ? parse_hex(theme::COLOR_TEXT) : accent));

    Gdiplus::RectF layout(static_cast<Gdiplus::REAL>(rc.left + 12), static_cast<Gdiplus::REAL>(rc.top + 10),
                          static_cast<Gdiplus::REAL>(box.Width - 24), 20);
    g.DrawString(icon, -1, &font_icon, layout, nullptr, &br_icon);
    layout.X += 22;
    g.DrawString(title, -1, &font_cap, layout, nullptr, &br_dim);

    layout = Gdiplus::RectF(static_cast<Gdiplus::REAL>(rc.left + 12),
                             static_cast<Gdiplus::REAL>(rc.bottom - 30),
                             static_cast<Gdiplus::REAL>(box.Width - 24), 24);
    g.DrawString(value, -1, &font_val, layout, nullptr, &br_val);
}

void paint_panel_frame(HDC hdc, const RECT& rc, bool accent) {
    Gdiplus::Graphics g(hdc);
    g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    const Gdiplus::Rect box(rc.left, rc.top, rc.right - rc.left, rc.bottom - rc.top);
    const COLORREF border = accent ? parse_hex(theme::COLOR_ACCENT) : parse_hex(theme::COLOR_BORDER);
    const COLORREF fill = parse_hex(theme::COLOR_PANEL);
    fill_round_rect(g, box, fill, border, accent ? 10 : 8);
}

void paint_mode_card(HDC hdc, const RECT& rc, const wchar_t* icon, const wchar_t* title,
                     const wchar_t* tagline, const wchar_t* hint, COLORREF accent, bool selected) {
    Gdiplus::Graphics g(hdc);
    g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    g.SetTextRenderingHint(Gdiplus::TextRenderingHintClearTypeGridFit);

    const Gdiplus::Rect box(rc.left, rc.top, rc.right - rc.left, rc.bottom - rc.top);
    COLORREF fill = parse_hex(L"#101822");
    COLORREF border = parse_hex(theme::COLOR_BORDER);
    if (selected) {
        fill = RGB((GetRValue(accent) + GetRValue(fill)) / 2, (GetGValue(accent) + GetGValue(fill)) / 2,
                   (GetBValue(accent) + GetBValue(fill)) / 2);
        border = accent;
    }
    fill_round_rect(g, box, fill, border, 10);

    Gdiplus::FontFamily ff(L"Segoe UI");
    Gdiplus::Font font_icon(&ff, 20, Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font font_cap(&ff, 9, Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
    Gdiplus::Font font_tag(&ff, 12, Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
    Gdiplus::Font font_hint(&ff, 10, Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);

    Gdiplus::SolidBrush br_icon(gdi_color(accent));
    Gdiplus::SolidBrush br_dim(gdi_color(parse_hex(theme::COLOR_TEXT_DIM)));
    Gdiplus::SolidBrush br_text(gdi_color(parse_hex(theme::COLOR_TEXT)));
    Gdiplus::SolidBrush br_sec(gdi_color(parse_hex(theme::COLOR_TEXT_SEC)));

    Gdiplus::RectF r(static_cast<Gdiplus::REAL>(rc.left + 12), static_cast<Gdiplus::REAL>(rc.top + 10), 200, 24);
    g.DrawString(icon, -1, &font_icon, r, nullptr, &br_icon);
    r.X = static_cast<Gdiplus::REAL>(rc.right - 90);
    r.Width = 80;
    g.DrawString(title, -1, &font_cap, r, nullptr, &br_dim);

    r = Gdiplus::RectF(static_cast<Gdiplus::REAL>(rc.left + 12), static_cast<Gdiplus::REAL>(rc.top + 38), 200, 20);
    g.DrawString(tagline, -1, &font_tag, r, nullptr, &br_text);

    r.Y += 22;
    r.Height = 40;
    g.DrawString(hint, -1, &font_hint, r, nullptr, &br_sec);

    if (selected) {
        Gdiplus::SolidBrush dot(gdi_color(accent));
        g.FillEllipse(&dot, rc.left + 12, rc.bottom - 18, 8, 8);
    }
}

void paint_nav_item(HDC hdc, const RECT& rc, const wchar_t* label, bool selected) {
    Gdiplus::Graphics g(hdc);
    g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    g.SetTextRenderingHint(Gdiplus::TextRenderingHintClearTypeGridFit);

    const Gdiplus::Rect box(rc.left, rc.top, rc.right - rc.left, rc.bottom - rc.top);
    const COLORREF fill =
        selected ? parse_hex(theme::COLOR_NAV_ACTIVE) : parse_hex(theme::COLOR_BG);
    const COLORREF border = selected ? parse_hex(theme::COLOR_ACCENT) : parse_hex(theme::COLOR_BORDER);
    fill_round_rect(g, box, fill, border, 8);

    if (selected) {
        Gdiplus::SolidBrush bar(gdi_color(parse_hex(theme::COLOR_ACCENT)));
        g.FillRectangle(&bar, rc.left, rc.top + 4, 3, box.Height - 8);
    }

    Gdiplus::FontFamily ff(L"Segoe UI");
    Gdiplus::Font font(&ff, 13, selected ? Gdiplus::FontStyleBold : Gdiplus::FontStyleRegular,
                       Gdiplus::UnitPixel);
    const COLORREF text_c = selected ? parse_hex(theme::COLOR_TEXT) : parse_hex(theme::COLOR_TEXT_SEC);
    Gdiplus::SolidBrush br(gdi_color(text_c));
    Gdiplus::RectF r(static_cast<Gdiplus::REAL>(rc.left + 14), static_cast<Gdiplus::REAL>(rc.top + 8),
                     static_cast<Gdiplus::REAL>(box.Width - 20), 20);
    g.DrawString(label, -1, &font, r, nullptr, &br);
}

void paint_conversation_bubble(HDC hdc, const RECT& rc, const wchar_t* body, bool is_user) {
    Gdiplus::Graphics g(hdc);
    g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    g.SetTextRenderingHint(Gdiplus::TextRenderingHintClearTypeGridFit);

    const int w = rc.right - rc.left;
    const int h = rc.bottom - rc.top;
    if (w <= 0 || h <= 0) {
        return;
    }

    const COLORREF accent_c =
        is_user ? parse_hex(theme::COLOR_TEXT_DIM) : parse_hex(theme::COLOR_ACCENT);
    const COLORREF bg_c = is_user ? parse_hex(theme::COLOR_BG_ELEVATED) : parse_hex(theme::COLOR_PANEL_GLASS);
    const COLORREF border_c = is_user ? parse_hex(theme::COLOR_BORDER) : parse_hex(theme::COLOR_ACCENT_DIM);
    const COLORREF text_c = is_user ? parse_hex(theme::COLOR_TEXT_SEC) : parse_hex(theme::COLOR_TEXT);

    Gdiplus::FontFamily ff(L"Segoe UI");
    Gdiplus::Font font_cap(&ff, 10, Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font font_body(&ff, 13, Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);

    Gdiplus::SolidBrush br_accent(gdi_color(accent_c));
    Gdiplus::RectF header(static_cast<Gdiplus::REAL>(rc.left), static_cast<Gdiplus::REAL>(rc.top),
                          static_cast<Gdiplus::REAL>(w), 14);
    const wchar_t* role_text = is_user ? L"ВЫ" : L"ДЖАРВИС";
    g.DrawString(role_text, -1, &font_cap, header, nullptr, &br_accent);

    const int body_y = rc.top + 18;
    const Gdiplus::Rect body_box(rc.left, body_y, w, h - 18);
    fill_round_rect(g, body_box, bg_c, border_c, 8);

    Gdiplus::SolidBrush br_text(gdi_color(text_c));
    Gdiplus::StringFormat fmt;
    fmt.SetAlignment(Gdiplus::StringAlignmentNear);
    fmt.SetLineAlignment(Gdiplus::StringAlignmentNear);
    Gdiplus::RectF text_r(static_cast<Gdiplus::REAL>(rc.left + 12), static_cast<Gdiplus::REAL>(body_y + 8),
                          static_cast<Gdiplus::REAL>(w - 24), static_cast<Gdiplus::REAL>(h - 30));
    const wchar_t* show = (body && body[0]) ? body : L"—";
    g.DrawString(show, -1, &font_body, text_r, &fmt, &br_text);
}

}  // namespace jarbis::gui
