#include "Controls.h"
#include <cwchar>

namespace pro {
// Native menus send owner-draw notifications to the application window,
// not to #32768. Keep separate entries for each level of a cascading menu.
struct PopupState {
    struct Row {
        ULONG_PTR original{};
        HBITMAP bitmap{};
        std::wstring label;
        UINT position{};
        bool attached{};
    };
    HWND hwnd{}, owner{};
    HMENU menu{};
    bool systemMenu{};
    std::vector<Row> rows;

    // Compare against our own storage before interpreting any itemData.
    Row* lookup(ULONG_PTR data) {
        const ULONG_PTR offset = data - reinterpret_cast<ULONG_PTR>(rows.data());
        if (offset >= rows.size() * sizeof(Row) || offset % sizeof(Row))
            return nullptr;
        auto& row = rows[offset / sizeof(Row)];
        return row.attached ? &row : nullptr;
    }
};
namespace {
thread_local std::vector<std::shared_ptr<PopupState>> activeMenus;
std::shared_ptr<PopupState> popupFor(HMENU menu) {
    for (const auto& p : activeMenus)
        if (p->menu == menu)
            return p;
    return {};
}
using Row = PopupState::Row;
int metric(const Theme& th, int i, int fallback, int min = 0) {
    const int value = th.table.metrics[i];
    return value >= min && value <= 512 ? value : fallback;
}
bool readItem(HMENU menu, UINT position, MENUITEMINFOW& mi) {
    mi = {sizeof(mi)};
    mi.fMask = MIIM_STATE | MIIM_SUBMENU | MIIM_FTYPE | MIIM_BITMAP | MIIM_CHECKMARKS | MIIM_DATA | MIIM_ID;
    return GetMenuItemInfoW(menu, position, TRUE, &mi) != FALSE;
}
bool itemRect(HWND w, HMENU menu, UINT pos, RECT& box) {
    return GetMenuItemRect(w, menu, pos, &box) || GetMenuItemRect(nullptr, menu, pos, &box);
}
HFONT menuFont(Theme& th, bool bold) {
    auto font = bold ? th.bold[3] : th.normal[3];
    return font ? font : (HFONT)GetStockObject(DEFAULT_GUI_FONT);
}
bool specialBitmap(HBITMAP image) {
    return image && (image == HBMMENU_CALLBACK || reinterpret_cast<ULONG_PTR>(image) <= 11);
}
// USER32 encodes the four stock system-menu icons as small integer
// HBMMENU_POPUP_* values. The item still has a regular localized caption.
UINT popupCommand(HBITMAP bitmap) {
    if (bitmap == HBMMENU_POPUP_RESTORE)
        return SC_RESTORE;
    if (bitmap == HBMMENU_POPUP_MINIMIZE)
        return SC_MINIMIZE;
    if (bitmap == HBMMENU_POPUP_MAXIMIZE)
        return SC_MAXIMIZE;
    if (bitmap == HBMMENU_POPUP_CLOSE)
        return SC_CLOSE;
    return 0;
}
bool canDrawRow(const MENUITEMINFOW& mi) {
    if (mi.fType & MFT_OWNERDRAW)
        return false;
    return popupCommand(mi.hbmpItem) || (!(mi.fType & MFT_BITMAP) && !specialBitmap(mi.hbmpItem));
}
void drawSystemGlyph(HDC dc, RECT box, UINT command, COLORREF color) {
    const int side = std::min({width(box) - 4, height(box) - 4, std::clamp(height(box) / 2, 9, 16)});
    if (side < 6)
        return;
    const int x = (box.left + box.right - side) / 2, y = (box.top + box.bottom - side) / 2;
    HBRUSH ink = (HBRUSH)GetStockObject(DC_BRUSH);
    SetDCBrushColor(dc, color);
    auto line = [&](int left, int top, int right, int bottom) {
        const RECT r{x + left, y + top, x + right, y + bottom};
        FillRect(dc, &r, ink);
    };
    if (command == SC_CLOSE) {
        for (int i = 1; i < side - 1; ++i) {
            line(i, i, i + 2, i + 1);
            line(side - i - 1, i, side - i + 1, i + 1);
        }
    } else if (command == SC_MINIMIZE) {
        line(0, side - 2, side - 2, side);
    } else if (command == SC_MAXIMIZE) {
        const RECT frame{x, y, x + side, y + side};
        FrameRect(dc, &frame, ink);
        line(0, 1, side, 2);
    } else if (command == SC_RESTORE) {
        const int d = std::max(2, side / 4);
        line(d, 0, side, 2);
        line(d, 2, d + 1, d);
        line(side - 1, 2, side, side - d);
        line(side - d, side - d - 1, side, side - d);
        const RECT front{x, y + d, x + side - d, y + side};
        FrameRect(dc, &front, ink);
        line(0, d + 1, side - d, d + 2);
    }
}

// WM_MEASUREITEM and both painting paths must agree on the space taken
// by the icon, the mnemonic-bearing label and the right-aligned shortcut.
struct MenuText {
    const WCHAR* label;
    const WCHAR* shortcut{};
    int length{}, left{}, right{}, gap{}, labelWidth{}, keyWidth{}, lineHeight{};

