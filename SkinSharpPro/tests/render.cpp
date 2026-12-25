#define NOMINMAX
#include "../SkinH.h"
#include <commctrl.h>
#include <cstdio>
#include <set>
#include <vector>
#include <cstdint>
#include <cmath>
#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")
#define CHECK(x)                                                                                                  \
    do {                                                                                                          \
        if (!(x)) {                                                                                               \
            std::fprintf(stderr, "render test failed line %d: %s\n", __LINE__, #x);                               \
            return 1;                                                                                             \
        }                                                                                                         \
    } while (0)
namespace {
int eraseCount{}, layoutCount{};
LRESULT CALLBACK host(HWND w, UINT m, WPARAM a, LPARAM b) {
    if (m == WM_NCCALCSIZE)
        ++layoutCount;
    if (m == WM_ERASEBKGND) {
        ++eraseCount;
        RECT r{};
        GetClientRect(w, &r);
        FillRect((HDC)a, &r, GetSysColorBrush(COLOR_WINDOW));
        return 1;
    }
    return DefWindowProcW(w, m, a, b);
}
struct Surface {
    static constexpr int W = 460, H = 204;
    HDC dc = CreateCompatibleDC(nullptr);
    HBITMAP bitmap{};
    HGDIOBJ old{};
    DWORD* data{};
    Surface() {
        BITMAPINFO info{};
        info.bmiHeader = {40, W, -H, 1, 32, BI_RGB};
        void* p{};
        bitmap = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &p, nullptr, 0);
        data = static_cast<DWORD*>(p);
        old = SelectObject(dc, bitmap);
    }
    ~Surface() {
        SelectObject(dc, old);
        DeleteObject(bitmap);
        DeleteDC(dc);
    }
    uint64_t hash(int width, int height) {
        GdiFlush();
        uint64_t result = 123;
        for (int y = 0; y < height; y++)
            for (int x = 0; x < width; x++)
                result = result * 65537 + (data[y * W + x] & 0xffffff);
        return result;
    }
    uint64_t title(HWND w) {
        PatBlt(dc, 0, 0, W, H, WHITENESS);
        SendMessageW(w, WM_PRINT, (WPARAM)dc, PRF_NONCLIENT);
        return hash(280, 26);
    }
    uint64_t draw(int slot, int w = 204, int h = 164) {
        PatBlt(dc, 0, 0, W, H, WHITENESS);
        SkinH_NineBlt(dc, 0, 0, w, h, slot);
        return hash(w, h);
    }
    int colors(int slot, bool horizontal) {
        draw(slot);
        std::set<DWORD> values;
        for (int i = 6; i < 156; i++)
            values.insert(data[horizontal ? 80 * W + i : i * W + 100] & 0xffffff);
        return (int)values.size();
    }
};
} // namespace
int main() {
    INITCOMMONCONTROLSEX ic{sizeof(ic), ICC_WIN95_CLASSES};
    InitCommonControlsEx(&ic);
    WNDCLASSW c{};
    c.lpfnWndProc = host;
    c.lpszClassName = L"SkinPro.RenderTest";
    c.hInstance = GetModuleHandleW(nullptr);
    CHECK(RegisterClassW(&c));
    auto window = [&](DWORD ex) {
        return CreateWindowExW(ex, c.lpszClassName, L"Caption / 窗口标题", WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
                               56, 94, 420, 190, nullptr, nullptr, c.hInstance, nullptr);
    };
    HWND w = window(0);
    CHECK(w);
    HWND progress = CreateWindowW(PROGRESS_CLASSW, nullptr, WS_CHILD | WS_VISIBLE | PBS_SMOOTH, 12, 28, 370, 64, w,
                                  nullptr, c.hInstance, nullptr);
    CHECK(progress);
    CHECK(SkinH_Init(c.hInstance) == 0);
    CHECK(SkinH_AttachEx("examples\\skins\\black.she", nullptr) == 0);
    CHECK(GetWindowLongW(w, GWL_EXSTYLE) & WS_EX_COMPOSITED);
    CHECK(SkinH_SetDoubleBuffer(FALSE) == 0);
    CHECK(!(GetWindowLongW(w, GWL_EXSTYLE) & WS_EX_COMPOSITED));
    CHECK(SkinH_SetDoubleBuffer(TRUE) == 0);
    HWND pre = window(WS_EX_COMPOSITED);
    CHECK(pre && SkinH_DetachWindow(pre, FALSE) == 0);
    CHECK(GetWindowLongW(pre, GWL_EXSTYLE) & WS_EX_COMPOSITED);
    DestroyWindow(pre);
    Surface s;
    const auto system = s.title(w);
    CHECK(SkinH_SetTitleFontW(nullptr, SKINH_TITLE_SYSTEM, nullptr) == 0 && s.title(w) == system);
    CHECK(SkinH_SetTitleFontW(nullptr, SKINH_TITLE_SKINSHARP, nullptr) == 0);
    const auto bold = s.title(w);
    CHECK(SkinH_SetTitleFontW(nullptr, SKINH_TITLE_SYSTEM, nullptr) == 0 && s.title(w) == system);
    CHECK(SkinH_SetTitleFontW(w, SKINH_TITLE_SKINSHARP, nullptr) == 0 && s.title(w) == bold);
    CHECK(SkinH_SetTitleFontW(w, SKINH_TITLE_INHERIT, nullptr) == 0 && s.title(w) == system);
    CHECK(SkinH_SetTitleFontW(w, SKINH_TITLE_CUSTOM, nullptr) == SRET_ERROR_PARAM);
    CHECK(SkinH_SetTitleFontW(progress, SKINH_TITLE_SYSTEM, nullptr) == SRET_ERROR_PARAM);
    LOGFONTW lf{};
    lf.lfHeight = -17;
    lf.lfItalic = TRUE;
    lf.lfUnderline = TRUE;
    wcscpy_s(lf.lfFaceName, L"Arial");
    CHECK(SkinH_SetTitleFontW(w, SKINH_TITLE_CUSTOM, &lf) == 0);
    const auto custom = s.title(w);
    CHECK(custom != bold && custom != system);
    lf.lfHeight = -9;
    SendMessageW(w, WM_SETTINGCHANGE, 0, 0);
    CHECK(s.title(w) == custom);
    CHECK(SkinH_SetForeColor(w, 255, 90, 5) == 0 && s.title(w) != custom);
    CHECK(SkinH_SetForeColor(w, -1, -1, -1) == 0 && s.title(w) == custom);
    CHECK(SkinH_SetTitleFontW(w, SKINH_TITLE_INHERIT, nullptr) == 0);
    const int v0 = s.colors(156, false), h0 = s.colors(162, true);
    const auto exact = s.draw(71, 73, 19), legacy = s.draw(71);
    DWORD corner = s.data[0] & 0xffffff;
    CHECK(SkinH_SetSmoothGradient(TRUE) == 0);
    CHECK(exact == s.draw(71, 73, 19));
    const auto smooth = s.draw(71);
    CHECK(legacy != smooth && smooth == s.draw(71) && corner == (s.data[0] & 0xffffff));
    int v1 = s.colors(156, false), h1 = s.colors(162, true);
    std::printf("gradient: vertical %d -> %d, horizontal %d -> %d distinct RGB samples\n", v0, v1, h0, h1);
    CHECK(v1 > v0 * 3 && h1 > h0 * 3);
    CHECK(SkinH_SetSmoothGradient(FALSE) == 0 && legacy == s.draw(71));
    CHECK(SkinH_SetSmoothGradient(TRUE) == 0);
    ShowWindow(w, SW_SHOWNOACTIVATE);
    auto flush = [&]() {
        RedrawWindow(w, nullptr, nullptr, RDW_ALLCHILDREN | RDW_UPDATENOW);
        GdiFlush();
    };
    flush();
    eraseCount = layoutCount = 0;
    for (int i = 0; i < 100; i++) {
        SendMessageW(progress, PBM_SETPOS, i, 0);
        CHECK(SkinH_AdjustHSV(0, 0, 0) == 0);
        flush();
    }
    std::printf("100 progress updates: %d parent erases, %d layouts\n", eraseCount, layoutCount);
    CHECK(!eraseCount && !layoutCount);
    for (int i = 0; i < 12; i++)
        CHECK(SkinH_AdjustHSV(i * 5, 0, 0) == 0);
    flush();
    std::printf("12 batched hue changes: %d parent erases, %d layouts\n", eraseCount, layoutCount);
    CHECK(eraseCount <= 1 && !layoutCount);
    auto stress = [&]() {
        for (int i = 0; i < 20; i++) {
            SkinH_SetTitleFontW(w, i % 2 ? SKINH_TITLE_CUSTOM : SKINH_TITLE_SYSTEM, &lf);
            SetWindowPos(w, nullptr, 0, 0, 420 + i % 5, 190 + i % 3, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
            SetWindowTextW(w, i % 2 ? L"Updated" : L"Resized");
            flush();
        }
    };
    stress();
    DWORD start = GetGuiResources(GetCurrentProcess(), GR_GDIOBJECTS);
    stress();
    stress();
    DWORD end = GetGuiResources(GetCurrentProcess(), GR_GDIOBJECTS);
    std::printf("40 resize/font cycles: GDI %lu -> %lu\n", start, end);
    CHECK(end <= start + 1);
    CHECK(SkinH_Free() == 0 && !(GetWindowLongW(w, GWL_EXSTYLE) & WS_EX_COMPOSITED));
    DestroyWindow(w);
    puts("PASS");
}
