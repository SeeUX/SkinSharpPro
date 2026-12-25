#pragma once
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#define SKINH_BUILD
#include "SkinH.h"
#include <commctrl.h>
#include <vfw.h>
#include <array>
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

#pragma comment(lib, "user32.lib")
#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "msimg32.lib")
#pragma comment(lib, "msvfw32.lib")

namespace pro {
constexpr DWORD limit = 64 * 1024 * 1024;
struct Part {
    int x, y, w, h;
    COLORREF key;
    bool present() const { return w > 0 && h > 0; }
};
struct Slice {
    Part base, overlay;
    int l, t, r, b;
    DWORD mode, aux;
    int dx, dy;
};
struct FontSpec {
    DWORD reserved[4];
    LOGFONTA font;
};
static_assert(sizeof(Slice) == 72 && sizeof(FontSpec) == 76 && sizeof(BITMAPINFO) == 44);
struct Tables {
    std::array<int, 25> metrics{};
    std::array<COLORREF, 64> colors{};
    std::array<POINT, 15> pairs{};
    RECT rect{};
    std::array<Slice, 302> slices{};
    std::array<FontSpec, 13> fonts{};
};
struct BitmapDC {
    HDC dc{};
    HBITMAP bitmap{};
    HGDIOBJ previous{};
    BitmapDC() = default;
    BitmapDC(HDC ref, int w, int h);
    BitmapDC(const BitmapDC&) = delete;
    BitmapDC& operator=(const BitmapDC&) = delete;
    bool select(HDC ref, HBITMAP image);
    ~BitmapDC();
};
struct Theme {
    Tables orig, table;
    BITMAPINFO bmi{};
    std::vector<BYTE> original;
    BYTE* bits{};
    BitmapDC source;
    HDRAWDIB draw{};
    HFONT normal[13]{}, bold[13]{};
    HBRUSH background{};
    int hue{}, sat{}, bri{};
    Theme() = default;
    Theme(const Theme&) = delete;
    ~Theme();
    int load(const BYTE*, size_t, LPCSTR);
    int adjust(int h, int s, int b);
    bool paint(HDC, RECT, int index) const;
    void brush();
};
struct Aero {
    bool active{};
    int opacity{255}, dark{86}, sharp{3}, size{6}, dx{0}, dy{2};
    COLORREF color{};
};
struct TitleStyle {
    int mode{SKINH_TITLE_INHERIT};
    LOGFONTW font{};
};
struct Options {
    TitleStyle title{SKINH_TITLE_SYSTEM};
    bool smooth{};
    bool buffered{true};
    bool automatic{true};
    int menuAlpha{255};
    Aero aero;
};
extern thread_local Options options;
extern thread_local std::shared_ptr<Theme> current;
int activate(std::shared_ptr<Theme>);
void detachAll();
int connect(HWND, int type, bool deep);
int disconnect(HWND, bool deep);
int setColor(HWND, bool back, COLORREF);
int setFont(HWND, HFONT, bool owned);
int tabItem(HWND, int, bool);
int titleMenu(HWND, bool, int, int, int);
int movable(HWND, bool);
void updateWindows(bool layout = true);
int setTitleFont(HWND, int, const LOGFONTW*);
int setBuffering(bool);
} // namespace pro
