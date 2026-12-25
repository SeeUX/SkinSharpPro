#include "Controls.h"
#include <cmath>
#pragma comment(lib, "dwmapi.lib")

namespace pro {
namespace {
struct Layout {
    int group, top, left, right, bottom;
    RECT bounds{}, caption{}, buttons[4]{}, icon{}, title{};
    int ids[4]{8, 12, 20, 24};
    bool zoom, tool, captioned;
    Layout(HWND w, const Theme& th) {
        const int st = style(w), ex = GetWindowLongW(w, GWL_EXSTYLE);
        tool = (ex & WS_EX_TOOLWINDOW) != 0;
        captioned = (st & WS_CAPTION) == WS_CAPTION;
        zoom = IsZoomed(w) != FALSE;
        group = captioned ? (tool ? 28 : 0) : 40;
        const auto& slots = th.table.slices;
        top = slots[group].base.h;
        left = slots[group + 2].base.w;
        right = slots[group + 4].base.w;
        bottom = slots[group + 6].base.h;
        RECT rc{};
        GetWindowRect(w, &rc);
        bounds = {0, 0, width(rc), height(rc)};
        caption = {0, 0, bounds.right, top};
        const auto* points = &th.table.pairs[tool ? 8 : 0];
        if (tool)
            ids[0] = 36;
        if (zoom)
            ids[1] = 16;
        if (IsIconic(w))
            ids[2] = 16;
        int end = bounds.right - right;
        if (st & WS_SYSMENU) {
            for (int i = 0; i < 4; i++) {
                if (tool && i > 0)
                    break;
                if ((i == 1 || i == 2) && !(st & (WS_MINIMIZEBOX | WS_MAXIMIZEBOX)))
                    continue;
                if (i == 3 && !(ex & WS_EX_CONTEXTHELP))
                    continue;
                auto& b = slots[ids[i]].base;
                if (!b.present())
                    continue;
                auto pt = points[i];
                int x = pt.x < 0 ? bounds.right + pt.x : pt.x;
                int y = pt.y;
                // Some themes provide a much larger restore artwork. Keep
                // the original button's hit box so it cannot cover Close.
                const auto& natural = slots[i == 1 ? 12 : 20].base;
                const auto& box = (ids[i] == 16 && natural.present()) ? natural : b;
                buttons[i] = {x, y, x + box.w, y + box.h};
                end = std::min(end, x);
            }
        }
        const auto org = points[4], size = points[5], off = tool ? points[1] : points[6];
        const auto inset = tool ? points[2] : points[7];
        if (!tool && (st & WS_SYSMENU))
            icon = {org.x, org.y, org.x + size.x, org.y + size.y};
        title = {(th.table.metrics[24] ? 0 : icon.right) + off.x, off.y, end - inset.x, top - inset.y};
    }
    bool usable() const { return top > 0 && top < 512 && left >= 0 && right >= 0 && bottom >= 0; }
};
// Native item widths still account for mnemonics and application fonts.
// Rebase them at the inner skin edge and map each row to metric 13.
struct MenuStrip {
    HWND w{};
    HMENU menu{};
    int count{}, rowHeight{}, nativeRow{}, rows{}, padding{};
    RECT first{};
    MenuStrip(Window& s, const Theme& th) : w(s.hwnd) {
        if (s.menuOn || (style(w) & WS_CHILD) || !(menu = GetMenu(w)))
            return;
        count = GetMenuItemCount(menu);
        if (count <= 0 || count > 2048)
            return;
        padding = std::clamp(th.table.metrics[8], 0, 128);
        rowHeight = std::clamp(th.table.metrics[13], 1, 512);
        RECT last{};
        if (!GetMenuItemRect(w, menu, 0, &first) || !GetMenuItemRect(w, menu, count - 1, &last))
            return;
        nativeRow = std::max(1, height(first));
        rows = std::clamp((int(last.top - first.top) + nativeRow - 1) / nativeRow + 1, 1, count);
        for (int i = 0; i < count; i++) {
            MENUITEMINFOW mi{sizeof(mi)};
            mi.fMask = MIIM_FTYPE | MIIM_BITMAP;
            if (!GetMenuItemInfoW(menu, i, TRUE, &mi) || mi.hbmpItem ||
                (mi.fType & (MFT_OWNERDRAW | MFT_BITMAP))) {
                rows = 0;
                break;
            }
        }
    }
    bool fallback() const { return menu && count > 0 && !rows; }
    int extent() const { return rowHeight * rows; }
    RECT item(const Layout& l, int i) const {
        RECT r{};
        if (!rows || !GetMenuItemRect(w, menu, i, &r))
            return {};
        OffsetRect(&r, l.left - first.left, -first.top);
        if (rows == 1) {
            r.left += padding * i;
            r.right += padding * (i + 1);
        }
        r.top = l.top + ((r.top + nativeRow - 1) / nativeRow) * rowHeight;
        r.bottom = r.top + rowHeight;
        return r;
    }
    int hit(const Layout& l, POINT p) const {
        if (!rows || p.y < l.top || p.y >= l.top + extent())
            return -1;
        for (int i = 0; i < count; i++) {
            RECT r = item(l, i);
            if (PtInRect(&r, p))
                return i;
        }
        return -1;
    }
    void draw(Window& s, Theme& th, const Layout& l, HDC dc) const {
        if (!rows)
            return;
        RECT area{l.left, l.top, l.bounds.right - l.right, l.top + extent()};
        HDC output = dc;
        BitmapDC buffer(output, width(area), height(area));
        if (!buffer.dc)
            return;
        dc = buffer.dc;
        SetViewportOrgEx(dc, -l.left, -l.top, nullptr);
        FillRect(dc, &area, brush(s, th));
        th.paint(dc, area, 48);
        SelectObject(dc, th.normal[2] ? th.normal[2] : GetStockObject(DEFAULT_GUI_FONT));
        SetBkMode(dc, TRANSPARENT);
        for (int i = 0; i < count; i++) {
            RECT r = item(l, i);
            WCHAR label[512]{};
            GetMenuStringW(menu, i, label, 512, MF_BYPOSITION);
            UINT state = GetMenuState(menu, i, MF_BYPOSITION);
            const bool disabled = !IsWindowEnabled(w) || (state & (MF_GRAYED | MF_DISABLED));
            const bool pressed = s.menuPressed == i || (state & MF_HILITE);
            const bool hot = !disabled && s.menuHot == i;
            if (!disabled && (pressed || hot) && !th.paint(dc, r, pressed ? 51 : 50))
                FillRect(dc, &r, GetSysColorBrush(COLOR_HIGHLIGHT));
            SetTextColor(dc, th.table.colors[disabled ? 43 : pressed ? 42 : hot ? 41 : 40]);
            DrawTextW(dc, label, -1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        }
        BitBlt(output, l.left, l.top, width(area), height(area), dc, l.left, l.top, SRCCOPY);
    }
};
const int hits[] = {HTCLOSE, HTMAXBUTTON, HTMINBUTTON, HTHELP};
int command(HWND w, int i) {
    if (i == 0)
        return SC_CLOSE;
    if (i == 1)
        return IsZoomed(w) ? SC_RESTORE : SC_MAXIMIZE;
    if (i == 2)
        return IsIconic(w) ? SC_RESTORE : SC_MINIMIZE;
    return SC_CONTEXTHELP;
}
bool available(HWND w, int i) {
    const int st = style(w);
    if (!IsWindowEnabled(w) || !(st & WS_SYSMENU))
        return false;
    if (i == 0 && (GetClassLongW(w, GCL_STYLE) & CS_NOCLOSE))
        return false;
    if (i == 1 && !(st & WS_MAXIMIZEBOX))
        return false;
    if (i == 2 && !(st & WS_MINIMIZEBOX))
        return false;
    if (i == 3)
        return (GetWindowLongW(w, GWL_EXSTYLE) & WS_EX_CONTEXTHELP) != 0;
    HMENU sys = GetSystemMenu(w, FALSE);
    if (!sys)
        return false;
    const UINT flags = GetMenuState(sys, command(w, i), MF_BYCOMMAND);
    return flags != UINT(-1) && !(flags & (MF_DISABLED | MF_GRAYED));
}
void drawCaptionButton(Window& s, Theme& th, const Layout& layout, HDC dc, int i) {
    RECT rect = layout.buttons[i];
    if (IsRectEmpty(&rect))
        return;
    const int id = layout.ids[i];
    const bool enabled = available(s.hwnd, i);
    const bool down = enabled && s.pressed == i && s.overPressed;
    const bool hot = enabled && s.pressed < 0 && s.hover == i;
    // Activation selects the caption background. The fourth button image
    // is reserved for commands the window cannot actually perform.
    int part = id + (!enabled ? 3 : down ? 2 : hot ? 1 : 0);
    if (!has(th, part))
        part = id;
    auto same = [&](int a, int b) {
        const auto& x = th.table.slices[a].base;
        const auto& y = th.table.slices[b].base;
        return x.x == y.x && x.y == y.y && x.w == y.w && x.h == y.h;
    };
    // Some SHEs reuse the normal image for disabled buttons. Fade the
    // composed image against the actual caption (including its gradient).
    if (!enabled && same(id, part)) {
        BitmapDC disabled(dc, width(rect), height(rect));
        if (disabled.dc) {
            const RECT local{0, 0, width(rect), height(rect)};
            BitBlt(disabled.dc, 0, 0, width(rect), height(rect), dc, rect.left, rect.top, SRCCOPY);
            th.paint(disabled.dc, local, part);
            if (AlphaBlend(dc, rect.left, rect.top, width(rect), height(rect), disabled.dc, 0, 0, width(rect),
                           height(rect), {AC_SRC_OVER, 0, 95, 0}))
                return;
        }
    }
    int saved = SaveDC(dc);
    if (saved)
        IntersectClipRect(dc, rect.left, rect.top, rect.right, rect.bottom);
    if (down && saved && (same(id, part) || same(id + 1, part)))
        OffsetRect(&rect, 1, 1);
    th.paint(dc, rect, part);
    if (down) {
        // Keep the press legible even for skins with near-identical artwork.
        BitmapDC shade(dc, 1, 1);
        const auto& area = layout.buttons[i];
        if (shade.dc) {
            PatBlt(shade.dc, 0, 0, 1, 1, BLACKNESS);
            AlphaBlend(dc, area.left, area.top, width(area), height(area), shade.dc, 0, 0, 1, 1,
                       {AC_SRC_OVER, 0, 42, 0});
        }
    }
    if (saved)
        RestoreDC(dc, saved);
}
void trackCaptionLeave(HWND w) {
    TRACKMOUSEEVENT track{sizeof(track), TME_NONCLIENT | TME_LEAVE, w, 0};
    TrackMouseEvent(&track);
}
POINT relative(HWND w, LPARAM lp) {
    RECT r{};
    GetWindowRect(w, &r);
    return {GET_X_LPARAM(lp) - r.left, GET_Y_LPARAM(lp) - r.top};
}
int buttonAt(const Layout& l, POINT pt) {
    for (int i = 0; i < 4; i++)
        if (PtInRect(&l.buttons[i], pt))
            return i;
    return -1;
}
int menuBar(Window& s, Theme& th, const Layout& l, HDC dc, POINT* hit, RECT* hitRect = nullptr) {
    HMENU menu = GetMenu(s.hwnd);
    if (!s.menuOn || !menu)
        return hit ? -1 : l.title.right;
    int x = l.title.right - s.menuRight;
    const int h = s.menuHeight > 0 ? s.menuHeight : l.top;
    for (int i = GetMenuItemCount(menu) - 1; i >= 0; i--) {
        WCHAR str[256]{};
        int len = GetMenuStringW(menu, i, str, 256, MF_BYPOSITION);
        SIZE sz{};
        GetTextExtentPoint32W(dc, str, len, &sz);
        const int y = (l.top - h) / 2 + s.menuY;
        RECT item = {x - sz.cx - 14, y, x, y + h};
        if (item.left < l.title.left)
            break;
        if (hit) {
            if (PtInRect(&item, *hit)) {
                if (hitRect)
                    *hitRect = item;
                return i;
            }
        } else {
            const UINT state = GetMenuState(menu, i, MF_BYPOSITION);
            const bool disabled = !IsWindowEnabled(s.hwnd) || (state & (MF_GRAYED | MF_DISABLED));
            const bool pressed = s.menuPressed == i || (state & MF_HILITE);
            const bool hot = s.menuHot == i;
            const auto old = GetTextColor(dc);
            if (disabled)
                SetTextColor(dc, th.table.colors[43]);
            else if (pressed || hot) {
                th.paint(dc, item, pressed ? 51 : 50);
                SetTextColor(dc, th.table.colors[pressed ? 42 : 41]);
            }
            DrawTextW(dc, str, len, &item, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            SetTextColor(dc, old);
        }
        x = item.left;
    }
    return hit ? -1 : x;
}
HFONT captionTypeface(Window& s, Theme& th, bool tool) {
    const bool inherited = s.title.mode == SKINH_TITLE_INHERIT;
    if (inherited && s.font)
        return s.font;
    const TitleStyle& choice = inherited ? options.title : s.title;
    if (choice.mode == SKINH_TITLE_SKINSHARP)
        return th.bold[tool ? 1 : 0];
    if (s.captionTool != tool)
        s.resetCaption();
    if (s.captionFont)
        return s.captionFont;
    s.captionTool = tool;
    LOGFONTW lf = choice.font;
    if (choice.mode == SKINH_TITLE_SYSTEM) {
        NONCLIENTMETRICSW metrics{sizeof(metrics)};
        auto user = GetModuleHandleW(L"user32.dll");
        using DpiFn = UINT(WINAPI*)(HWND);
        using MetricsFn = BOOL(WINAPI*)(UINT, UINT, PVOID, UINT, UINT);
        static auto dpi = reinterpret_cast<DpiFn>(GetProcAddress(user, "GetDpiForWindow"));
        static auto get = reinterpret_cast<MetricsFn>(GetProcAddress(user, "SystemParametersInfoForDpi"));
        if (!(dpi && get && get(SPI_GETNONCLIENTMETRICS, sizeof(metrics), &metrics, 0, dpi(s.hwnd))) &&
            !SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof(metrics), &metrics, 0))
            return th.normal[tool ? 1 : 0];
        lf = tool ? metrics.lfSmCaptionFont : metrics.lfCaptionFont;
    }
    s.captionFont = CreateFontIndirectW(&lf);
    return s.captionFont;
}
void drawFrame(Window& s, Theme& th, const Layout& l, HDC dc) {
    HWND w = s.hwnd;
    const int W = l.bounds.right, H = l.bounds.bottom;
    if (!dc || W <= 0 || H <= 0)
        return;
    int base = l.group + (s.active ? 0 : 1);
    th.paint(dc, {0, l.top, l.left, H - l.bottom}, base + 2);
    th.paint(dc, {W - l.right, l.top, W, H - l.bottom}, base + 4);
    th.paint(dc, {0, H - l.bottom, W, H}, base + 6);
    MenuStrip(s, th).draw(s, th, l, dc);
    BitmapDC buf(dc, W, l.top);
    if (!buf.dc)
        return;
    FillRect(buf.dc, &l.caption, brush(s, th));
    th.paint(buf.dc, l.caption, base);
    if (l.captioned) {
        WCHAR title[1024]{};
        GetWindowTextW(w, title, 1024);
        if (!IsRectEmpty(&l.icon)) {
            HICON icon = (HICON)SendMessageW(w, WM_GETICON, ICON_SMALL2, 0);
            if (!icon)
                icon = (HICON)SendMessageW(w, WM_GETICON, ICON_SMALL, 0);
            if (!icon)
                icon = (HICON)SendMessageW(w, WM_GETICON, ICON_BIG, 0);
            if (!icon)
                icon = (HICON)GetClassLongPtrW(w, GCLP_HICON);
            if (!icon)
                icon = (HICON)GetClassLongPtrW(w, GCLP_HICONSM);
            if (icon)
                DrawIconEx(buf.dc, l.icon.left, l.icon.top, icon, width(l.icon), height(l.icon), 0, nullptr,
                           DI_NORMAL);
        }
        HFONT font = captionTypeface(s, th, l.tool);
        SelectObject(buf.dc, font ? font : GetStockObject(DEFAULT_GUI_FONT));
        SetBkMode(buf.dc, TRANSPARENT);
        SetTextColor(buf.dc, s.text != CLR_INVALID ? s.text : th.table.colors[(l.tool ? 26 : 24) + !s.active]);
        RECT titleRect = l.title;
        if (s.menuOn)
            titleRect.right = menuBar(s, th, l, buf.dc, nullptr);
        int align = th.table.metrics[l.tool ? 2 : 1];
        DrawTextW(buf.dc, title, -1, &titleRect,
                  DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS |
                      (align == 2   ? DT_RIGHT
                       : align == 1 ? DT_CENTER
                                    : DT_LEFT));
        for (int i = 0; i < 4; ++i)
            drawCaptionButton(s, th, l, buf.dc, i);
    }
    BitBlt(dc, 0, 0, W, l.top, buf.dc, 0, 0, SRCCOPY);
}
void redraw(Window& s, Theme& th, const Layout& l) {
    HDC dc = GetWindowDC(s.hwnd);
    drawFrame(s, th, l, dc);
    ReleaseDC(s.hwnd, dc);
}
// DefWindowProc can paint its own caption *inside* WM_SETTEXT/activation,
// bypassing WM_NCPAINT. Keep WS_BORDER, temporarily mask the native caption
// and sizing frame, then merge back only the bits we actually removed.
LRESULT captionDefault(Window& s, UINT msg, WPARAM wp, LPARAM lp) {
    HWND w = s.hwnd;
    LONG original = style(w);
    LONG mask = original & (WS_DLGFRAME | WS_THICKFRAME);
    if (!IsWindowVisible(w) || !(mask & WS_DLGFRAME) || s.maskingFrame)
        return DefSubclassProc(w, msg, wp, lp);
    s.maskingFrame = true;
    SetWindowLongW(w, GWL_STYLE, original & ~mask);
    LRESULT ret = 0;
    if (!s.destroyed && IsWindow(w))
        ret = DefSubclassProc(w, msg, wp, lp);
    if (!s.destroyed && IsWindow(w))
        SetWindowLongW(w, GWL_STYLE, style(w) | mask);
    s.maskingFrame = false;
    return ret;
}
// Rasterize only the four edge strips. Their transparent runs are cut
// out of the window region, so the client never needs to be read back.
void cutEdge(HRGN region, Theme& th, int index, RECT edge) {
    const auto key = th.table.slices[index].base.key;
    const int W = width(edge), H = height(edge);
    if (!key || W <= 0 || H <= 0 || int64_t(W) * H > 4000000)
        return;
    BITMAPINFO bi{};
    bi.bmiHeader = {sizeof(BITMAPINFOHEADER), W, -H, 1, 32, BI_RGB};
    void* bits{};
    BitmapDC strip;
    if (!strip.select(nullptr, CreateDIBSection(nullptr, &bi, DIB_RGB_COLORS, &bits, nullptr, 0)))
        return;
    const DWORD marker = RGB(GetBValue(key), GetGValue(key), GetRValue(key));
    auto ptr = static_cast<DWORD*>(bits);
    std::fill_n(ptr, W * H, marker);
    if (!th.paint(strip.dc, {0, 0, W, H}, index))
        return;
    GdiFlush();
    HRGN run = CreateRectRgn(0, 0, 0, 0);
    if (!run)
        return;
    for (int y = 0; y < H; y++) {
        const DWORD* row = ptr + y * W;
        int x = 0;
        while (x < W) {
            if ((row[x] & 0xffffff) != marker) {
                ++x;
                continue;
            }
            int begin = x;
            do {
                ++x;
            } while (x < W && (row[x] & 0xffffff) == marker);
            SetRectRgn(run, edge.left + begin, edge.top + y, edge.left + x, edge.top + y + 1);
            CombineRgn(region, region, run, RGN_DIFF);
        }
    }
    DeleteObject(run);
}
void beginSkinFrame(Window& s) {
    const HWND w = s.hwnd;
    s.savedRegion = CreateRectRgn(0, 0, 0, 0);
    if (s.savedRegion && GetWindowRgn(w, s.savedRegion) == ERROR) {
        DeleteObject(s.savedRegion);
        s.savedRegion = nullptr;
    }
    // Some versions of DWM only expose setters for these attributes.
    auto change = [&](DWORD attribute, DWORD& old, DWORD value, DWORD fallback) {
        if (FAILED(DwmGetWindowAttribute(w, attribute, &old, sizeof old)))
            old = fallback;
        return SUCCEEDED(DwmSetWindowAttribute(w, attribute, &value, sizeof value));
    };
    if (s.type == TYPE_MENU) {
        s.savedCorner = change(DWMWA_WINDOW_CORNER_PREFERENCE, s.oldCorner, DWMWCP_DONOTROUND, DWMWCP_DEFAULT);
        s.savedBorder = change(DWMWA_BORDER_COLOR, s.oldBorder, DWMWA_COLOR_NONE, DWMWA_COLOR_DEFAULT);
    }
    s.savedPolicy = change(DWMWA_NCRENDERING_POLICY, s.oldPolicy, DWMNCRP_DISABLED, DWMNCRP_USEWINDOWSTYLE);
}
void endSkinFrame(Window& s) {
    if (!s.destroyed && IsWindow(s.hwnd)) {
        if (s.shaped && SetWindowRgn(s.hwnd, s.savedRegion, FALSE))
            s.savedRegion = nullptr;
        if (s.savedPolicy)
            DwmSetWindowAttribute(s.hwnd, DWMWA_NCRENDERING_POLICY, &s.oldPolicy, sizeof s.oldPolicy);
        if (s.savedCorner)
            DwmSetWindowAttribute(s.hwnd, DWMWA_WINDOW_CORNER_PREFERENCE, &s.oldCorner, sizeof s.oldCorner);
        if (s.savedBorder)
            DwmSetWindowAttribute(s.hwnd, DWMWA_BORDER_COLOR, &s.oldBorder, sizeof s.oldBorder);
    }
    if (s.savedRegion) {
        DeleteObject(s.savedRegion);
        s.savedRegion = nullptr;
    }
    s.shaped = s.savedPolicy = s.savedCorner = s.savedBorder = false;
    s.regionGroup = -1;
    s.regionTheme.reset();
}
void applyShape(Window& s, HRGN region, SIZE size, int group, bool zoom) {
    // SetWindowRgn can synchronously send WM_WINDOWPOSCHANGED again.
    s.regionTheme = current;
    s.regionSize = size;
    s.regionGroup = group;
    s.regionZoom = zoom;
    const bool wasShaped = s.shaped;
    s.shaped = true;
    if (!SetWindowRgn(s.hwnd, region, FALSE)) {
        s.shaped = wasShaped;
        s.regionGroup = -1;
        DeleteObject(region);
    }
}
void shapePopup(Window& s, Theme& th) {
    RECT outer{};
    if (!s.popupFrame || s.destroyed || !GetWindowRect(s.hwnd, &outer) || IsRectEmpty(&outer))
        return;
    const int W = width(outer), H = height(outer);
    if (s.regionGroup == 65 && s.regionSize.cx == W && s.regionSize.cy == H && s.regionTheme.lock().get() == &th)
        return;
    // Even an opaque menu needs an explicit rectangle to override system
    // rounding. Only transparent pixels from the SHE define cutouts.
    HRGN region = CreateRectRgn(0, 0, W, H);
    if (!region)
        return;
    cutEdge(region, th, 65, {0, 0, W, H});
    applyShape(s, region, {W, H}, 65, false);
}
void shapeFrame(Window& s, Theme& th) {
    if (!s.appliedFrame || IsIconic(s.hwnd) || s.destroyed || s.maskingFrame)
        return;
    Layout layout(s.hwnd, th);
    const int W = width(layout.bounds), H = height(layout.bounds);
    if (W <= 0 || H <= 0 || !layout.usable())
        return;
    if (s.regionSize.cx == W && s.regionSize.cy == H && s.regionTheme.lock().get() == &th &&
        s.regionGroup == layout.group && s.regionZoom == layout.zoom)
        return;
    HRGN region = CreateRectRgn(0, 0, W, H);
    if (!region)
        return;
    if (!layout.zoom) {
        cutEdge(region, th, layout.group, layout.caption);
        cutEdge(region, th, layout.group + 2, {0, layout.top, layout.left, H - layout.bottom});
        cutEdge(region, th, layout.group + 4, {W - layout.right, layout.top, W, H - layout.bottom});
        cutEdge(region, th, layout.group + 6, {0, H - layout.bottom, W, H});
    }
    applyShape(s, region, {W, H}, layout.group, layout.zoom);
}
void updateShadow(Window& s) {
    const auto& o = options.aero;
    HWND w = s.hwnd;
    if (!o.active || !IsWindowVisible(w) || IsZoomed(w) || IsIconic(w) || (style(w) & WS_CHILD)) {
        if (s.shadow)
            ShowWindow(s.shadow, SW_HIDE);
        return;
    }
    RECT rc{};
    GetWindowRect(w, &rc);
    int pad = o.size + o.sharp, W = width(rc) + 2 * pad, H = height(rc) + 2 * pad;
    if (W < 1 || H < 1 || int64_t(W) * H > 16000000)
        return;
    if (!s.shadow) {
        s.shadow = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TRANSPARENT,
                                   L"Static", nullptr, WS_POPUP | WS_DISABLED, 0, 0, W, H, nullptr, nullptr,
                                   GetModuleHandleW(nullptr), nullptr);
        if (!s.shadow)
            return;
    }
    BITMAPINFO b{};
    b.bmiHeader = {sizeof(BITMAPINFOHEADER), W, -H, 1, 32, BI_RGB};
    BitmapDC surf;
    void* p{};
    if (!surf.select(nullptr, CreateDIBSection(nullptr, &b, DIB_RGB_COLORS, &p, nullptr, 0)))
        return;
    auto pixels = static_cast<DWORD*>(p);
    for (int y = 0; y < H; y++) {
        int dy = std::max({0, pad - y, y - H + pad + 1});
        for (int x = 0; x < W; x++) {
            if (!dy && x == pad && W > 2 * pad) {
                x = W - pad - 1;
                continue;
            }
            int dx = std::max({0, pad - x, x - W + pad + 1});
            double intensity = std::clamp((pad - std::sqrt(double(dx * dx + dy * dy))) / double(o.size), 0., 1.);
            DWORD a = DWORD(intensity * intensity * o.dark);
            pixels[y * W + x] = (a << 24) | (GetRValue(o.color) * a / 255 << 16) |
                                (GetGValue(o.color) * a / 255 << 8) | (GetBValue(o.color) * a / 255);
        }
    }
    POINT pos{rc.left - pad + o.dx, rc.top - pad + o.dy}, origin{};
    SIZE size{W, H};
    BLENDFUNCTION blend{AC_SRC_OVER, 0, BYTE(o.opacity), AC_SRC_ALPHA};
    UpdateLayeredWindow(s.shadow, nullptr, &pos, &size, surf.dc, &origin, 0, &blend, ULW_ALPHA);
    SetWindowPos(s.shadow, w, 0, 0, 0, 0, SWP_NOACTIVATE | SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW);
}
} // namespace
void configureBuffer(Window& s, bool enabled) {
    if (s.destroyed || s.type != TYPE_WINDOW || !IsWindow(s.hwnd))
        return;
    HWND w = s.hwnd;
    const LONG ex = GetWindowLongW(w, GWL_EXSTYLE);
    const LONG cls = GetClassLongW(w, GCL_STYLE);
    const bool supported = !(style(w) & WS_CHILD) && !(cls & (CS_OWNDC | CS_CLASSDC | CS_PARENTDC)) &&
                           !(ex & (WS_EX_LAYERED | WS_EX_NOREDIRECTIONBITMAP));
    if (enabled && supported) {
        if (!(ex & WS_EX_COMPOSITED)) {
            SetLastError(0);
            s.addedComposite = SetWindowLongW(w, GWL_EXSTYLE, ex | WS_EX_COMPOSITED) != 0 || GetLastError() == 0;
        }
    } else if (s.addedComposite) {
        s.addedComposite = false;
        SetWindowLongW(w, GWL_EXSTYLE, ex & ~WS_EX_COMPOSITED);
    }
}
void refreshTitle(Window& s) {
    s.resetCaption();
    if (s.appliedFrame && !s.destroyed && current && IsWindowVisible(s.hwnd))
        SendMessageW(s.hwnd, WM_NCPAINT, 1, 0);
}
void frameChange(Window& s, bool detach) {
    HWND w = s.hwnd;
    if (s.type == TYPE_MENU) {
        if (detach || !current || !has(*current, 65))
            releasePopup(s);
        if (s.reflowing)
            return;
        s.reflowing = true;
        const auto theme = current;
        const bool skinned = !detach && !s.destroyed && theme && has(*theme, 65);
        if (skinned != s.popupFrame) {
            s.popupFrame = skinned;
            if (skinned)
                beginSkinFrame(s);
            else
                endSkinFrame(s);
        }
        if (skinned)
            shapePopup(s, *theme);
        if (s.destroyed) {
            s.reflowing = false;
            return;
        }
        if (!detach && options.menuAlpha < 255 && !s.savedLayer) {
            s.oldFlags = 0;
            GetLayeredWindowAttributes(w, &s.oldKey, &s.oldAlpha, &s.oldFlags);
            s.savedLayer = true;
        }
        if (detach && s.savedLayer) {
            if (s.oldFlags)
                SetLayeredWindowAttributes(w, s.oldKey, s.oldAlpha, s.oldFlags);
            else
                SkinH_SetWindowAlpha(w, 255);
            s.savedLayer = false;
        } else if (!detach && (s.savedLayer || options.menuAlpha < 255))
            SkinH_SetWindowAlpha(w, options.menuAlpha);
        s.reflowing = false;
        return;
    }
    if (s.type != TYPE_WINDOW || s.reflowing)
        return;
    auto theme = current;
    if (!theme || !Layout(w, *theme).usable())
        detach = true;
    if (detach && !s.appliedFrame)
        return;
    s.reflowing = true;
    configureBuffer(s, !detach && options.buffered);
    RECT client{}, outer{};
    GetClientRect(w, &client);
    GetWindowRect(w, &outer);
    const DWORD st = style(w);
    const bool menu = !(st & WS_CHILD) && GetMenu(w);
    const bool resize = !(st & (WS_CHILD | WS_MAXIMIZE | WS_MINIMIZE)) && (st & WS_CAPTION) == WS_CAPTION &&
                        !IsRectEmpty(&client) && (detach || !s.appliedFrame);
    int cx = width(outer), cy = height(outer);
    if (detach) {
        if (s.pressed >= 0 && GetCapture() == w && !s.destroyed)
            ReleaseCapture();
        s.pressed = -1;
        s.hover = -1;
        s.overPressed = false;
        s.appliedFrame = false;
        if (s.shadow) {
            DestroyWindow(s.shadow);
            s.shadow = nullptr;
        }
        endSkinFrame(s);
        if (!s.destroyed) {
            if (resize && AdjustWindowRectEx(&client, st, menu, GetWindowLongW(w, GWL_EXSTYLE))) {
                cx = width(client) + ((st & WS_VSCROLL) ? GetSystemMetrics(SM_CXVSCROLL) : 0);
                cy = height(client) + ((st & WS_HSCROLL) ? GetSystemMetrics(SM_CYHSCROLL) : 0);
            }
        }
    } else if (!s.appliedFrame) {
        Layout l(w, *theme);
        s.appliedFrame = true;
        beginSkinFrame(s);
        MenuStrip bar(s, *theme);
        if (resize && !bar.fallback()) {
            cx = width(client) + l.left + l.right + ((st & WS_VSCROLL) ? GetSystemMetrics(SM_CXVSCROLL) : 0);
            cy = height(client) + l.top + l.bottom + bar.extent() +
                 ((st & WS_HSCROLL) ? GetSystemMetrics(SM_CYHSCROLL) : 0);
        }
    }
    if (!s.destroyed && IsWindow(w)) {
        UINT flags = SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED | SWP_NOOWNERZORDER;
        if (!resize || (cx == width(outer) && cy == height(outer)))
            flags |= SWP_NOSIZE;
        SetWindowPos(w, nullptr, 0, 0, cx, cy, flags);
        if (!detach && current == theme)
            shapeFrame(s, *theme);
    }
    s.reflowing = false;
}
bool frameMessage(Window& s, Theme& th, UINT msg, WPARAM wp, LPARAM lp, LRESULT& result) {
    HWND w = s.hwnd;
    if (s.type == TYPE_MENU) {
        if (s.reflowing)
            return false;
        if (msg == WM_SHOWWINDOW && wp) {
            // A cached #32768 may have been given a new system region.
            s.regionGroup = -1;
            frameChange(s, false);
        } else if (msg == WM_WINDOWPOSCHANGED || msg == WM_CREATE) {
            if (msg == WM_WINDOWPOSCHANGED && lp &&
                (reinterpret_cast<const WINDOWPOS*>(lp)->flags & SWP_HIDEWINDOW))
                releasePopup(s);
            const bool showing = msg == WM_WINDOWPOSCHANGED && lp &&
                                 (reinterpret_cast<const WINDOWPOS*>(lp)->flags & SWP_SHOWWINDOW);
            result = DefSubclassProc(w, msg, wp, lp);
            if (!s.destroyed && current.get() == &th && find(w).get() == &s &&
                !(msg == WM_CREATE && result == -1)) {
                if (showing)
                    s.regionGroup = -1;
                if (msg == WM_CREATE || showing || (!s.popupFrame && has(th, 65)))
                    frameChange(s, false);
                else
                    shapePopup(s, th);
            }
            return true;
        }
        return false;
    }
    if (msg == WM_SETTINGCHANGE || msg == WM_DPICHANGED || msg == WM_THEMECHANGED) {
        s.resetCaption();
        if (s.appliedFrame)
            RedrawWindow(w, nullptr, nullptr, RDW_INVALIDATE | RDW_FRAME | RDW_NOCHILDREN);
        return false;
    }
    if (s.maskingFrame) {
        if (msg == WM_NCPAINT || msg == WM_STYLECHANGING || msg == WM_STYLECHANGED)
            return true;
        if (msg == WM_NCACTIVATE) {
            s.active = wp != 0;
            result = TRUE;
            return true;
        }
        return false;
    }
    // Windows theme messages WM_NCUAHDRAWCAPTION / WM_NCUAHDRAWFRAME.
    if ((msg == 0x00AE || msg == 0x00AF) && s.appliedFrame)
        return true;
    if (msg == WM_WINDOWPOSCHANGED && !s.suppress) {
        s.suppress = true;
        if (!s.reflowing)
            shapeFrame(s, th);
        if (!s.destroyed)
            updateShadow(s);
        s.suppress = false;
    }
    if (msg == WM_SYSCOMMAND && (wp & 0xfff0) == SC_MOVE && !s.movable)
        return true;
    if (s.pressed >= 0) {
        const int i = s.pressed;
        const bool cancel = msg == WM_CAPTURECHANGED || msg == WM_CANCELMODE || (msg == WM_ENABLE && !wp) ||
                            (msg == WM_ACTIVATE && LOWORD(wp) == WA_INACTIVE) ||
                            (msg == WM_KEYDOWN && wp == VK_ESCAPE);
        const bool up = msg == WM_LBUTTONUP || msg == WM_NCLBUTTONUP;
        const bool move = msg == WM_MOUSEMOVE || msg == WM_NCMOUSEMOVE;
        if (cancel || up || move) {
            Layout layout(w, th);
            POINT pt{};
            if (!cancel) {
                pt = {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
                if (msg == WM_MOUSEMOVE || msg == WM_LBUTTONUP)
                    ClientToScreen(w, &pt);
                RECT outer{};
                GetWindowRect(w, &outer);
                pt.x -= outer.left;
                pt.y -= outer.top;
            }
            const bool captured = GetCapture() == w;
            const bool inside = !cancel && captured && PtInRect(&layout.buttons[i], pt) && available(w, i);
            if (move && captured) {
                if (s.overPressed != inside) {
                    s.overPressed = inside;
                    redraw(s, th, layout);
                }
                return true;
            }
            s.pressed = -1;
            s.overPressed = false;
            s.hover = -1;
            if (captured && msg != WM_CAPTURECHANGED)
                ReleaseCapture();
            if (s.destroyed || find(w).get() != &s || current.get() != &th)
                return true;
            if (up && inside) {
                s.hover = i;
                trackCaptionLeave(w);
            }
            redraw(s, th, layout);
            if (up && inside && !s.destroyed && available(w, i))
                SendMessageW(w, WM_SYSCOMMAND, command(w, i), 0);
            if (up || move || msg == WM_KEYDOWN)
                return true;
        }
    }
    if (s.hover >= 0 && s.pressed < 0 &&
        (msg == WM_MOUSEMOVE || msg == WM_CANCELMODE || msg == WM_CAPTURECHANGED || (msg == WM_ENABLE && !wp))) {
        s.hover = -1;
        if (s.appliedFrame && msg != WM_ENABLE)
            redraw(s, th, Layout(w, th));
    }
    if (msg == WM_ENABLE || msg == WM_STYLECHANGED || msg == WM_EXITMENULOOP || msg == WM_INITMENUPOPUP ||
        msg == WM_MENUSELECT) {
        if (msg == WM_MENUSELECT && (HMENU)lp == GetMenu(w) && HIWORD(wp) != 0xffff && (HIWORD(wp) & MF_POPUP))
            s.menuHot = LOWORD(wp);
        result = DefSubclassProc(w, msg, wp, lp);
        if (msg == WM_EXITMENULOOP) {
            s.menuHot = -1;
            s.menuPressed = -1;
        }
        if (!s.destroyed && current.get() == &th && find(w).get() == &s && !s.reflowing && s.appliedFrame &&
            IsWindowVisible(w)) {
            Layout layout(w, th);
            if (layout.usable())
                redraw(s, th, layout);
        }
        return true;
    }
    if (msg != WM_NCCALCSIZE && msg != WM_NCHITTEST && msg != WM_NCPAINT && msg != WM_NCACTIVATE &&
        msg != WM_NCMOUSEMOVE && msg != WM_NCMOUSELEAVE && msg != WM_NCLBUTTONDOWN && msg != WM_NCLBUTTONDBLCLK &&
        msg != WM_ACTIVATE && msg != WM_SETTEXT && msg != WM_SETICON && msg != WM_PRINT)
        return false;
    Layout l(w, th);
    if (!l.usable())
        return false;
    MenuStrip bar(s, th);
    const bool nativeMenu = bar.fallback();
    if (msg == WM_NCCALCSIZE) {
        RECT& r = *reinterpret_cast<RECT*>(lp);
        const RECT before = r;
        result = DefSubclassProc(w, msg, wp, lp);
        if (s.destroyed || !wp)
            return true;
        if (nativeMenu)
            return true;
        r = before;
        if (style(w) & (WS_VSCROLL | WS_HSCROLL)) {
            if (style(w) & WS_VSCROLL)
                r.right -= GetSystemMetrics(SM_CXVSCROLL);
            if (style(w) & WS_HSCROLL)
                r.bottom -= GetSystemMetrics(SM_CYHSCROLL);
        }
        r.left += l.left;
        r.right -= l.right;
        r.top += l.top + bar.extent();
        r.bottom -= l.bottom;
        r.right = std::max(r.left, r.right);
        r.bottom = std::max(r.top, r.bottom);
        result = 0;
        return true;
    }
    if (msg == WM_PRINT) {
        if (!(lp & PRF_NONCLIENT) || nativeMenu)
            return false;
        HDC dc = (HDC)wp;
        const int saved = SaveDC(dc);
        FillRect(dc, &l.bounds, brush(s, th));
        result = DefSubclassProc(w, msg, wp, lp & ~LPARAM(PRF_NONCLIENT));
        RestoreDC(dc, saved);
        drawFrame(s, th, l, dc);
        return true;
    }
    if (msg == WM_NCPAINT || msg == WM_NCACTIVATE || msg == WM_ACTIVATE || msg == WM_SETTEXT ||
        msg == WM_SETICON) {
        if (msg == WM_NCACTIVATE)
            s.active = wp != 0;
        if (msg == WM_ACTIVATE)
            s.active = LOWORD(wp) != WA_INACTIVE;
        if ((msg == WM_ACTIVATE || msg == WM_NCACTIVATE) && !s.active)
            s.hover = -1;
        if (msg != WM_NCPAINT || nativeMenu)
            result = captionDefault(s, msg, wp, msg == WM_NCACTIVATE ? -1 : lp);
        if (!s.destroyed && find(w).get() == &s && current.get() == &th) {
            redraw(s, th, Layout(w, th));
            if (style(w) & (WS_HSCROLL | WS_VSCROLL))
                scrollChrome(s, th);
        }
        return true;
    }
    if (msg == WM_NCMOUSELEAVE) {
        if (s.pressed >= 0)
            return true;
        s.hover = -1;
        s.menuHot = -1;
        redraw(s, th, l);
        return false;
    }
    POINT pt = relative(w, lp);
    int i = buttonAt(l, pt), entry = bar.hit(l, pt);
    RECT item = entry >= 0 ? bar.item(l, entry) : RECT{};
    if (i < 0 && s.menuOn && GetMenu(w) && PtInRect(&l.caption, pt)) {
        HDC dc = GetWindowDC(w);
        if (dc) {
            HFONT face = captionTypeface(s, th, l.tool);
            HGDIOBJ old = SelectObject(dc, face ? face : GetStockObject(DEFAULT_GUI_FONT));
            entry = menuBar(s, th, l, dc, &pt, &item);
            SelectObject(dc, old);
            ReleaseDC(w, dc);
        }
    }
    if (msg == WM_NCMOUSEMOVE) {
        if (i != s.hover || entry != s.menuHot) {
            s.hover = i;
            s.menuHot = entry;
            redraw(s, th, l);
        }
        trackCaptionLeave(w);
        return i >= 0 || entry >= 0;
    }
    if (entry >= 0) {
        if (msg == WM_NCHITTEST) {
            result = HTMENU;
            return true;
        }
        HMENU menu = GetMenu(w);
        if (!IsWindowEnabled(w) ||
            GetMenuState(menu, entry, MF_BYPOSITION) & (MF_GRAYED | MF_DISABLED | MF_SEPARATOR))
            return true;
        s.menuPressed = entry;
        redraw(s, th, l);
        if (s.destroyed || !IsMenu(menu))
            return true;
        HMENU sub = GetSubMenu(menu, entry);
        if (sub) {
            RECT outer{};
            GetWindowRect(w, &outer);
            OffsetRect(&item, outer.left, outer.top);
            TPMPARAMS params{sizeof(params), item};
            TrackPopupMenuEx(sub, TPM_LEFTALIGN | TPM_TOPALIGN | TPM_VERTICAL, item.left, item.bottom, w, &params);
        } else {
            MENUINFO info{sizeof(info), MIM_STYLE};
            UINT id = GetMenuItemID(menu, entry);
            if (GetMenuInfo(menu, &info) && (info.dwStyle & MNS_NOTIFYBYPOS))
                SendMessageW(w, WM_MENUCOMMAND, entry, (LPARAM)menu);
            else if (id != UINT(-1))
                SendMessageW(w, WM_COMMAND, MAKEWPARAM(id, 0), 0);
        }
        s.menuPressed = -1;
        s.menuHot = -1;
        if (!s.destroyed && find(w).get() == &s && current.get() == &th)
            redraw(s, th, Layout(w, th));
        return true;
    }
    if (msg == WM_NCLBUTTONDOWN || msg == WM_NCLBUTTONDBLCLK) {
        if (i < 0)
            return false;
        if (available(w, i)) {
            SetCapture(w);
            if (!s.destroyed && GetCapture() == w && find(w).get() == &s) {
                s.pressed = i;
                s.hover = i;
                s.overPressed = true;
                redraw(s, th, l);
                GdiFlush();
            }
        }
        return true;
    }
    if (i >= 0) {
        result = available(w, i) ? hits[i] : HTBORDER;
        return true;
    }
    if (PtInRect(&l.icon, pt)) {
        result = HTSYSMENU;
        return true;
    }
    if ((style(w) & WS_THICKFRAME) && !l.zoom) {
        const bool left = pt.x < l.left, right = pt.x >= l.bounds.right - l.right;
        const bool top = pt.y < 4, bottom = pt.y >= l.bounds.bottom - l.bottom;
        if (left || right || top || bottom) {
            result = top      ? (left    ? HTTOPLEFT
                                 : right ? HTTOPRIGHT
                                         : HTTOP)
                     : bottom ? (left    ? HTBOTTOMLEFT
                                 : right ? HTBOTTOMRIGHT
                                         : HTBOTTOM)
                     : left   ? HTLEFT
                              : HTRIGHT;
            return true;
        }
    }
    if (PtInRect(&l.caption, pt)) {
        result = s.movable ? HTCAPTION : HTCLIENT;
        return true;
    }
    if (!nativeMenu && !(style(w) & (WS_HSCROLL | WS_VSCROLL)) && PtInRect(&l.bounds, pt)) {
        result = HTCLIENT;
        return true;
    }
    return false;
}
} // namespace pro
