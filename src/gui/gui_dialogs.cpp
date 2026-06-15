#include "jarbis/gui/gui_dialogs.hpp"

#include <commdlg.h>
#include <shlobj.h>

#include <vector>

#pragma comment(lib, "comdlg32.lib")
#pragma comment(lib, "shell32.lib")

namespace jarbis::gui {

namespace {

enum { IDC_DA_NAME = 7001, IDC_DA_TYPE = 7002, IDC_DA_PATH = 7003, IDC_DA_TRIG = 7004, IDC_DA_BROWSE = 7005, IDC_DA_OK = 7006, IDC_DA_CANCEL = 7007 };

struct DialogCtx {
    AddAppForm* form = nullptr;
    HWND edits[4]{};
    bool accepted = false;
};

std::wstring get_wnd_text(HWND hwnd) {
    const int len = GetWindowTextLengthW(hwnd);
    std::wstring buf(len + 1, L'\0');
    GetWindowTextW(hwnd, buf.data(), len + 1);
    buf.resize(len);
    return buf;
}

void set_wnd_text(HWND hwnd, const std::wstring& text) {
    SetWindowTextW(hwnd, text.c_str());
}

LRESULT CALLBACK AddAppDlgProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    auto* ctx = reinterpret_cast<DialogCtx*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));

    switch (msg) {
        case WM_CREATE: {
            auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
            ctx = static_cast<DialogCtx*>(cs->lpCreateParams);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(ctx));
            HFONT font = CreateFontW(-14, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                                     CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
            auto mk = [&](const wchar_t* cls, const wchar_t* text, int id, int x, int y, int w, int height,
                          DWORD style = 0) {
                HWND ctrl = CreateWindowExW(0, cls, text, WS_CHILD | WS_VISIBLE | style, x, y, w, height, hwnd,
                                           reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), nullptr, nullptr);
                SendMessageW(ctrl, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
                return ctrl;
            };
            mk(L"STATIC", L"Название:", 0, 12, 12, 90, 22);
            ctx->edits[0] = mk(L"EDIT", L"", IDC_DA_NAME, 110, 10, 260, 24, ES_AUTOHSCROLL);
            mk(L"STATIC", L"Тип:", 0, 12, 44, 90, 22);
            ctx->edits[1] = mk(L"COMBOBOX", L"", IDC_DA_TYPE, 110, 42, 120, 120, CBS_DROPDOWNLIST);
            SendMessageW(ctx->edits[1], CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"exe"));
            SendMessageW(ctx->edits[1], CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"url"));
            SendMessageW(ctx->edits[1], CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"folder"));
            SendMessageW(ctx->edits[1], CB_SETCURSEL, 0, 0);
            mk(L"STATIC", L"Путь/URL:", 0, 12, 76, 90, 22);
            ctx->edits[2] = mk(L"EDIT", L"", IDC_DA_PATH, 110, 74, 220, 24, ES_AUTOHSCROLL);
            mk(L"BUTTON", L"…", IDC_DA_BROWSE, 336, 74, 34, 24);
            mk(L"STATIC", L"Триггеры:", 0, 12, 108, 90, 22);
            ctx->edits[3] = mk(L"EDIT", L"", IDC_DA_TRIG, 110, 106, 260, 24, ES_AUTOHSCROLL);
            mk(L"STATIC", L"(через запятую)", 0, 110, 132, 200, 18);
            mk(L"BUTTON", L"OK", IDC_DA_OK, 110, 160, 90, 30, BS_DEFPUSHBUTTON);
            mk(L"BUTTON", L"Отмена", IDC_DA_CANCEL, 210, 160, 90, 30);
            set_wnd_text(ctx->edits[0], ctx->form->display_name);
            set_wnd_text(ctx->edits[2], ctx->form->target_path);
            set_wnd_text(ctx->edits[3], ctx->form->voice_triggers);
            return 0;
        }
        case WM_COMMAND: {
            if (!ctx) {
                break;
            }
            const int id = LOWORD(wParam);
            if (id == IDC_DA_CANCEL) {
                DestroyWindow(hwnd);
                return 0;
            }
            if (id == IDC_DA_BROWSE) {
                std::wstring path = get_wnd_text(ctx->edits[2]);
                const int type_sel = static_cast<int>(SendMessageW(ctx->edits[1], CB_GETCURSEL, 0, 0));
                if (type_sel == 2) {
                    if (browse_folder(hwnd, path)) {
                        set_wnd_text(ctx->edits[2], path);
                    }
                } else if (type_sel == 0) {
                    if (browse_exe_file(hwnd, path)) {
                        set_wnd_text(ctx->edits[2], path);
                    }
                }
                return 0;
            }
            if (id == IDC_DA_OK) {
                ctx->form->display_name = get_wnd_text(ctx->edits[0]);
                ctx->form->target_path = get_wnd_text(ctx->edits[2]);
                ctx->form->voice_triggers = get_wnd_text(ctx->edits[3]);
                const int type_sel = static_cast<int>(SendMessageW(ctx->edits[1], CB_GETCURSEL, 0, 0));
                ctx->form->action_type = (type_sel == 1) ? L"url" : (type_sel == 2) ? L"folder" : L"exe";
                ctx->accepted = true;
                DestroyWindow(hwnd);
                return 0;
            }
            break;
        }
        case WM_CLOSE:
            DestroyWindow(hwnd);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

}  // namespace