    MenuText(Theme& th, HDC dc, const MENUITEMINFOW& mi, const WCHAR* caption, bool system) : label(caption) {
        auto separator = wcspbrk(label, L"\t\b\a");
        length = separator ? int(separator - label) : lstrlenW(label);
        if (separator)
            shortcut = separator + 1;
        auto measure = [&](const WCHAR* value, int count, UINT style) {
            RECT extent{};
            DrawTextW(dc, value, count, &extent, DT_CALCRECT | DT_SINGLELINE | style);
            lineHeight = std::max(lineHeight, height(extent));
            return width(extent);
        };
        labelWidth = measure(label, length, 0);
        if (shortcut && *shortcut) {
            keyWidth = measure(shortcut, -1, DT_NOPREFIX);
            gap = std::max(12, lineHeight);
        }
        left = metric(th, 11, 22);
        if (system)
            left = std::max(left, std::clamp(lineHeight + 6, 20, 48));
        right = mi.hSubMenu ? metric(th, 9, 5) + std::max(8, th.table.slices[296].base.w) + 2 : 6;
    }
    int requiredWidth() const { return left + labelWidth + gap + keyWidth + right; }
    void draw(HDC dc, RECT box) const {
        box.left += left;
        box.right -= right;
        if (IsRectEmpty(&box))
            return;
        constexpr UINT flags = DT_SINGLELINE | DT_VCENTER;
        if (keyWidth && width(box) > keyWidth + gap) {
            RECT key = box;
            key.left = key.right - keyWidth;
            DrawTextW(dc, shortcut, -1, &key, flags | DT_RIGHT | DT_NOPREFIX);
            box.right = key.left - gap;
        }
        DrawTextW(dc, label, length, &box, flags | DT_END_ELLIPSIS);
    }
};
bool drawImage(HDC dc, HBITMAP image, const RECT& box) {
    BITMAP info{};
    if (!image || specialBitmap(image) || !GetObjectW(image, sizeof info, &info))
        return false;
    HDC src = CreateCompatibleDC(dc);
    if (!src)
        return false;
    auto previous = SelectObject(src, image);
    const int size = std::min({16, width(box), height(box)});
    const int x = (box.left + box.right - size) / 2, y = (box.top + box.bottom - size) / 2;
    bool ok = false;
    if (previous && size > 0) {
        if (info.bmBitsPixel == 32 && info.bmBits)
            ok = AlphaBlend(dc, x, y, size, size, src, 0, 0, info.bmWidth, info.bmHeight,
                            {AC_SRC_OVER, 0, 255, AC_SRC_ALPHA}) != FALSE;
        if (!ok)
            ok = TransparentBlt(dc, x, y, size, size, src, 0, 0, info.bmWidth, info.bmHeight, RGB(255, 1, 255)) !=
                 FALSE;
    }
    if (previous)
        SelectObject(src, previous);
    DeleteDC(src);
    return ok;
}
void drawMark(HDC dc, const RECT& box, COLORREF color, bool radio) {
    const int x = (box.left + box.right) / 2, y = (box.top + box.bottom) / 2;
    for (int i = -4; i <= 4; ++i) {
        if (radio) {
            for (int j = -3; j <= 3; ++j)
                if (i * i + j * j <= 10)
                    SetPixelV(dc, x + i, y + j, color);
        } else {
            int v = i < -1 ? i + 3 : 1 - i;
            SetPixelV(dc, x + i, y + v, color);
            SetPixelV(dc, x + i, y + v + 1, color);
        }
    }
}
void drawArrow(HDC dc, Theme& th, RECT box, COLORREF color, bool disabled, bool selected) {
    const int index = 296 + (disabled ? 3 : selected ? 1 : 0);
    const int slot = has(th, index) ? index : 296;
    const auto& img = th.table.slices[slot].base;
    const int right = box.right - metric(th, 9, 5);
    const int middle = (box.top + box.bottom) / 2;
    if (img.present() && img.w <= width(box) && img.h <= height(box)) {
        const int top = middle - img.h / 2;
        th.paint(dc, {right - img.w, top, right, top + img.h}, slot);
        return;
    }
    for (int i = 0; i < 4; ++i)
        for (int j = i - 3; j <= 3 - i; ++j)
            SetPixelV(dc, right - 6 + i, middle + j, color);
}
void rowBackground(Theme& th, HDC dc, RECT box, const MENUITEMINFOW& mi) {
    if (mi.fType & MFT_SEPARATOR) {
        box.left += metric(th, 12, 0);
        const int h = std::max(1, th.table.slices[66].base.h);
        box.top += height(box) / 2 - h / 2;
        box.bottom = box.top + h;
        if (!th.paint(dc, box, 66))
            FillRect(dc, &box, GetSysColorBrush(COLOR_3DSHADOW));
    } else if ((mi.fState & (MFS_HILITE | MFS_DISABLED)) == MFS_HILITE) {
        if (!th.paint(dc, box, 68))
            FillRect(dc, &box, GetSysColorBrush(COLOR_HIGHLIGHT));
    }
}
// Use the same renderer for an individual selection change and a full repaint.
void drawRow(Theme& th, HDC dc, RECT box, const MENUITEMINFOW& mi, const WCHAR* label, HBITMAP bitmap,
             bool systemMenu) {
    const int saved = SaveDC(dc);
    if (!saved)
        return;
    IntersectClipRect(dc, box.left, box.top, box.right, box.bottom);
    rowBackground(th, dc, box, mi);
    if (!(mi.fType & MFT_SEPARATOR)) {
        const bool grey = (mi.fState & MFS_DISABLED) != 0;
        const bool hot = (mi.fState & MFS_HILITE) != 0 && !grey;
        const COLORREF color = th.table.colors[grey ? 39 : hot ? 37 : 36];
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, color);
        SelectObject(dc, menuFont(th, (mi.fState & MFS_DEFAULT) != 0));
        const auto command = popupCommand(bitmap);
        MenuText text(th, dc, mi, label, systemMenu || command);
        const RECT gutter{box.left, box.top, box.left + text.left, box.bottom};
        const bool checked = (mi.fState & MFS_CHECKED) != 0;
        HBITMAP mark = checked ? mi.hbmpChecked : mi.hbmpUnchecked;
        if (!drawImage(dc, mark, gutter)) {
            if (checked)
                drawMark(dc, gutter, color, (mi.fType & MFT_RADIOCHECK) != 0);
            else if (command || (systemMenu && !bitmap))
                drawSystemGlyph(dc, gutter, command ? command : mi.wID, color);
            else
                drawImage(dc, bitmap, gutter);
        }
        if (mi.hSubMenu)
            drawArrow(dc, th, box, color, grey, hot);
        text.draw(dc, box);
    }
    RestoreDC(dc, saved);
}
void restoreRows(const std::shared_ptr<PopupState>& state) {
    // The host can insert, remove or reorder rows while tracking the menu.
    // Only restore a row that still holds our identity, preserving state changes.
    const int count = GetMenuItemCount(state->menu);
    for (int i = 0; i < count; ++i) {
        MENUITEMINFOW mi{sizeof(mi)};
        if (!readItem(state->menu, i, mi))
            continue;
        Row* row = state->lookup(mi.dwItemData);
        if (!row)
            continue;
        mi.fMask = MIIM_FTYPE | MIIM_DATA;
        mi.fType &= ~MFT_OWNERDRAW;
        mi.dwItemData = row->original;
        if (row->bitmap && !mi.hbmpItem) {
            mi.fMask |= MIIM_BITMAP;
            mi.hbmpItem = row->bitmap;
        }
        SetMenuItemInfoW(state->menu, i, TRUE, &mi);
    }
}
} // namespace
void releasePopup(Window& s, HMENU specific) {
    for (size_t i = activeMenus.size(); i;) {
        auto state = activeMenus[--i];
        if ((state->hwnd != s.hwnd && state->owner != s.hwnd) || (specific && state->menu != specific))
            continue;
        activeMenus.erase(activeMenus.begin() + i);
        restoreRows(state);
    }
}
void preparePopup(Window& s, HMENU fromOwner, bool systemMenu) {
    HMENU menu = fromOwner ? fromOwner : (HMENU)SendMessageW(s.hwnd, MN_GETHMENU, 0, 0);
    if (s.destroyed || !current || !has(*current, 65) || find(s.hwnd).get() != &s || !IsMenu(menu))
        return;
    if (auto existing = popupFor(menu)) {
        existing->systemMenu |= systemMenu;
        if (fromOwner)
            existing->owner = s.hwnd;
        else
            existing->hwnd = s.hwnd;
        return;
    }
    if (!fromOwner)
        releasePopup(s);
    const int count = GetMenuItemCount(menu);
    if (count <= 0 || count > 2048)
        return;
    auto state = std::make_shared<PopupState>();
    if (fromOwner)
        state->owner = s.hwnd;
    else
        state->hwnd = s.hwnd;
    state->menu = menu;
    state->systemMenu = systemMenu;
    state->rows.resize(count);
    // Allocate and capture all strings before exposing any owner-draw tokens.
    for (int i = 0; i < count; ++i) {
        MENUITEMINFOW mi{sizeof(mi)};
        mi.fMask = MIIM_STRING | MIIM_FTYPE | MIIM_BITMAP | MIIM_DATA;
        if (!GetMenuItemInfoW(menu, i, TRUE, &mi) || !canDrawRow(mi) || mi.cch > 32767)
            continue;
        auto& row = state->rows[i];
        row.label.resize(mi.cch + 1);
        mi.dwTypeData = row.label.data();
        mi.cch = UINT(row.label.size());
        if (!GetMenuItemInfoW(menu, i, TRUE, &mi))
            continue;
        row.label.resize(mi.cch);
        if (popupCommand(mi.hbmpItem))
            state->systemMenu = true;
        row.original = mi.dwItemData;
        row.bitmap = mi.hbmpItem;
        row.position = i;
        row.attached = true;
    }
    activeMenus.push_back(state);
    for (auto& row : state->rows) {
        if (!row.attached)
            continue;
        MENUITEMINFOW mi{sizeof(mi)};
        if (!readItem(menu, row.position, mi) || mi.dwItemData != row.original || (mi.fType & MFT_OWNERDRAW)) {
            row.attached = false;
            continue;
        }
        mi.fMask = MIIM_FTYPE | MIIM_DATA | MIIM_BITMAP;
        mi.fType |= MFT_OWNERDRAW;
        mi.dwItemData = reinterpret_cast<ULONG_PTR>(&row);
        mi.hbmpItem = nullptr;
        row.attached = SetMenuItemInfoW(menu, row.position, TRUE, &mi) != FALSE;
    }
}

