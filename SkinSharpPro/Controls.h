#pragma once
#include "Engine.h"
#include <set>
#include <windowsx.h>
#include <dwmapi.h>
namespace pro {
struct ButtonInk {
    HFONT font{};
    LOGFONTW face{};
    SIZE size{};
    UINT flags{};
    std::wstring label;
    RECT bounds{};
};
struct Window {
    HWND hwnd{};
    int type{};
    bool explicitAttach{}, deep{}, movable{true}, active{}, down{}, hot{}, menuOn{};
    bool savedLayer{}, savedPolicy{}, appliedFrame{}, suppress{}, maskingFrame{}, destroyed{};
    int hover{-1}, pressed{-1}, menuHot{-1}, menuHeight{}, menuY{}, menuRight{};
    int menuPressed{-1};
    bool overPressed{}, paintingPopup{};
    std::unique_ptr<ButtonInk> buttonInk;
    COLORREF editFill{CLR_INVALID};
    DWORD oldPolicy{}, oldFlags{};
    bool popupFrame{}, savedCorner{}, savedBorder{};
    DWORD oldCorner{DWMWCP_DEFAULT};
    COLORREF oldBorder{DWMWA_COLOR_DEFAULT};
    BYTE oldAlpha{255};
    COLORREF oldKey{};
    HWND shadow{};
    HRGN savedRegion{};
    std::weak_ptr<Theme> regionTheme;
    SIZE regionSize{};
    int regionGroup{-1};
    bool reflowing{}, shaped{}, regionZoom{};

    TitleStyle title{};
    HFONT captionFont{};
    bool captionTool{}, addedComposite{};
    void resetCaption() {
        if (captionFont)
            DeleteObject(captionFont);
        captionFont = nullptr;
    }
    HFONT font{};
    bool ownsFont{};
    COLORREF text{CLR_INVALID}, back{CLR_INVALID};
    HBRUSH brush{};
    std::set<int> disabled;
    ~Window() {
        resetCaption();
        if (savedRegion)
            DeleteObject(savedRegion);
        if (brush)
            DeleteObject(brush);
        if (ownsFont && font)
            DeleteObject(font);
    }
};
using Ref = std::shared_ptr<Window>;
Ref find(HWND);
inline bool has(const Theme& theme, int id) {
    return id >= 0 && id < 302 && theme.table.slices[id].base.present();
}
inline int width(const RECT& r) {
    return int(r.right - r.left);
}
inline int height(const RECT& r) {
    return int(r.bottom - r.top);
}
inline int style(HWND w) {
    return int(GetWindowLongW(w, GWL_STYLE));
}
inline HBRUSH brush(const Window& s, const Theme& t) {
    return s.brush ? s.brush : t.background;
}
inline void repaint(HWND w) {
    InvalidateRect(w, nullptr, FALSE);
}
bool drawControl(Window&, Theme&, HDC);
int hoverIndex(Window&, POINT);
void scrollChrome(Window&, Theme&);
enum class PopupArea {
    Window,
    Client,
    Border
};
constexpr UINT menuSizeWindow = 0x01e2; // MN_SIZEWINDOW
void preparePopup(Window&, HMENU fromOwner = nullptr, bool systemMenu = false);
void releasePopup(Window&, HMENU specific = nullptr);
bool popupOwnerMessage(HWND, Theme&, UINT, WPARAM, LPARAM, LRESULT&);
bool popup(Window&, Theme&, HDC, PopupArea, bool nativeRowsReady = true);
inline COLORREF editBackground(const Window& s, const Theme& theme) {
    if (s.brush)
        return s.back;
    if (s.editFill != CLR_INVALID)
        return s.editFill;
    return (!IsWindowEnabled(s.hwnd) || (style(s.hwnd) & ES_READONLY)) ? GetSysColor(COLOR_BTNFACE)
                                                                       : theme.table.colors[16];
}
enum class EditPaint {
    Frame,
    Padding,
    Print
};
bool editBorder(const Window&, const Theme&, EditPaint, HDC target = nullptr);
inline bool editType(int type) {
    return type == TYPE_EDITBOX || type == TYPE_RICHEDIT;
}
void frameChange(Window&, bool detach);
void configureBuffer(Window&, bool);
void refreshTitle(Window&);
bool frameMessage(Window&, Theme&, UINT, WPARAM, LPARAM, LRESULT&);
} // namespace pro