bool browse_exe_file(HWND parent, std::wstring& path) {
    wchar_t buf[MAX_PATH]{};
    if (!path.empty()) {
        wcsncpy_s(buf, path.c_str(), _TRUNCATE);
    }
    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = parent;
    ofn.lpstrFilter = L"Программы (*.exe)\0*.exe\0";
    ofn.lpstrFile = buf;
    ofn.nMaxFile = MAX_PATH;
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;
    if (!GetOpenFileNameW(&ofn)) {
        return false;
    }
    path = buf;
    return true;
}

bool browse_folder(HWND parent, std::wstring& path) {
    BROWSEINFOW bi{};
    bi.hwndOwner = parent;
    bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
    PIDLIST_ABSOLUTE pidl = SHBrowseForFolderW(&bi);
    if (!pidl) {
        return false;
    }
    wchar_t buf[MAX_PATH]{};
    if (!SHGetPathFromIDListW(pidl, buf)) {
        CoTaskMemFree(pidl);
        return false;
    }
    CoTaskMemFree(pidl);
    path = buf;
    return true;
}

bool show_add_app_dialog(HWND parent, AddAppForm& form) {
    static bool registered = false;
    if (!registered) {
        WNDCLASSW wc{};
        wc.lpfnWndProc = AddAppDlgProc;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.lpszClassName = L"JArbisAddAppDlg";
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        RegisterClassW(&wc);
        registered = true;
    }

    DialogCtx ctx;
    ctx.form = &form;

    RECT prc{};
    GetWindowRect(parent, &prc);
    const int w = 400;
    const int h = 220;
    const int x = prc.left + (prc.right - prc.left - w) / 2;
    const int y = prc.top + (prc.bottom - prc.top - h) / 2;

    HWND dlg = CreateWindowExW(WS_EX_DLGMODALFRAME, L"JArbisAddAppDlg", L"Добавить ярлык", WS_POPUP | WS_CAPTION | WS_SYSMENU,
                               x, y, w, h, parent, nullptr, GetModuleHandleW(nullptr), &ctx);
    if (!dlg) {
        return false;
    }
    ShowWindow(dlg, SW_SHOW);
    EnableWindow(parent, FALSE);

    MSG msg;
    while (IsWindow(dlg) && GetMessageW(&msg, nullptr, 0, 0)) {
        if (!IsDialogMessageW(dlg, &msg)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }

    EnableWindow(parent, TRUE);
    SetForegroundWindow(parent);
    return ctx.accepted;
}

}  // namespace jarbis::gui