bool popupOwnerMessage(HWND owner, Theme& th, UINT msg, WPARAM wp, LPARAM lp, LRESULT& result) {
    if (activeMenus.empty() || !lp)
        return false;
    if (msg == WM_MENUCHAR) {
        // USER32 delegates mnemonic lookup for owner-drawn items.
        for (const auto& p : activeMenus) {
            if (p->menu != (HMENU)lp)
                continue;
            int selected = -1, first = -1, next = -1, matches = 0;
            const WCHAR key = WCHAR(LOWORD(wp));
            for (const auto& row : p->rows) {
                MENUITEMINFOW mi{};
                if (!row.attached || !readItem(p->menu, row.position, mi) || (mi.fState & MFS_DISABLED))
                    continue;
                if (mi.fState & MFS_HILITE)
                    selected = int(row.position);
                for (const auto* c = row.label.c_str(); *c && *c != L'\t'; ++c) {
                    if (*c != L'&' || !c[1])
                        continue;
                    if (*++c == L'&' || CompareStringOrdinal(c, 1, &key, 1, TRUE) != CSTR_EQUAL)
                        continue;
                    if (first < 0)
                        first = int(row.position);
                    if (selected >= 0 && int(row.position) > selected && next < 0)
                        next = int(row.position);
                    ++matches;
                    break;
                }
            }
            if (!matches)
                return false;
            result = MAKELRESULT(next >= 0 ? next : first, matches > 1 ? MNC_SELECT : MNC_EXECUTE);
            return true;
        }
        return false;
    }
    if (wp || (msg != WM_MEASUREITEM && msg != WM_DRAWITEM))
        return false;
    auto measure = msg == WM_MEASUREITEM ? reinterpret_cast<MEASUREITEMSTRUCT*>(lp) : nullptr;
    auto draw = msg == WM_DRAWITEM ? reinterpret_cast<DRAWITEMSTRUCT*>(lp) : nullptr;
    if ((measure ? measure->CtlType : draw->CtlType) != ODT_MENU)
        return false;
    const ULONG_PTR token = measure ? measure->itemData : draw->itemData;
    for (const auto& p : activeMenus) {
        auto row = p->lookup(token);
        if (!row || (draw && (HMENU)draw->hwndItem != p->menu))
            continue;
        MENUITEMINFOW mi{};
        if (!readItem(p->menu, row->position, mi) || mi.dwItemData != token) {
            const int count = GetMenuItemCount(p->menu);
            int i = 0;
            for (; i < count; ++i)
                if (readItem(p->menu, i, mi) && mi.dwItemData == token)
                    break;
            if (i >= count)
                return false;
            row->position = i;
        }
        if (measure) {
            HDC dc = GetDC(owner);
            if (!dc)
                return false;
            auto previous = SelectObject(dc, menuFont(th, (mi.fState & MFS_DEFAULT) != 0));
            MenuText text(th, dc, mi, row->label.c_str(), p->systemMenu);
            SelectObject(dc, previous);
            ReleaseDC(owner, dc);
            measure->itemWidth = UINT(std::clamp(text.requiredWidth(), 1, 65535));
            measure->itemHeight = (mi.fType & MFT_SEPARATOR) ? metric(th, 8, 10, 1)
                                                             : std::max(metric(th, 7, 22, 1), text.lineHeight + 4);
        } else {
            const RECT& r = draw->rcItem;
            const int W = width(r), H = height(r);
            if (!draw->hDC || W <= 0 || H <= 0)
                return false;
            if (draw->itemState & ODS_SELECTED)
                mi.fState |= MFS_HILITE;
            else
                mi.fState &= ~MFS_HILITE;
            if (draw->itemState & (ODS_DISABLED | ODS_GRAYED))
                mi.fState |= MFS_DISABLED;
            BitmapDC canvas(draw->hDC, W, H);
            if (!canvas.dc)
                return false;
            RECT bounds{}, item{}, local{0, 0, W, H};
            FillRect(canvas.dc, &local, th.background);
            if (p->hwnd && GetWindowRect(p->hwnd, &bounds) && itemRect(p->hwnd, p->menu, row->position, item))
                OffsetRect(&bounds, -item.left, -item.top);
            else
                bounds = local;
            th.paint(canvas.dc, bounds, 65);
            drawRow(th, canvas.dc, local, mi, row->label.c_str(), row->bitmap, p->systemMenu);
            BitBlt(draw->hDC, r.left, r.top, W, H, canvas.dc, 0, 0, SRCCOPY);
        }
        result = TRUE;
        return true;
    }
    return false;
}
bool popup(Window& s, Theme& theme, HDC out, PopupArea area, bool nativeRowsReady) {
    const auto w = s.hwnd;
    if (!out || s.paintingPopup || s.destroyed || !has(theme, 65))
        return false;
    struct PaintScope {
        bool& active;
        explicit PaintScope(bool& value) : active(value) { active = true; }
        ~PaintScope() { active = false; }
    } painting(s.paintingPopup);
    RECT screen{}, client{};
    if (!GetWindowRect(w, &screen) || !GetClientRect(w, &client) || IsRectEmpty(&screen))
        return false;
    MapWindowPoints(w, nullptr, reinterpret_cast<POINT*>(&client), 2);
    OffsetRect(&client, -screen.left, -screen.top);
    RECT bounds{0, 0, width(screen), height(screen)};
    if (!IntersectRect(&client, &client, &bounds))
        return false;
    BitmapDC mem(out, width(bounds), height(bounds));
    if (!mem.dc)
        return false;
    auto dc = mem.dc;
    FillRect(dc, &bounds, brush(s, theme));
    if (!theme.paint(dc, bounds, 65))
        return false;
    auto paintBorder = [&]() {
        const int saved = SaveDC(out);
        if (!saved)
            return false;
        ExcludeClipRect(out, client.left, client.top, client.right, client.bottom);
        const bool ok = BitBlt(out, 0, 0, width(bounds), height(bounds), dc, 0, 0, SRCCOPY) != FALSE;
        RestoreDC(out, saved);
        return ok;
    };
    if (area == PopupArea::Border)
        return paintBorder();
    HMENU menu = (HMENU)SendMessageW(w, MN_GETHMENU, 0, 0);
    if (s.destroyed)
        return false;
    const int count = IsMenu(menu) ? GetMenuItemCount(menu) : 0;
    if (count < 1 || count > 2048)
        return nativeRowsReady && area == PopupArea::Window && paintBorder();
    SetBkMode(dc, TRANSPARENT);
    const int savedCanvas = SaveDC(dc);
    if (!savedCanvas)
        return false;
    IntersectClipRect(dc, client.left, client.top, client.right, client.bottom);
    const int dx = area == PopupArea::Client ? -client.left : 0;
    const int dy = area == PopupArea::Client ? -client.top : 0;
    auto state = popupFor(menu);
    if (state)
        state->hwnd = w;
    // Query the popup HWND as SkinSharp does. A null HWND alone can fail for
    // edit context menus and leave the entire menu in the native renderer.
    for (int i = 0; i < count; ++i) {
        MENUITEMINFOW mi{};
        WCHAR label[2048]{};
        RECT item{};
        if (!readItem(menu, i, mi) || !itemRect(w, menu, i, item))
            return nativeRowsReady && area == PopupArea::Window && paintBorder();
        OffsetRect(&item, -screen.left, -screen.top);
        RECT clip{};
        if (!IntersectRect(&clip, &client, &item))
            continue;
        auto row = state ? state->lookup(mi.dwItemData) : nullptr;
        if (row || canDrawRow(mi)) {
            if (!row)
                GetMenuStringW(menu, i, label, int(std::size(label)), MF_BYPOSITION);
            drawRow(theme, dc, item, mi, row ? row->label.c_str() : label, row ? row->bitmap : mi.hbmpItem,
                    state && state->systemMenu);
            continue;
        }
        // Preserve the content of host-drawn items, but replace the solid
        // background (including selection) with the corresponding SHE artwork.
        if (!nativeRowsReady)
            return false;
        const int x = clip.left + dx, y = clip.top + dy, W = width(clip), H = height(clip);
        if (state && state->systemMenu) {
            // An application can add its own owner-drawn commands to the
            // system menu. Preserve those rows verbatim, including text AA.
            if (!BitBlt(dc, clip.left, clip.top, W, H, out, x, y, SRCCOPY))
                return false;
            continue;
        }
        rowBackground(theme, dc, item, mi);
        const COLORREF key = GetPixel(out, x + std::max(0, W - 5), y + std::max(0, H - 5));
        if (key == CLR_INVALID || !TransparentBlt(dc, clip.left, clip.top, W, H, out, x, y, W, H, key))
            BitBlt(dc, clip.left, clip.top, W, H, out, x, y, SRCCOPY);
    }
    RestoreDC(dc, savedCanvas);
    if (client.top > 10) {
        theme.paint(dc, {client.left, client.left, client.right, client.top}, 116);
        theme.paint(dc, {client.left, client.bottom, client.right, bounds.bottom - client.left}, 120);
    }
    const RECT& src = area == PopupArea::Client ? client : bounds;
    return BitBlt(out, src.left + dx, src.top + dy, width(src), height(src), dc, src.left, src.top, SRCCOPY) !=
           FALSE;
}
} // namespace pro
