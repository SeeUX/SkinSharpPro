#define NOMINMAX
#include "../SkinH.h"
#include <commctrl.h>
#include <commdlg.h>
#pragma comment(lib, "comdlg32.lib")
#include <cstdio>
#include <cstring>
#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(                                                                                                  \
    linker,                                                                                                       \
    "/manifestdependency:\"type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")
namespace {
HFONT font{}, headline{};
HWND bar{}, slider{}, check{}, readout{}, smooth{}, buffering{};
int skin = 101;
LOGFONTW customFont{};
COLORREF titleColor = CLR_INVALID;
void updateTitleColor(HWND w, int mode) {
    if (!skin)
        return;
    if (mode != SKINH_TITLE_CUSTOM || titleColor == CLR_INVALID)
        SkinH_SetForeColor(w, -1, -1, -1);
    else
        SkinH_SetForeColor(w, GetRValue(titleColor), GetGValue(titleColor), GetBValue(titleColor));
}
int selected = SKINH_TITLE_SYSTEM;
void selectTitle(HWND w, int mode) {
    if (SkinH_SetTitleFontW(nullptr, mode, mode == SKINH_TITLE_CUSTOM ? &customFont : nullptr) != 0)
        return;
    selected = mode;
    updateTitleColor(w, mode);
    CheckRadioButton(w, 110, 112, mode == SKINH_TITLE_SYSTEM ? 110 : mode == SKINH_TITLE_SKINSHARP ? 111 : 112);
}
void chooseTitle(HWND w) {
    LOGFONTW next = customFont;
    CHOOSEFONTW cf{sizeof(cf)};
    cf.hwndOwner = w;
    cf.lpLogFont = &next;
    cf.rgbColors = titleColor == CLR_INVALID ? RGB(255, 255, 255) : titleColor;
    cf.Flags = CF_SCREENFONTS | CF_INITTOLOGFONTSTRUCT | CF_EFFECTS | CF_NOVERTFONTS;
    // Let the system own the font picker and its child controls.
    SkinH_SetMode(FALSE);
    const BOOL chosen = ChooseFontW(&cf);
    SkinH_SetMode(TRUE);
    if (chosen) {
        customFont = next;
        titleColor = cf.rgbColors;
    }
    selectTitle(w, chosen ? SKINH_TITLE_CUSTOM : selected);
}
bool apply(int id) {
    if (!id) {
        SkinH_Detach();
        skin = 0;
        return true;
    }
    if (SkinH_AttachResEx(MAKEINTRESOURCEA(id), MAKEINTRESOURCEA(10), nullptr, 0, 0, 0))
        return false;
    skin = id;
    return true;
}
void message(HWND) {
    int pos = int(SendMessageW(slider, TBM_GETPOS, 0, 0));
    SendMessageW(bar, PBM_SETPOS, pos, 0);
    wchar_t value[64]{};
    swprintf_s(value, L"%d%%", pos);
    SetWindowTextW(readout, value);
    if (skin)
        SkinH_AdjustHSV(SendMessageW(check, BM_GETCHECK, 0, 0) == BST_CHECKED ? (pos - 50) * 3 : 0, 0, 0);
    // The engine only refreshes the whole theme when the hue actually changes.
}
LRESULT CALLBACK proc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_CREATE: {
            auto add = [&](LPCWSTR cls, LPCWSTR str, DWORD st, int x, int y, int cx, int cy, int id = 0) {
                HWND ctrl = CreateWindowW(cls, str, WS_CHILD | WS_VISIBLE | st, x, y, cx, cy, w,
                                          (HMENU)INT_PTR(id), GetModuleHandleW(nullptr), nullptr);
                SendMessageW(ctrl, WM_SETFONT, (WPARAM)font, FALSE);
                return ctrl;
            };
            auto title = add(L"STATIC", L"SkinSharpPro", 0, 26, 18, 310, 36);
            SendMessageW(title, WM_SETFONT, (WPARAM)headline, FALSE);
            add(L"BUTTON", L"重置", WS_TABSTOP, 384, 20, 104, 30, 107);
            add(L"STATIC", L"界面皮肤", 0, 26, 70, 150, 24);
            add(L"BUTTON", L"七彩条幅", WS_TABSTOP, 26, 98, 146, 40, 101);
            add(L"BUTTON", L"黑色", WS_TABSTOP, 184, 98, 146, 40, 102);
            add(L"BUTTON", L"系统默认", WS_TABSTOP, 342, 98, 146, 40, 103);
            add(L"STATIC", L"标题栏字体", 0, 26, 162, 150, 24);
            add(L"BUTTON", L"系统默认", WS_GROUP | WS_TABSTOP | BS_AUTORADIOBUTTON, 26, 192, 132, 28, 110);
            add(L"BUTTON", L"SkinSharp 粗体", BS_AUTORADIOBUTTON, 184, 192, 148, 28, 111);
            add(L"BUTTON", L"自定义字体…", BS_AUTORADIOBUTTON, 342, 192, 146, 28, 112);
            CheckRadioButton(w, 110, 112, 110);
            add(L"STATIC", L"渐变与色相", WS_GROUP, 26, 245, 180, 24);
            readout = add(L"STATIC", L"68%", SS_RIGHT, 406, 245, 82, 24);
            bar = add(PROGRESS_CLASSW, L"", PBS_SMOOTH, 26, 274, 462, 72, 104);
            slider = add(TRACKBAR_CLASSW, L"", TBS_NOTICKS | WS_TABSTOP, 22, 358, 470, 30, 105);
            SendMessageW(slider, TBM_SETPOS, TRUE, 68);
            SendMessageW(bar, PBM_SETPOS, 68, 0);
            smooth = add(L"BUTTON", L"平滑渐变", BS_AUTOCHECKBOX | WS_TABSTOP, 26, 399, 132, 26, 108);
            buffering = add(L"BUTTON", L"双缓冲", BS_AUTOCHECKBOX | WS_TABSTOP, 184, 399, 134, 26, 109);
            check = add(L"BUTTON", L"随滑块调色", BS_AUTOCHECKBOX | WS_TABSTOP, 342, 399, 144, 26, 106);
            SendMessageW(smooth, BM_SETCHECK, BST_CHECKED, 0);
            SendMessageW(buffering, BM_SETCHECK, BST_CHECKED, 0);
            return 0;
        }
        case WM_COMMAND:
            switch (LOWORD(wp)) {
                case 101:
                case 102:
                case 103:
                    if (!apply(LOWORD(wp) == 103 ? 0 : LOWORD(wp)))
                        MessageBeep(MB_ICONERROR);
                    updateTitleColor(w, selected);
                    message(w);
                    return 0;
                case 106:
                    message(w);
                    return 0;
                case 108:
                    SkinH_SetSmoothGradient(IsDlgButtonChecked(w, 108) == BST_CHECKED);
                    return 0;
                case 109:
                    SkinH_SetDoubleBuffer(IsDlgButtonChecked(w, 109) == BST_CHECKED);
                    return 0;
                case 110:
                case 111:
                    selectTitle(w, LOWORD(wp) == 110 ? SKINH_TITLE_SYSTEM : SKINH_TITLE_SKINSHARP);
                    return 0;
                case 112:
                    if (HIWORD(wp) == BN_CLICKED)
                        chooseTitle(w);
                    return 0;
                case 107:
                    selectTitle(w, SKINH_TITLE_SYSTEM);
                    SkinH_SetDoubleBuffer(TRUE);
                    SkinH_SetSmoothGradient(TRUE);
                    SendMessageW(smooth, BM_SETCHECK, BST_CHECKED, 0);
                    SendMessageW(buffering, BM_SETCHECK, BST_CHECKED, 0);
                    SendMessageW(check, BM_SETCHECK, 0, 0);
                    SendMessageW(slider, TBM_SETPOS, TRUE, 68);
                    apply(101);
                    message(w);
                    return 0;
            }
            break;
        case WM_HSCROLL:
            message(w);
            return 0;
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(w, msg, wp, lp);
}
// Render this program's own windows off-screen for reproducible visual checks.
bool snapshot(HWND w, LPCWSTR path) {
    RECT bounds{};
    GetWindowRect(w, &bounds);
    const int W = bounds.right - bounds.left, H = bounds.bottom - bounds.top;
    BITMAPINFO bi{};
    bi.bmiHeader = {40, W, H, 1, 32, BI_RGB};
    void* bits = nullptr;
    HDC dc = CreateCompatibleDC(nullptr);
    HBITMAP bitmap = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    HGDIOBJ old = SelectObject(dc, bitmap);
    SendMessageW(w, WM_PRINT, (WPARAM)dc, PRF_NONCLIENT | PRF_ERASEBKGND | PRF_CLIENT | PRF_CHILDREN);
    GdiFlush();
    FILE* fp = nullptr;
    _wfopen_s(&fp, path, L"wb");
    if (fp) {
        BITMAPFILEHEADER file{0x4d42, DWORD(54 + 4 * W * H), 0, 0, 54};
        fwrite(&file, sizeof file, 1, fp);
        fwrite(&bi.bmiHeader, 40, 1, fp);
        fwrite(bits, 4, W * H, fp);
        fclose(fp);
    }
    SelectObject(dc, old);
    DeleteObject(bitmap);
    DeleteDC(dc);
    return fp != nullptr;
}
} // namespace
int APIENTRY wWinMain(HINSTANCE app, HINSTANCE, LPWSTR cmd, int show) {
    INITCOMMONCONTROLSEX ic{sizeof(ic), ICC_WIN95_CLASSES};
    InitCommonControlsEx(&ic);
    font = CreateFontW(-15, 0, 0, 0, 400, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0,
                       L"Microsoft YaHei UI");
    headline = CreateFontW(-24, 0, 0, 0, 600, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    WNDCLASSW c{};
    c.lpszClassName = L"SkinSharpPro.Demo";
    c.lpfnWndProc = proc;
    c.hInstance = app;
    c.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
    c.hbrBackground = GetSysColorBrush(COLOR_BTNFACE);
    c.hIcon = LoadIconW(nullptr, MAKEINTRESOURCEW(32512));
    if (!RegisterClassW(&c))
        return 2;
    SkinH_Init(app);
    SkinH_SetSmoothGradient(TRUE);
    customFont.lfHeight = -15;
    customFont.lfWeight = FW_NORMAL;
    customFont.lfItalic = TRUE;
    customFont.lfCharSet = DEFAULT_CHARSET;
    wcscpy_s(customFont.lfFaceName, L"Microsoft YaHei UI");
    if (!apply(101))
        return 3;
    HWND w = CreateWindowW(c.lpszClassName, L"SkinSharpPro  ·  Win32 控件预览",
                           WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_CLIPCHILDREN, CW_USEDEFAULT,
                           CW_USEDEFAULT, 530, 486, nullptr, nullptr, app, nullptr);
    if (!w)
        return 4;
    if (!wcscmp(cmd, L"--snapshot")) {
        SendMessageW(w, WM_NCACTIVATE, TRUE, 0);
        if (IsDlgButtonChecked(w, 110) != BST_CHECKED || !snapshot(w, L"obj/banner.bmp") || !apply(102) ||
            !snapshot(w, L"obj/black.bmp"))
            return 5;
        SendMessageW(w, WM_COMMAND, MAKEWPARAM(111, BN_CLICKED), (LPARAM)GetDlgItem(w, 111));
        if (IsDlgButtonChecked(w, 111) != BST_CHECKED || !snapshot(w, L"obj/bold.bmp"))
            return 5;
        SkinH_SetSmoothGradient(FALSE);
        SendMessageW(smooth, BM_SETCHECK, BST_UNCHECKED, 0);
        selectTitle(w, SKINH_TITLE_SYSTEM);
        if (!snapshot(w, L"obj/system.bmp"))
            return 5;
        SkinH_SetSmoothGradient(TRUE);
        SendMessageW(smooth, BM_SETCHECK, BST_CHECKED, 0);
        selectTitle(w, SKINH_TITLE_CUSTOM);
        if (!snapshot(w, L"obj/custom.bmp"))
            return 5;
        SendMessageW(w, WM_COMMAND, MAKEWPARAM(107, BN_CLICKED), (LPARAM)GetDlgItem(w, 107));
        if (selected != SKINH_TITLE_SYSTEM || IsDlgButtonChecked(w, 110) != BST_CHECKED ||
            !snapshot(w, L"obj/reset.bmp"))
            return 5;
        DestroyWindow(w);
    } else {
        ShowWindow(w, show);
        UpdateWindow(w);
        MSG msg{};
        while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
            if (!IsDialogMessageW(w, &msg)) {
                TranslateMessage(&msg);
                DispatchMessageW(&msg);
            }
        }
    }
    SkinH_Free();
    DeleteObject(font);
    DeleteObject(headline);
    return 0;
}
