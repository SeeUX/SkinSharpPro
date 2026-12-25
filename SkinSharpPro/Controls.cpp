#include "Controls.h"

namespace pro {
namespace {
int send(HWND w, UINT msg, WPARAM wp = 0, LPARAM lp = 0) {
    return int(SendMessageW(w, msg, wp, lp));
}
void text(HDC dc, RECT r, const WCHAR* str, UINT flags = DT_CENTER | DT_VCENTER | DT_SINGLELINE) {
    DrawTextW(dc, str, -1, &r, flags | DT_END_ELLIPSIS);
}
void controlFont(Window& s, Theme& th, HDC dc) {
    int index = s.type == TYPE_PUSHBUTTON ? 4 : s.type == TYPE_CHECKBOX ? 5 : s.type == TYPE_RADIOBUTTON ? 6 : 3;
    HFONT font = s.font;
    const bool pushLike = (s.type == TYPE_CHECKBOX || s.type == TYPE_RADIOBUTTON) && (style(s.hwnd) & BS_PUSHLIKE);
    if (!font && (s.type == TYPE_PUSHBUTTON || pushLike))
        font = (HFONT)SendMessageW(s.hwnd, WM_GETFONT, 0, 0);
    if (!font)
        font = th.normal[index];
    if (!font)
        font = (HFONT)SendMessageW(s.hwnd, WM_GETFONT, 0, 0);
    SelectObject(dc, font ? font : GetStockObject(DEFAULT_GUI_FONT));
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, s.text != CLR_INVALID ? s.text : th.table.colors[IsWindowEnabled(s.hwnd) ? 5 : 9]);
}
// SimSun and Microsoft YaHei have different vertical bearings, even at
// the same nominal height. Measure the ink using the selected font and
// exactly the same wrapping, ellipsis and mnemonic rules as the final draw.
bool buttonInk(Window& s, HDC dc, const RECT& box, const WCHAR* label, UINT flags, RECT& ink) {
    const int W = width(box), H = height(box);
    if (!*label || W <= 0 || H <= 0 || int64_t(W) * H > 4000000)
        return false;
    const auto font = (HFONT)GetCurrentObject(dc, OBJ_FONT);
    LOGFONTW face{};
    if (!font || !GetObjectW(font, sizeof face, &face))
        return false;
    const auto& cached = s.buttonInk;
    if (cached && cached->font == font && cached->flags == flags && cached->size.cx == W && cached->size.cy == H &&
        !memcmp(&cached->face, &face, sizeof face) && cached->label == label) {
        ink = cached->bounds;
        return !IsRectEmpty(&ink);
    }
    BITMAPINFO bi{};
    bi.bmiHeader = {sizeof(BITMAPINFOHEADER), W, -H, 1, 32, BI_RGB};
    void* bits{};
    BitmapDC mask;
    if (!mask.select(dc, CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0)))
        return false;
    auto pixels = static_cast<DWORD*>(bits);
    std::fill_n(pixels, W * H, 0u);
    SelectObject(mask.dc, font);
    SetBkMode(mask.dc, TRANSPARENT);
    SetTextColor(mask.dc, RGB(255, 255, 255));
    text(mask.dc, {0, 0, W, H}, label, flags);
    GdiFlush();
    ink = {W, H, 0, 0};
    for (LONG y = 0; y < H; ++y)
        for (LONG x = 0; x < W; ++x) {
            // Ignore very faint subpixel fringes.
            if (!(pixels[y * W + x] & 0xe0e0e0))
                continue;
            ink.left = std::min(ink.left, x);
            ink.right = std::max(ink.right, x + 1);
            ink.top = std::min(ink.top, y);
            ink.bottom = std::max(ink.bottom, y + 1);
        }
    try {
        s.buttonInk = std::make_unique<ButtonInk>(ButtonInk{font, face, {W, H}, flags, label, ink});
    } catch (const std::bad_alloc&) {
        // The measurement is usable without retaining a copy.
    }
    return !IsRectEmpty(&ink);
}
void button(Window& s, Theme& th, HDC dc, RECT r) {
    HWND w = s.hwnd;
    const int st = style(w);
    const int state = send(w, BM_GETSTATE);
    const bool down = (state & BST_PUSHED) || s.down, enabled = IsWindowEnabled(w) != FALSE;
    const bool focus = GetFocus() == w;
    const bool push = s.type == TYPE_PUSHBUTTON || (st & BS_PUSHLIKE);
    const bool checked = state & BST_CHECKED;
    const int check = state & 3;
    WCHAR label[2048]{};
    GetWindowTextW(w, label, 2048);
    if (s.type == TYPE_GROUPBOX) {
        SIZE sz{};
        GetTextExtentPoint32W(dc, label, lstrlenW(label), &sz);
        RECT box = r;
        box.top += sz.cy / 2;
        int slot = enabled ? 103 : 104;
        if (!th.paint(dc, box, slot))
            FrameRect(dc, &box, GetSysColorBrush(COLOR_3DSHADOW));
        RECT title = {r.left + 8, r.top, r.left + sz.cx + 16, r.top + sz.cy};
        FillRect(dc, &title, brush(s, th));
        text(dc, title, label);
        return;
    }
    if (push) {
        int id = !enabled ? 75 : (down || checked) ? 74 : s.hot ? 72 : focus ? 73 : 71;
        th.paint(dc, r, id);
        InflateRect(&r, -2, -2);
        if (down)
            OffsetRect(&r, th.table.pairs[14].x, th.table.pairs[14].y);
    } else {
        int id = s.type == TYPE_RADIOBUTTON ? (checked ? 96 : 91)
                                            : (checked                 ? 81
                                               : check == 2 && enabled ? 86
                                                                       : 76);
        id += !enabled ? 4 : down ? 2 : s.hot ? 1 : focus ? 3 : 0;
        auto& b = th.table.slices[id].base;
        int x = (st & BS_LEFTTEXT) ? r.right - b.w - 1 : r.left + 1;
        int y = (r.top + r.bottom - b.h) / 2;
        if ((st & BS_VCENTER) == BS_TOP)
            y = r.top + 1;
        if ((st & BS_VCENTER) == BS_BOTTOM)
            y = r.bottom - b.h - 1;
        th.paint(dc, {x, y, x + b.w, y + b.h}, id);
        if (st & BS_LEFTTEXT)
            r.right = x - 2;
        else
            r.left = x + b.w + 2;
    }
    if (st & (BS_ICON | BS_BITMAP)) {
        const bool icon = st & BS_ICON;
        HANDLE image = (HANDLE)SendMessageW(w, BM_GETIMAGE, icon ? IMAGE_ICON : IMAGE_BITMAP, 0);
        if (image) {
            BITMAP bm{};
            ICONINFO ii{};
            if (icon)
                GetIconInfo((HICON)image, &ii);
            GetObjectW(icon ? (ii.hbmColor ? ii.hbmColor : ii.hbmMask) : image, sizeof bm, &bm);
            const int x = (r.left + r.right - bm.bmWidth) / 2, y = (r.top + r.bottom - bm.bmHeight) / 2;
            DrawStateW(dc, nullptr, nullptr, (LPARAM)image, 0, x, y, 0, 0,
                       (icon ? DST_ICON : DST_BITMAP) | (enabled ? 0 : DSS_DISABLED));
            if (ii.hbmColor)
                DeleteObject(ii.hbmColor);
            if (ii.hbmMask)
                DeleteObject(ii.hbmMask);
        }
        return;
    }
    UINT format = (st & BS_CENTER) == BS_RIGHT              ? DT_RIGHT
                  : (st & BS_CENTER) == BS_LEFT             ? DT_LEFT
                  : (push || (st & BS_CENTER) == BS_CENTER) ? DT_CENTER
                                                            : DT_LEFT;
    if (send(w, WM_QUERYUISTATE) & UISF_HIDEACCEL)
        format |= DT_HIDEPREFIX;
    const int align = st & BS_VCENTER;
    const bool centerX = (format & DT_CENTER) != 0;
    const bool centerY = align != BS_TOP && align != BS_BOTTOM;
    if (push && (centerX || centerY)) {
        RECT ink{};
        const UINT layout = format | ((st & BS_MULTILINE) ? DT_WORDBREAK : DT_SINGLELINE);
        if (buttonInk(s, dc, r, label, layout, ink)) {
            const int dx = centerX ? (width(r) - width(ink)) / 2 - ink.left : 0;
            const int dy = centerY              ? (height(r) - height(ink)) / 2 - ink.top
                           : align == BS_BOTTOM ? height(r) - ink.bottom
                                                : 0;
            OffsetRect(&r, dx, dy);
            text(dc, r, label, layout);
            return;
        }
    }
    if (st & BS_MULTILINE) {
        // DT_VCENTER only applies to DT_SINGLELINE. Easy Language may set
        // BS_MULTILINE even when the caption fits on one line.
        format |= DT_WORDBREAK;
        if (align != BS_TOP && !IsRectEmpty(&r)) {
            RECT measured = r;
            if (DrawTextW(dc, label, -1, &measured, format | DT_CALCRECT)) {
                const int space = std::max(0, height(r) - height(measured));
                r.top += align == BS_BOTTOM ? space : space / 2;
            }
        }
    } else {
        format |= DT_SINGLELINE | (align == BS_TOP ? DT_TOP : align == BS_BOTTOM ? DT_BOTTOM : DT_VCENTER);
    }
    text(dc, r, label, format);
}
void progress(Window& s, Theme& th, HDC dc, RECT r) {
    HWND w = s.hwnd;
    bool vert = (style(w) & PBS_VERTICAL) != 0;
    int id = (vert ? 160 : 154) + !IsWindowEnabled(w);
    th.paint(dc, r, id);
    PBRANGE range{};
    send(w, PBM_GETRANGE, TRUE, (LPARAM)&range);
    double span = double(range.iHigh) - range.iLow;
    if (span <= 0)
        return;
    const auto& bg = th.table.slices[id & ~1];
    const auto percent = LONG(std::clamp(100.0 * (send(w, PBM_GETPOS) - double(range.iLow)) / span, 0.0, 100.0));
    if (vert)
        r.top = r.bottom - height(r) * percent / 100;
    else
        r.right = r.left + width(r) * percent / 100;
    r.left += bg.l;
    r.right -= bg.r;
    r.top += bg.t;
    r.bottom -= bg.b;
    if (!IsRectEmpty(&r))
        th.paint(dc, r, id + 2);
}
bool items(Window& s, Theme& th, HDC dc, RECT r) {
    HWND w = s.hwnd;
    const bool tab = s.type == TYPE_TABCTRL;
    int n = tab ? TabCtrl_GetItemCount(w) : Header_GetItemCount(w);
    if (n < 0 || n > 10000)
        return false;
    if (style(w) & (tab ? TCS_OWNERDRAWFIXED : 0))
        return false;
    int chosen = tab ? TabCtrl_GetCurSel(w) : -1;
    const bool vert = tab && (style(w) & TCS_VERTICAL);
    int offset = tab ? 166 + (vert ? 10 : 0) + ((style(w) & TCS_BOTTOM) ? 5 : 0) : 150;
    if (tab) {
        RECT page = r;
        TabCtrl_AdjustRect(w, FALSE, &page);
        InflateRect(&page, 3, 3);
        th.paint(dc, page, 186 + (offset - 166) / 5 * 2);
    } else
        th.paint(dc, r, 150);
    HIMAGELIST images = tab ? TabCtrl_GetImageList(w) : Header_GetImageList(w);
    for (int i = 0; i < n; i++) {
        RECT a{};
        WCHAR str[512]{};
        int image = -1;
        if (tab) {
            TCITEMW item{};
            item.mask = TCIF_TEXT | TCIF_IMAGE;
            item.pszText = str;
            item.cchTextMax = 512;
            if (!TabCtrl_GetItemRect(w, i, &a) || !send(w, TCM_GETITEMW, i, (LPARAM)&item))
                continue;
            image = item.iImage;
        } else {
            HDITEMW item{};
            item.mask = HDI_TEXT | HDI_FORMAT | HDI_IMAGE;
            item.pszText = str;
            item.cchTextMax = 512;
            if (!Header_GetItemRect(w, i, &a) || !send(w, HDM_GETITEMW, i, (LPARAM)&item))
                continue;
            if (item.fmt & HDF_OWNERDRAW)
                return false;
            if (item.fmt & HDF_IMAGE)
                image = item.iImage;
        }
        bool disabled = !IsWindowEnabled(w) || s.disabled.contains(i);
        int state = disabled ? (tab ? 4 : 3) : (i == chosen || s.pressed == i) ? 2 : s.hover == i ? 1 : 0;
        if (!th.paint(dc, a, offset + state))
            th.paint(dc, a, offset);
        if (images && image >= 0) {
            int cx{}, cy{};
            ImageList_GetIconSize(images, &cx, &cy);
            ImageList_Draw(images, image, dc, a.left + 3, a.top + (height(a) - cy) / 2, ILD_TRANSPARENT);
            a.left += cx + 5;
        }
        SetTextColor(dc, s.text == CLR_INVALID ? th.table.colors[disabled ? 39 : 36] : s.text);
        text(dc, a, str);
    }
    return true;
}
void bars(Window& s, Theme& th, HDC dc, RECT r) {
    HWND w = s.hwnd;
    bool enabled = IsWindowEnabled(w) != FALSE;
    if (s.type == TYPE_TRACKBAR) {
        bool v = style(w) & TBS_VERT;
        RECT bar{}, thumb{};
        send(w, TBM_GETCHANNELRECT, 0, (LPARAM)&bar);
        send(w, TBM_GETTHUMBRECT, 0, (LPARAM)&thumb);
        if (v)
            bar = {bar.top, bar.left, bar.bottom, bar.right};
        th.paint(dc, bar, (v ? 249 : 251) + !enabled);
        int id = (v ? 234 : 219) + ((style(w) & TBS_BOTH) ? 10 : (style(w) & TBS_TOP) ? 5 : 0);
        if (!(style(w) & TBS_NOTHUMB))
            th.paint(dc, thumb, id + (!enabled ? 4 : s.down ? 3 : s.hot ? 1 : 0));
        return;
    }
    bool spin = s.type == TYPE_SPINCTRL;
    bool v = spin ? !(style(w) & UDS_HORZ) : (style(w) & SBS_VERT);
    int length = v ? height(r) : width(r), side = v ? width(r) : height(r);
    int end = spin ? length / 2 : std::min(length / 2, side);
    auto piece = [&](int a, int b, int slot) {
        RECT p = r;
        if (v) {
            p.top = a;
            p.bottom = b;
        } else {
            p.left = a;
            p.right = b;
        }
        th.paint(dc, p, slot);
    };
    int base = spin ? (v ? 194 : 202) : (v ? 116 : 124);
    int arrow = !enabled ? 3 : s.pressed == 0 ? 2 : s.hover == 0 ? 1 : 0;
    piece(0, end, base + arrow);
    piece(spin ? end : length - end, length,
          base + 4 +
              (!enabled         ? 3
               : s.pressed == 1 ? 2
               : s.hover == 1   ? 1
                                : 0));
    if (spin || length <= 2 * end)
        return;
    piece(end, length - end, (v ? 132 : 136) + (!enabled ? 3 : 0));
    SCROLLINFO info{sizeof(SCROLLINFO), SIF_ALL};
    if (!GetScrollInfo(w, SB_CTL, &info))
        return;
    int track = length - 2 * end;
    double range = std::max(1., double(info.nMax) - info.nMin + 1.);
    int thumb = std::min(track, std::max(6, int(track * std::min(1., info.nPage / range))));
    int pos = end + int((track - thumb) *
                        std::clamp((info.nPos - double(info.nMin)) / std::max(1., range - info.nPage), 0., 1.));
    piece(pos, pos + thumb, (v ? 140 : 144) + (!enabled ? 3 : s.down ? 2 : s.hot ? 1 : 0));
}
} // namespace
int hoverIndex(Window& s, POINT pt) {
    HWND w = s.hwnd;
    if (s.type == TYPE_TABCTRL) {
        TCHITTESTINFO hit{pt};
        return TabCtrl_HitTest(w, &hit);
    }
    if (s.type == TYPE_HEADERCTRL) {
        HDHITTESTINFO hit{pt};
        return send(w, HDM_HITTEST, 0, (LPARAM)&hit);
    }
    RECT r{};
    GetClientRect(w, &r);
    bool v = s.type == TYPE_SPINCTRL ? !(style(w) & UDS_HORZ) : style(w) & SBS_VERT;
    return (v ? pt.y >= r.bottom / 2 : pt.x >= r.right / 2) ? 1 : 0;
}
bool drawControl(Window& s, Theme& th, HDC out) {
    HWND w = s.hwnd;
    RECT r{};
    GetClientRect(w, &r);
    if (IsRectEmpty(&r))
        return true;
    const int type = s.type;
    if (type == TYPE_COMBOBOX) {
        COMBOBOXINFO box{sizeof(box)};
        if (GetComboBoxInfo(w, &box) && !IsRectEmpty(&box.rcButton))
            th.paint(out, box.rcButton, (box.stateButton & STATE_SYSTEM_PRESSED) ? 217 : 214);
        return true;
    }
    if (type == TYPE_DATETIME) {
        if (!(style(w) & DTS_UPDOWN)) {
            r.left = std::max(r.left, r.right - 22);
            th.paint(out, r, !IsWindowEnabled(w) ? 265 : s.down ? 264 : 261);
        }
        return true;
    }
    if (type == TYPE_MONTHCAL) {
        const int size = GetSystemMetrics(SM_CXVSCROLL);
        th.paint(out, {5, 5, 5 + size, 5 + size}, IsWindowEnabled(w) ? 253 : 256);
        th.paint(out, {r.right - size - 5, 5, r.right - 5, 5 + size}, IsWindowEnabled(w) ? 257 : 260);
        return true;
    }
    if (type == TYPE_TOOLBAR || type == TYPE_REBAR) {
        // Preserve the control's own images, text and custom draw notifications.
        int count = send(w, type == TYPE_TOOLBAR ? TB_BUTTONCOUNT : RB_GETBANDCOUNT);
        for (int i = 0; i < count && i < 4096; i++) {
            RECT box{};
            if (type == TYPE_TOOLBAR) {
                TBBUTTON btn{};
                if (send(w, TB_GETBUTTON, i, (LPARAM)&btn) && (btn.fsStyle & BTNS_SEP) &&
                    send(w, TB_GETITEMRECT, i, (LPARAM)&box))
                    th.paint(out, box, (style(w) & CCS_VERT) ? 108 : 107);
            } else if (send(w, RB_GETRECT, i, (LPARAM)&box)) {
                box.right = box.left + th.table.slices[301].base.w;
                th.paint(out, box, 301);
            }
        }
        return true;
    }
    BitmapDC canvas(out, width(r), height(r));
    HDC dc = canvas.dc;
    if (!dc)
        return false;
    FillRect(dc, &r, brush(s, th));
    controlFont(s, th, dc);
    switch (type) {
        case TYPE_PUSHBUTTON:
        case TYPE_GROUPBOX:
        case TYPE_CHECKBOX:
        case TYPE_RADIOBUTTON:
            button(s, th, dc, r);
            break;
        case TYPE_PROGRESS:
            if (style(w) & PBS_MARQUEE)
                return false;
            progress(s, th, dc, r);
            break;
        case TYPE_TABCTRL:
        case TYPE_HEADERCTRL:
            if (!items(s, th, dc, r))
                return false;
            break;
        case TYPE_TRACKBAR:
        case TYPE_SPINCTRL:
        case TYPE_SCROLLBAR:
            bars(s, th, dc, r);
            break;
        case TYPE_STATUSBAR: {
            th.paint(dc, r, 112);
            int n = send(w, SB_GETPARTS);
            for (int i = 0; i < n && i < 256; i++) {
                RECT part{};
                if (!send(w, SB_GETRECT, i, (LPARAM)&part))
                    continue;
                const auto len = send(w, SB_GETTEXTLENGTHW, i);
                if (HIWORD(len) & SBT_OWNERDRAW)
                    return false;
                std::vector<WCHAR> buf(LOWORD(len) + 1);
                send(w, SB_GETTEXTW, i, (LPARAM)buf.data());
                if (i)
                    th.paint(dc, {part.left, part.top, part.left + th.table.slices[113].base.w, part.bottom}, 113);
                part.left += 4;
                text(dc, part, buf.data(), DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
            }
            break;
        }
        default:
            return false;
    }
    return BitBlt(out, 0, 0, width(r), height(r), dc, 0, 0, SRCCOPY) != 0;
}
} // namespace pro
