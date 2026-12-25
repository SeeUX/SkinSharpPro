#include "Controls.h"
namespace pro {
namespace {
void paintBar(HDC dc, const Theme& theme, const SCROLLBARINFO& info, bool v) {
    const RECT r = info.rcScrollBar;
    const int size = v ? height(r) : width(r);
    const int a = info.dxyLineButton;
    if (a <= 0 || a * 2 > size)
        return;
    auto piece = [&](int lo, int hi, int id, int state) {
        RECT part = r;
        if (v) {
            part.top += lo;
            part.bottom = r.top + hi;
        } else {
            part.left += lo;
            part.right = r.left + hi;
        }
        const auto f = info.rgstate[state] | (info.rgstate[0] & STATE_SYSTEM_UNAVAILABLE);
        int delta = (f & STATE_SYSTEM_UNAVAILABLE)  ? 3
                    : (f & STATE_SYSTEM_PRESSED)    ? 2
                    : (f & STATE_SYSTEM_HOTTRACKED) ? 1
                                                    : 0;
        if (!theme.paint(dc, part, id + delta))
            theme.paint(dc, part, id);
    };
    piece(a, size - a, v ? 132 : 136, 0);
    piece(0, a, v ? 116 : 124, 1);
    piece(size - a, size, v ? 120 : 128, 5);
    if (info.xyThumbBottom > info.xyThumbTop)
        piece(info.xyThumbTop, info.xyThumbBottom, v ? 140 : 144, 3);
}
bool visibleBar(HWND w, bool v, const RECT& bounds, SCROLLBARINFO& info) {
    info.cbSize = sizeof(info);
    if (!GetScrollBarInfo(w, v ? OBJID_VSCROLL : OBJID_HSCROLL, &info) ||
        (info.rgstate[0] & (STATE_SYSTEM_INVISIBLE | STATE_SYSTEM_OFFSCREEN)))
        return false;
    OffsetRect(&info.rcScrollBar, -bounds.left, -bounds.top);
    return !IsRectEmpty(&info.rcScrollBar);
}
} // namespace
void scrollChrome(Window& s, Theme& theme) {
    HWND w = s.hwnd;
    const auto st = style(w);
    RECT outer{};
    if (!(st & (WS_HSCROLL | WS_VSCROLL)) || !GetWindowRect(w, &outer))
        return;
    HDC dc = GetWindowDC(w);
    if (!dc)
        return;
    for (bool v : {false, true}) {
        SCROLLBARINFO info{};
        if ((st & (v ? WS_VSCROLL : WS_HSCROLL)) && visibleBar(w, v, outer, info))
            paintBar(dc, theme, info, v);
    }
    ReleaseDC(w, dc);
}

// Own the entire nonclient paint only when the skin can draw it. Leave the client
// to Edit/RichEdit so its caret, selection, IME and password rendering stay native.
bool editBorder(const Window& s, const Theme& th, EditPaint mode, HDC target) {
    const HWND w = s.hwnd;
    const LONG st = style(w), ex = GetWindowLongW(w, GWL_EXSTYLE);
    if (!(st & WS_BORDER) && !(ex & (WS_EX_CLIENTEDGE | WS_EX_STATICEDGE | WS_EX_WINDOWEDGE)))
        return false;
    RECT win{}, client{};
    if (!GetWindowRect(w, &win) || !GetClientRect(w, &client) || IsRectEmpty(&client))
        return false;
    MapWindowPoints(w, nullptr, reinterpret_cast<POINT*>(&client), 2);
    OffsetRect(&client, -win.left, -win.top);
    const RECT outer{0, 0, width(win), height(win)};
    if (IsRectEmpty(&outer) || EqualRect(&outer, &client))
        return false;

    SCROLLBARINFO bars[2]{};
    for (bool v : {false, true}) {
        if (!(st & (v ? WS_VSCROLL : WS_HSCROLL)))
            continue;
        auto& info = bars[v];
        if (!visibleBar(w, v, win, info))
            return false;
        const int length = v ? height(info.rcScrollBar) : width(info.rcScrollBar);
        if (mode == EditPaint::Frame &&
            (info.dxyLineButton <= 0 || info.dxyLineButton * 2 > length || !has(th, v ? 116 : 124) ||
             !has(th, v ? 120 : 128) || !has(th, v ? 132 : 136) ||
             (info.xyThumbBottom > info.xyThumbTop && !has(th, v ? 140 : 144))))
            return false;
    }
    if (s.destroyed || current.get() != &th || find(w).get() != &s)
        return false;
    const bool enabled = IsWindowEnabled(w) != FALSE;
    const bool readOnly = st & ES_READONLY;
    auto blend = [](COLORREF a, COLORREF b, int pct) {
        auto c = [&](int x, int y) { return (x * (100 - pct) + y * pct + 50) / 100; };
        return RGB(c(GetRValue(a), GetRValue(b)), c(GetGValue(a), GetGValue(b)), c(GetBValue(a), GetBValue(b)));
    };
    COLORREF edge = th.table.colors[enabled ? 15 : 17];
    if (!enabled)
        edge = blend(edge, GetSysColor(COLOR_BTNFACE), 55);
    else if (readOnly)
        edge = blend(edge, GetSysColor(COLOR_BTNFACE), 25);
    HDC dc = mode == EditPaint::Print ? target : GetWindowDC(w);
    if (!dc)
        return false;
    const int saved = SaveDC(dc);
    bool ok = saved && ExcludeClipRect(dc, client.left, client.top, client.right, client.bottom) != ERROR;
    if (ok) {
        for (bool v : {false, true}) {
            const auto& bar = bars[v];
            if (!bar.cbSize)
                continue;
            if (mode == EditPaint::Frame)
                paintBar(dc, th, bar, v);
            const auto& r = bar.rcScrollBar;
            if (ExcludeClipRect(dc, r.left, r.top, r.right, r.bottom) == ERROR)
                ok = false;
        }
    }
    if (ok) {
        // E may reserve extra space around single-line text. Fill only that space:
        // even without WS_EX_COMPOSITED the outline is never erased between frames.
        RECT pad = outer;
        InflateRect(&pad, -1, -1);
        HBRUSH b = (HBRUSH)GetStockObject(DC_BRUSH);
        if (!IsRectEmpty(&pad) && RectVisible(dc, &pad)) {
            SetDCBrushColor(dc, editBackground(s, th));
            FillRect(dc, &pad, b);
        }
        if (mode != EditPaint::Padding) {
            SetDCBrushColor(dc, edge);
            FrameRect(dc, &outer, b);
        }
    }
    if (saved)
        RestoreDC(dc, saved);
    if (mode != EditPaint::Print)
        ReleaseDC(w, dc);
    return ok;
}
} // namespace pro
