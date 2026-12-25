#define NOMINMAX
#include "../SkinH.h"
#include <commctrl.h>
#include <cstdio>
#include <vector>
#include <fstream>
#include <cstring>
#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")
#define REQUIRE(test)                                                                                             \
    do {                                                                                                          \
        if (!(test)) {                                                                                            \
            fprintf(stderr, "FAILED at %d: %s (last error %lu)\n", __LINE__, #test, GetLastError());              \
            return 1;                                                                                             \
        }                                                                                                         \
    } while (0)
struct Surface {
    HDC dc = CreateCompatibleDC(nullptr);
    HBITMAP bitmap{};
    HGDIOBJ old{};
    void* data{};
    Surface() {
        BITMAPINFO info{};
        info.bmiHeader = {40, 240, -120, 1, 32, BI_RGB};
        bitmap = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &data, nullptr, 0);
        old = SelectObject(dc, bitmap);
    }
    void clear() { PatBlt(dc, 0, 0, 240, 120, WHITENESS); }
    unsigned long long hash(int w = 110, int h = 32) {
        GdiFlush();
        unsigned long long sum = 0;
        for (int y = 0; y < h; y++)
            for (int x = 0; x < w; x++)
                sum = sum * 65537 + (static_cast<DWORD*>(data)[y * 240 + x] & 0xffffff);
        return sum;
    }
    ~Surface() {
        SelectObject(dc, old);
        DeleteObject(bitmap);
        DeleteDC(dc);
    }
};
int main() {
    HINSTANCE app = GetModuleHandleW(nullptr);
    INITCOMMONCONTROLSEX ic{sizeof(ic), ICC_WIN95_CLASSES | ICC_DATE_CLASSES | ICC_COOL_CLASSES};
    REQUIRE(InitCommonControlsEx(&ic));
    WNDCLASSW cls{};
    cls.lpfnWndProc = DefWindowProcW;
    cls.hInstance = app;
    cls.lpszClassName = L"SkinSharpTest";
    REQUIRE(RegisterClassW(&cls));
    HWND w = CreateWindowW(cls.lpszClassName, L"Frame", WS_OVERLAPPEDWINDOW, 40, 40, 450, 330, nullptr, nullptr,
                           app, nullptr);
    REQUIRE(w);
    HRGN region = CreateRoundRectRgn(0, 0, 450, 330, 18, 18);
    HRGN savedRegion = CreateRectRgn(0, 0, 0, 0);
    REQUIRE(region && savedRegion && CombineRgn(savedRegion, region, nullptr, RGN_COPY) != ERROR);
    REQUIRE(SetWindowRgn(w, region, FALSE));
    auto add = [&](LPCWSTR name, DWORD style = 0) {
        return CreateWindowW(name, L"", WS_CHILD | WS_VISIBLE | style, 15, 10, 110, 32, w, nullptr, app, nullptr);
    };
    HWND btn = add(L"Button");
    REQUIRE(btn);
    const auto saved = GetWindowLongPtrW(btn, GWLP_WNDPROC);
    const auto savedFrame = GetWindowLongPtrW(w, GWLP_WNDPROC);
    REQUIRE(SkinH_Init(app) == 0);
    REQUIRE(SkinH_AttachEx(nullptr, nullptr) == 3);
    REQUIRE(SkinH_AttachEx("test-not-present.she", nullptr) == 1);
    REQUIRE(SkinH_AttachEx("examples\\skins\\banner.she", nullptr) == 0);
    REQUIRE(SkinH_GetIntMetric(7) == 22 && SkinH_GetIntMetric(13) == 25);
    REQUIRE(SkinH_GetIntMetric(25) == -1);
    REQUIRE(GetWindowLongPtrW(btn, GWLP_WNDPROC) != saved);
    REQUIRE(GetWindowLongPtrW(w, GWLP_WNDPROC) != savedFrame);
    REQUIRE(SkinH_SetWindowMovable(w, FALSE) == 0);
    RECT win{};
    GetWindowRect(w, &win);
    REQUIRE(SendMessageW(w, WM_NCHITTEST, 0, MAKELPARAM(win.left + 100, win.top + 10)) == HTCLIENT);
    REQUIRE(SkinH_SetWindowMovable(w, TRUE) == 0);
    REQUIRE(SendMessageW(w, WM_NCHITTEST, 0, MAKELPARAM(win.left + 100, win.top + 10)) == HTCAPTION);
    const auto savedStyle = GetWindowLongW(w, GWL_STYLE);
    REQUIRE(SendMessageW(w, WM_NCHITTEST, 0, MAKELPARAM(win.right - 18, win.top + 10)) == HTCLOSE);
    REQUIRE(SendMessageW(w, WM_NCHITTEST, 0, MAKELPARAM(win.right - 34, win.top + 10)) == HTMAXBUTTON);
    REQUIRE(SendMessageW(w, WM_NCHITTEST, 0, MAKELPARAM(win.right - 52, win.top + 10)) == HTMINBUTTON);
    REQUIRE(SendMessageW(w, WM_NCHITTEST, 0, MAKELPARAM(win.left + 1, win.bottom - 2)) == HTBOTTOMLEFT);
    SetWindowTextW(w, L"Updated title");
    REQUIRE(GetWindowLongW(w, GWL_STYLE) == savedStyle);
    HWND future = add(L"Button");
    REQUIRE(future);
    REQUIRE(GetWindowLongPtrW(future, GWLP_WNDPROC) != saved);
    Surface surf;
    auto get = [&](HWND button) {
        surf.clear();
        SendMessageW(button, WM_PRINTCLIENT, (WPARAM)surf.dc, PRF_CLIENT);
        return surf.hash();
    };
    auto expected = [&](int id) {
        surf.clear();
        SkinH_NineBlt(surf.dc, 0, 0, 110, 32, id);
        return surf.hash();
    };
    REQUIRE(get(btn) == expected(71));
    REQUIRE(get(future) == expected(71));
    SendMessageW(btn, WM_MOUSEMOVE, 0, MAKELPARAM(12, 12));
    REQUIRE(get(btn) == expected(72));
    SendMessageW(btn, BM_SETSTATE, TRUE, 0);
    REQUIRE(get(btn) == expected(74));
    SendMessageW(btn, BM_SETSTATE, FALSE, 0);
    EnableWindow(btn, FALSE);
    REQUIRE(get(btn) == expected(75));
    EnableWindow(btn, TRUE);
    HWND tabs = add(WC_TABCONTROLW);
    REQUIRE(tabs);
    TCITEMW item{};
    item.mask = TCIF_TEXT;
    wchar_t label[] = L"A";
    item.pszText = label;
    for (int n = 0; n < 2; n++)
        REQUIRE(SendMessageW(tabs, TCM_INSERTITEMW, n, (LPARAM)&item) == n);
    REQUIRE(SkinH_EnableTabCtrlItem(tabs, 1, FALSE) == 1);
    TabCtrl_SetCurSel(tabs, 1);
    REQUIRE(TabCtrl_GetCurSel(tabs) != 1);
    REQUIRE(SkinH_EnableTabCtrlItem(tabs, 1, TRUE) == 1);
    TabCtrl_SetCurSel(tabs, 1);
    REQUIRE(TabCtrl_GetCurSel(tabs) == 1);
    get(tabs);
    for (auto c : {PROGRESS_CLASSW, UPDOWN_CLASSW, TRACKBAR_CLASSW, STATUSCLASSNAMEW, WC_HEADERW, L"ScrollBar",
                   WC_COMBOBOXW, WC_EDITW, WC_LISTVIEWW, WC_TREEVIEWW, DATETIMEPICK_CLASSW, MONTHCAL_CLASSW}) {
        HWND ctrl = add(c);
        REQUIRE(ctrl);
        get(ctrl);
        DestroyWindow(ctrl);
    }
    for (int st : {BS_AUTOCHECKBOX, BS_AUTO3STATE, BS_AUTORADIOBUTTON, BS_GROUPBOX}) {
        HWND ctrl = add(L"Button", st);
        REQUIRE(ctrl);
        get(ctrl);
        SendMessageW(ctrl, BM_SETCHECK, 1, 0);
        get(ctrl);
        DestroyWindow(ctrl);
    }
    REQUIRE(SkinH_AttachResEx(MAKEINTRESOURCEA(102), MAKEINTRESOURCEA(10), nullptr, 0, 0, 0) == 0);
    REQUIRE(SkinH_GetIntMetric(13) == 20);
    REQUIRE(SkinH_AttachResEx(MAKEINTRESOURCEA(999), MAKEINTRESOURCEA(10), nullptr, 0, 0, 0) == 3);
    REQUIRE(SkinH_SetFontEx(btn, "Arial", 14, 0, 400, 0, 0, 0) == 0);
    REQUIRE(SkinH_SetBackColor(btn, 0, 0, 0) == 0 && SkinH_SetForeColor(btn, 10, 20, 30) == 0);
    REQUIRE(SkinH_SetWindowAlpha(w, 200) == 0 && SkinH_SetWindowAlpha(w, 255) == 0);
    REQUIRE(SkinH_AdjustHSV(200, 0, 0) == 1 && SkinH_AdjustHSV(0, 101, 0) == 1);
    REQUIRE(SkinH_AdjustHSV(120, 15, 3) == 0);
    REQUIRE(SkinH_DetachEx(future) == 0);
    // On WOW64, USER32 may expose a different thunk after subclass removal.
    REQUIRE(GetWindowLongPtrW(future, GWLP_WNDPROC) != GetWindowLongPtrW(btn, GWLP_WNDPROC));
    REQUIRE(SkinH_DetachEx(future) == SRET_ERROR);
    REQUIRE(get(future) != expected(71));
    REQUIRE(SkinH_Map(future, TYPE_PUSHBUTTON) == 0);
    REQUIRE(SkinH_Detach() == 0);
    HRGN restored = CreateRectRgn(0, 0, 0, 0);
    REQUIRE(GetWindowRgn(w, restored) != ERROR && EqualRgn(savedRegion, restored));
    DeleteObject(restored);
    DeleteObject(savedRegion);
    REQUIRE(GetWindowLongW(w, GWL_STYLE) == savedStyle);
#ifdef _WIN64
    REQUIRE(GetWindowLongPtrW(w, GWLP_WNDPROC) == savedFrame);
    REQUIRE(GetWindowLongPtrW(btn, GWLP_WNDPROC) == saved);
#endif
    REQUIRE(SkinH_DetachEx(w) == SRET_ERROR);
    REQUIRE(SkinH_DetachEx(btn) == SRET_ERROR);
    REQUIRE(GetWindowLongPtrW(w, GWLP_WNDPROC) != 0);
    REQUIRE(get(btn) != expected(72));
    const auto unskinned = GetWindowLongPtrW(btn, GWLP_WNDPROC);
    REQUIRE(SkinH_SetMode(FALSE) == 0);
    std::ifstream input("examples\\skins\\banner.she", std::ios::binary);
    std::vector<BYTE> bytes(std::istreambuf_iterator<char>(input), {});
    REQUIRE(!bytes.empty());
    REQUIRE(SkinH_AttachRes(bytes.data(), DWORD(bytes.size()), nullptr, 0, 0, 0) == 0);
    REQUIRE(GetWindowLongPtrW(btn, GWLP_WNDPROC) == unskinned);
    REQUIRE(SkinH_AttachWindow(w, TRUE) == 0);
    REQUIRE(GetWindowLongPtrW(btn, GWLP_WNDPROC) != unskinned);
    REQUIRE(SkinH_DetachWindow(w, TRUE) == 0);
    REQUIRE(GetWindowLongPtrW(btn, GWLP_WNDPROC) == unskinned);
    REQUIRE(SkinH_AttachWindow(w, TRUE) == 0);
    get(btn);
    REQUIRE(SkinH_DetachWindow(w, TRUE) == 0);
    GdiFlush();
    DWORD start = GetGuiResources(GetCurrentProcess(), GR_GDIOBJECTS);
    for (int i = 0; i < 10; i++) {
        REQUIRE(SkinH_AttachRes(bytes.data(), DWORD(bytes.size()), nullptr, 0, 0, 0) == 0);
        REQUIRE(SkinH_AttachWindow(w, TRUE) == 0);
        get(btn);
        REQUIRE(SkinH_DetachWindow(w, TRUE) == 0);
    }
    const DWORD end = GetGuiResources(GetCurrentProcess(), GR_GDIOBJECTS);
    printf("10 reloads: GDI %lu -> %lu\n", start, end);
    REQUIRE(end <= start + 1);
    auto closeTest = CreateWindowW(cls.lpszClassName, L"Close", WS_OVERLAPPEDWINDOW, 40, 40, 450, 330, nullptr,
                                   nullptr, app, nullptr);
    REQUIRE(closeTest && SkinH_AttachWindow(closeTest, FALSE) == 0);
    GetWindowRect(closeTest, &win);
    SendMessageW(closeTest, WM_NCLBUTTONDOWN, HTCLOSE, MAKELPARAM(win.right - 18, win.top + 10));
    REQUIRE(GetCapture() == closeTest);
    POINT click{win.right - 18, win.top + 10};
    ScreenToClient(closeTest, &click);
    SendMessageW(closeTest, WM_LBUTTONUP, 0, MAKELPARAM(click.x, click.y));
    REQUIRE(!IsWindow(closeTest));
    DestroyWindow(w);
    REQUIRE(SkinH_Free() == 0);
    puts("PASS");
}
