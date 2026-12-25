#define NOMINMAX
#include "../SkinH.h"
#include <commctrl.h>
#include <cstdio>
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "comctl32.lib")

#define CHECK(x)                                                                                                  \
    do {                                                                                                          \
        if (!(x)) {                                                                                               \
            std::fprintf(stderr, "edit test failed at %d: %s\n", __LINE__, #x);                                   \
            return 1;                                                                                             \
        }                                                                                                         \
    } while (0)
namespace {
struct Counts {
    int focus{}, blur{}, frame{}, erase{};
};
HBRUSH hostBrush{};
LRESULT CALLBACK host(HWND w, UINT m, WPARAM wp, LPARAM lp) {
    if ((m == WM_CTLCOLOREDIT || m == WM_CTLCOLORSTATIC) && hostBrush) {
        SetBkColor((HDC)wp, RGB(80, 140, 160));
        return (LRESULT)hostBrush;
    }
    return DefWindowProcW(w, m, wp, lp);
}
// Install below SkinSharpPro to count additional native frame passes. Simulate
// an E edit reserving top/bottom padding and requesting a frame during focus.
LRESULT CALLBACK watch(HWND w, UINT m, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR cookie) {
    auto& counts = *reinterpret_cast<Counts*>(cookie);
    if (m == WM_NCCALCSIZE) {
        auto result = DefSubclassProc(w, m, wp, lp);
        auto& r = *reinterpret_cast<RECT*>(lp);
        if (r.bottom - r.top > 12)
            InflateRect(&r, 0, -4);
        return result;
    }
    if (m == WM_NCPAINT)
        ++counts.frame;
    if (m == WM_ERASEBKGND)
        ++counts.erase;
    if (m == WM_SETFOCUS || m == WM_KILLFOCUS) {
        if (m == WM_SETFOCUS)
            ++counts.focus;
        else
            ++counts.blur;
        SendMessageW(w, WM_NCPAINT, 1, 0);
    }
    // Isolate the skin's nonclient output from the original print handler.
    if (m == WM_PRINT && lp == PRF_NONCLIENT)
        return 0;
    return DefSubclassProc(w, m, wp, lp);
}
struct Sample {
    COLORREF edge, pad, client;
};
} // namespace
int main() {
    INITCOMMONCONTROLSEX ic{sizeof(ic), ICC_WIN95_CLASSES};
    CHECK(InitCommonControlsEx(&ic));
    WNDCLASSW cls{};
    cls.hInstance = GetModuleHandleW(nullptr);
    cls.lpszClassName = L"SkinSharpPro.EditTest";
    cls.lpfnWndProc = host;
    CHECK(RegisterClassW(&cls));
    HWND w = CreateWindowW(cls.lpszClassName, L"", WS_OVERLAPPEDWINDOW, 0, 0, 300, 160, nullptr, nullptr,
                           cls.hInstance, nullptr);
    CHECK(w);
    auto makeEdit = [&](DWORD ex) {
        return CreateWindowExW(ex, L"Edit", L"hello", WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL, 10, 10, 180, 36, w,
                               nullptr, cls.hInstance, nullptr);
    };
    HWND edit = makeEdit(WS_EX_CLIENTEDGE), plain = makeEdit(0);
    CHECK(edit && plain);
    Counts count{}, bare{};
    CHECK(SetWindowSubclass(edit, watch, 1, (DWORD_PTR)&count));
    CHECK(SetWindowSubclass(plain, watch, 1, (DWORD_PTR)&bare));
    CHECK(SetWindowPos(edit, nullptr, 0, 0, 0, 0,
                       SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOMOVE | SWP_NOSIZE | SWP_FRAMECHANGED));
    HDC dc = CreateCompatibleDC(nullptr);
    HBITMAP bmp = CreateBitmap(180, 36, 1, 32, nullptr);
    CHECK(dc && bmp);
    auto old = SelectObject(dc, bmp);
    auto sample = [&]() {
        PatBlt(dc, 0, 0, 180, 36, BLACKNESS);
        SetPixelV(dc, 65, 16, RGB(43, 65, 87));
        SendMessageW(edit, WM_PRINT, (WPARAM)dc, PRF_NONCLIENT);
        return Sample{GetPixel(dc, 66, 0), GetPixel(dc, 66, 2), GetPixel(dc, 65, 16)};
    };
    auto color = [&](UINT message) {
        SendMessageW(w, message, (WPARAM)dc, (LPARAM)edit);
        return GetBkColor(dc);
    };
    CHECK(SkinH_Init(cls.hInstance) == SRET_OK);
    CHECK(SkinH_AttachEx("examples\\skins\\banner.she", nullptr) == SRET_OK);
    CHECK(SkinH_AttachWindow(w, TRUE) == SRET_OK);
    const auto initialFill = color(WM_CTLCOLOREDIT);
    const auto initial = sample();
    CHECK(initial.client == RGB(43, 65, 87) && initial.pad == initialFill);
    CHECK(initial.edge != initial.pad);
    SendMessageW(edit, EM_SETSEL, 1, 3);
    count = {};
    for (int i = 0; i < 50; ++i) {
        SendMessageW(edit, WM_SETFOCUS, (WPARAM)plain, 0);
        CHECK(sample().edge == initial.edge);
        SendMessageW(edit, WM_KILLFOCUS, (WPARAM)plain, 0);
        CHECK(sample().edge == initial.edge);
    }
    std::printf("edit focus=%d blur=%d forwarded-NCPAINT=%d erase=%d\n", count.focus, count.blur, count.frame,
                count.erase);
    CHECK(count.focus == 50 && count.blur == 50 && !count.frame);
    CHECK(SendMessageW(edit, EM_GETSEL, 0, 0) == MAKELONG(1, 3));
    bare = {};
    SendMessageW(plain, WM_NCPAINT, 1, 0);
    CHECK(bare.frame == 1);
    CHECK(SendMessageW(edit, EM_SETREADONLY, TRUE, 0));
    CHECK(sample().pad == GetSysColor(COLOR_BTNFACE));
    CHECK(color(WM_CTLCOLORSTATIC) == GetSysColor(COLOR_BTNFACE));
    CHECK(SendMessageW(edit, EM_SETREADONLY, FALSE, 0));
    CHECK(sample().pad == initialFill);
    EnableWindow(edit, FALSE);
    CHECK(sample().pad == GetSysColor(COLOR_BTNFACE));
    CHECK(color(WM_CTLCOLORSTATIC) == GetSysColor(COLOR_BTNFACE));
    EnableWindow(edit, TRUE);
    CHECK(sample().pad == initialFill);
    hostBrush = CreateSolidBrush(RGB(80, 140, 160));
    CHECK(hostBrush && color(WM_CTLCOLOREDIT) == RGB(80, 140, 160));
    CHECK(sample().pad == RGB(80, 140, 160));
    CHECK(SkinH_SetBackColor(edit, 66, 99, 132) == SRET_OK);
    CHECK(color(WM_CTLCOLOREDIT) == RGB(66, 99, 132) && sample().pad == RGB(66, 99, 132));
    CHECK(SkinH_Free() == SRET_OK);
    count = {};
    SendMessageW(edit, WM_NCPAINT, 1, 0);
    CHECK(count.frame == 1);
    DestroyWindow(w);
    DeleteObject(hostBrush);
    SelectObject(dc, old);
    DeleteObject(bmp);
    DeleteDC(dc);
    std::puts("PASS edit");
}
