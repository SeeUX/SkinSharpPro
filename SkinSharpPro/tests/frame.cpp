#define NOMINMAX
#include "../SkinH.h"
#include <cstdio>
#include <commctrl.h>
#include <dwmapi.h>
#include <vector>
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "dwmapi.lib")

LRESULT CALLBACK windowProc(HWND w, UINT m, WPARAM a, LPARAM b) {
    if (m == WM_ERASEBKGND) {
        RECT r{};
        GetClientRect(w, &r);
        SetDCBrushColor((HDC)a, RGB(218, 234, 205));
        FillRect((HDC)a, &r, (HBRUSH)GetStockObject(DC_BRUSH));
        return 1;
    }
    return DefWindowProcW(w, m, a, b);
}
void pump() {
    MSG m{};
    for (int i = 0; i < 3; i++) {
        while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) {
            TranslateMessage(&m);
            DispatchMessageW(&m);
        }
        DwmFlush();
    }
}
int wmain(int argc, wchar_t** argv) {
    if (argc < 3 || argc > 5)
        return 1;
    const bool fixed = argc >= 4 && !wcscmp(argv[3], L"fixed");
    const bool menu = argc >= 4 && !wcscmp(argv[3], L"menu");
    HMODULE lib = LoadLibraryW(argv[1]);
    if (!lib)
        return 2;
    auto attach = reinterpret_cast<decltype(&SkinH_AttachEx)>(GetProcAddress(lib, "SkinH_AttachEx"));
    auto detach = reinterpret_cast<decltype(&SkinH_Detach)>(GetProcAddress(lib, "SkinH_Detach"));
    if (!attach || !detach)
        return 3;
    // The reference DLL always uses the opt-in SkinSharp bold face.
    if (!wcscmp(argv[argc - 1], L"--bold")) {
        auto setTitle = reinterpret_cast<decltype(&SkinH_SetTitleFontW)>(GetProcAddress(lib, "SkinH_SetTitleFontW"));
        if (!setTitle || setTitle(nullptr, SKINH_TITLE_SKINSHARP, nullptr) != SRET_OK)
            return 10;
    }
    WNDCLASSW c{};
    c.lpfnWndProc = windowProc;
    c.lpszClassName = L"FrameComparison";
    c.hInstance = GetModuleHandleW(nullptr);
    c.hIcon = LoadIconW(nullptr, MAKEINTRESOURCEW(32512));
    if (!RegisterClassW(&c))
        return 4;
    const DWORD st = fixed ? (WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_CLIPCHILDREN) : WS_OVERLAPPEDWINDOW;
    HMENU bar = menu ? CreateMenu() : nullptr;
    if (bar) {
        AppendMenuW(bar, MF_STRING, 100, L"&File");
        AppendMenuW(bar, MF_STRING, 101, L"&Edit");
        AppendMenuW(bar, MF_STRING, 102, L"&Help");
    }
    HWND w =
        CreateWindowW(c.lpszClassName, L"SkinSharpPro", st, 80, 100, 504, 180, nullptr, bar, c.hInstance, nullptr);
    if (!w)
        return 5;
    RECT client{};
    GetClientRect(w, &client);
    HRGN originalRegion = CreateRectRgn(0, 0, 0, 0);
    printf("before client %ld x %ld region=%d\n", client.right, client.bottom, GetWindowRgn(w, originalRegion));
    DeleteObject(originalRegion);
    if (attach("examples\\skins\\banner.she", nullptr))
        return 6;
    ShowWindow(w, SW_SHOWNOACTIVATE);
    for (int k = 0; k < 6; k++) {
        if (k == 1 || k == 3) {
            SendMessageW(w, WM_NCACTIVATE, FALSE, 0);
            SetWindowTextW(w, L"SkinSharpPro / new title");
            SendMessageW(w, WM_NCACTIVATE, TRUE, 0);
        }
        if (k == 2) {
            if (attach("examples\\skins\\black.she", nullptr))
                return 7;
            GetClientRect(w, &client);
            printf("switch client %ld x %ld\n", client.right, client.bottom);
            SetWindowPos(w, nullptr, 0, 0, 504, 180, SWP_NOMOVE | SWP_NOACTIVATE | SWP_NOZORDER);
        }
        if (k == 4) {
            SendMessageW(w, WM_ACTIVATE, WA_INACTIVE, 0);
            SendMessageW(w, WM_NCACTIVATE, FALSE, 0);
        }
        if (k == 5) {
            SendMessageW(w, WM_ACTIVATE, WA_ACTIVE, 0);
            SendMessageW(w, WM_SETICON, ICON_SMALL, (LPARAM)c.hIcon);
            SendMessageW(w, WM_NCACTIVATE, TRUE, 0);
            SetWindowTextW(w, L"SkinSharpPro");
        }
        if (k == 0 || k == 2)
            RedrawWindow(w, nullptr, nullptr, RDW_FRAME | RDW_ERASE | RDW_INVALIDATE | RDW_UPDATENOW);
        pump();
        RECT rc{};
        GetWindowRect(w, &rc);
        GetClientRect(w, &client);
        POINT origin{};
        ClientToScreen(w, &origin);
        int W = rc.right - rc.left, H = rc.bottom - rc.top;
        HRGN reg = CreateRectRgn(0, 0, 0, 0);
        int type = GetWindowRgn(w, reg);
        printf("%d %dx%d client (%ld,%ld) %ldx%ld region=%d style=%08lx\n", k, W, H, origin.x - rc.left,
               origin.y - rc.top, client.right, client.bottom, type, GetWindowLongW(w, GWL_STYLE));
        HDC src = GetWindowDC(w), dst = CreateCompatibleDC(src);
        BITMAPINFO info{};
        info.bmiHeader = {40, W, H, 1, 32, BI_RGB};
        void* data{};
        HBITMAP bmp = CreateDIBSection(dst, &info, DIB_RGB_COLORS, &data, nullptr, 0);
        auto prev = SelectObject(dst, bmp);
        PatBlt(dst, 0, 0, W, H, BLACKNESS);
        if (type != ERROR)
            SelectClipRgn(dst, reg);
        DeleteObject(reg);
        if (!BitBlt(dst, 0, 0, W, H, src, 0, 0, SRCCOPY))
            return 9;
        GdiFlush();
        wchar_t name[256]{};
        swprintf_s(name, L"obj/%s-%d.bmp", argv[2], k);
        FILE* fp{};
        _wfopen_s(&fp, name, L"wb");
        if (!fp)
            return 8;
        BITMAPFILEHEADER bf{0x4d42, DWORD(54 + 4 * W * H), 0, 0, 54};
        fwrite(&bf, 14, 1, fp);
        fwrite(&info, 40, 1, fp);
        fwrite(data, 4, W * H, fp);
        fclose(fp);
        SelectObject(dst, prev);
        DeleteObject(bmp);
        DeleteDC(dst);
        ReleaseDC(w, src);
    }
    detach();
    pump();
    GetClientRect(w, &client);
    HRGN finalRegion = CreateRectRgn(0, 0, 0, 0);
    printf("after client %ld x %ld region=%d\n", client.right, client.bottom, GetWindowRgn(w, finalRegion));
    DeleteObject(finalRegion);
    DestroyWindow(w);
}
