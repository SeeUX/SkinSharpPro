#include "Controls.h"
#include <unordered_map>
namespace pro {
namespace {
thread_local std::unordered_map<HWND, Ref> registry;
thread_local HHOOK hook{};
thread_local bool stopping{};
constexpr UINT_PTR subclassID = 0x53485052;
LRESULT CALLBACK dispatch(HWND, UINT, WPARAM, LPARAM, UINT_PTR, DWORD_PTR);
bool local(HWND w) {
    return w && GetWindowThreadProcessId(w, nullptr) == GetCurrentThreadId();
}
int classify(HWND w) {
    WCHAR name[128]{};
    if (!GetClassNameW(w, name, 128))
        return 0;
    auto is = [&](LPCWSTR s) { return !lstrcmpiW(s, name); };
    auto st = style(w);
    if (is(L"Button")) {
        switch (st & BS_TYPEMASK) {
            case BS_PUSHBUTTON:
            case BS_DEFPUSHBUTTON:
                return TYPE_PUSHBUTTON;
            case BS_AUTOCHECKBOX:
            case BS_CHECKBOX:
            case BS_3STATE:
            case BS_AUTO3STATE:
                return TYPE_CHECKBOX;
            case BS_RADIOBUTTON:
            case BS_AUTORADIOBUTTON:
                return TYPE_RADIOBUTTON;
            case BS_GROUPBOX:
                return TYPE_GROUPBOX;
            default:
                return TYPE_COMCTRL;
        }
    }
    if (is(L"Static"))
        return TYPE_LABEL;
    if (is(L"#32768"))
        return TYPE_MENU;
    if (is(L"#32770") || (st & WS_CAPTION) == WS_CAPTION)
        return TYPE_WINDOW;
    WCHAR realClass[128]{};
    if (is(L"Edit") || (RealGetWindowClassW(w, realClass, 128) && !lstrcmpiW(realClass, L"Edit")))
        return TYPE_EDITBOX;
    if (is(L"ComboBox"))
        return TYPE_COMBOBOX;
    if (is(L"ComboLBox"))
        return TYPE_COMBOLBOX;
    if (is(L"ListBox"))
        return TYPE_LISTBOX;
    if (is(WC_LISTVIEWW))
        return TYPE_LISTVIEW;
    if (is(WC_TREEVIEWW))
        return TYPE_TREEVIEW;
    if (is(WC_TABCONTROLW))
        return TYPE_TABCTRL;
    if (is(WC_HEADERW))
        return TYPE_HEADERCTRL;
    if (is(PROGRESS_CLASSW))
        return TYPE_PROGRESS;
    if (is(STATUSCLASSNAMEW))
        return TYPE_STATUSBAR;
    if (is(TRACKBAR_CLASSW))
        return TYPE_TRACKBAR;
    if (is(UPDOWN_CLASSW))
        return TYPE_SPINCTRL;
    if (is(TOOLBARCLASSNAMEW))
        return TYPE_TOOLBAR;
    if (is(REBARCLASSNAMEW))
        return TYPE_REBAR;
    if (is(L"ScrollBar"))
        return TYPE_SCROLLBAR;
    if (is(MONTHCAL_CLASSW))
        return TYPE_MONTHCAL;
    if (is(DATETIMEPICK_CLASSW))
        return TYPE_DATETIME;
    if (is(L"MDIClient"))
        return TYPE_MDICLIENT;
    if (is(L"RichEdit") || is(L"RichEdit50A") || is(L"RichEdit20A") || is(L"RichEdit20W") || is(L"RichEdit50W"))
        return TYPE_RICHEDIT;
    if (is(L"SysIPAddress32"))
        return TYPE_IPADDRESS;
    if (is(HOTKEY_CLASSW))
        return TYPE_HOTKEY;
    if (is(ANIMATE_CLASSW))
        return TYPE_ANIMATE;
    return 0;
}
bool custom(int type);
void refresh(Ref state, bool layout = true) {
    HWND w = state->hwnd;
    if (!IsWindow(w))
        return;
    if (layout && (state->type == TYPE_WINDOW || state->type == TYPE_MENU))
        frameChange(*state, false);
    if (editType(state->type))
        state->editFill = CLR_INVALID;
    // Each registered child is invalidated only once. Native child windows
    // still receive their own erase request when they need one.
    UINT flags = RDW_INVALIDATE | RDW_NOCHILDREN;
    if (!custom(state->type))
        flags |= RDW_ERASE | RDW_FRAME;
    RedrawWindow(w, nullptr, nullptr, flags);
}
Ref bind(HWND w, int type, bool force) {
    if (!local(w) || stopping)
        return {};
    auto state = find(w);
    if (!type)
        type = classify(w);
    if (!type && !force)
        return state;
    if (state) {
        if (type && state->type != type) {
            frameChange(*state, true);
            state->type = type;
        }
        return state;
    }
    state = std::make_shared<Window>();
    state->hwnd = w;
    state->type = type ? type : TYPE_COMCTRL;
    state->active = GetActiveWindow() == w;
    registry.emplace(w, state);
    if (!SetWindowSubclass(w, dispatch, subclassID, 0)) {
        registry.erase(w);
        return {};
    }
    return state;
}
void unbind(HWND w, bool dying = false) {
    auto state = find(w);
    if (!state)
        return;
    registry.erase(w);
    RemoveWindowSubclass(w, dispatch, subclassID);
    releasePopup(*state);
    if (state->type == TYPE_WINDOW || state->type == TYPE_MENU)
        frameChange(*state, true);
    if (!dying && IsWindow(w)) {
        RedrawWindow(w, nullptr, nullptr, RDW_ERASE | RDW_INVALIDATE | RDW_FRAME);
    }
}
BOOL CALLBACK children(HWND w, LPARAM what) {
    try {
        if (what == -1)
            unbind(w);
        else if (what == 0 && find(w))
            return TRUE;
        else if (auto s = bind(w, 0, what == 1)) {
            if (what == 1)
                s->explicitAttach = s->deep = true;
            refresh(s);
        }
    } catch (...) {
        return FALSE;
    }
    return TRUE;
}
BOOL CALLBACK existing(HWND w, LPARAM) {
    children(w, 0);
    EnumChildWindows(w, children, 0);
    return TRUE;
}
LRESULT CALLBACK observe(int code, WPARAM wp, LPARAM lp) {
    if (code == HC_ACTION && current && !stopping) {
        const auto& msg = *reinterpret_cast<const CWPSTRUCT*>(lp);
        // Popup HWNDs can be reused. Attach before the system sizes the
        // menu, including the edit control's context menu.
        if (msg.message == menuSizeWindow || msg.message == WM_INITMENUPOPUP || msg.message == WM_MEASUREITEM ||
            msg.message == WM_DRAWITEM) {
            try {
                if (!find(msg.hwnd) && has(*current, 65)) {
                    if (msg.message == menuSizeWindow) {
                        if (classify(msg.hwnd) == TYPE_MENU)
                            bind(msg.hwnd, TYPE_MENU, false);
                    } else if (msg.message == WM_INITMENUPOPUP ||
                               (!msg.wParam && msg.lParam &&
                                *reinterpret_cast<const UINT*>(msg.lParam) == ODT_MENU)) {
                        // Some Easy Language menus report to a hidden owner.
                        bind(msg.hwnd, TYPE_COMCTRL, true);
                    }
                }
            } catch (...) {
            }
        }
        if (msg.message == WM_CREATE && !find(msg.hwnd)) {
            try {
                auto parent = find(GetParent(msg.hwnd));
                const bool inherited = parent && parent->deep;
                if (options.automatic || inherited || classify(msg.hwnd) == TYPE_MENU) {
                    if (auto s = bind(msg.hwnd, 0, inherited))
                        s->deep = inherited;
                }
            } catch (...) {
            }
        }
    }
    return CallNextHookEx(hook, code, wp, lp);
}
bool custom(int type) {
    switch (type) {
        case TYPE_CHECKBOX:
        case TYPE_RADIOBUTTON:
        case TYPE_GROUPBOX:
        case TYPE_PUSHBUTTON:
        case TYPE_PROGRESS:
        case TYPE_SPINCTRL:
        case TYPE_SCROLLBAR:
        case TYPE_HEADERCTRL:
        case TYPE_TABCTRL:
        case TYPE_TRACKBAR:
        case TYPE_STATUSBAR:
            return true;
        default:
            return false;
    }
}
LRESULT process(Ref s, Theme& theme, UINT msg, WPARAM wp, LPARAM lp) {
    const HWND w = s->hwnd;
    const int type = s->type;
    LRESULT result = 0;
    if ((msg == WM_MEASUREITEM || msg == WM_DRAWITEM || msg == WM_MENUCHAR) &&
        popupOwnerMessage(w, theme, msg, wp, lp, result))
        return result;
    if (msg == WM_SETFONT || msg == WM_SETTINGCHANGE || msg == WM_FONTCHANGE || msg == WM_DPICHANGED_AFTERPARENT)
        s->buttonInk.reset();
    // Let the application populate the menu before asking USER32 to
    // measure its rows. This also covers popups without MN_SIZEWINDOW.
    if (msg == WM_INITMENUPOPUP && wp && has(theme, 65)) {
        if (type != TYPE_WINDOW || !frameMessage(*s, theme, msg, wp, lp, result))
            result = DefSubclassProc(w, msg, wp, lp);
        if (!s->destroyed && current.get() == &theme && find(w) == s) {
            try {
                preparePopup(*s, (HMENU)wp, HIWORD(lp) != 0);
            } catch (const std::bad_alloc&) {
                // Leave this menu to the original owner on allocation failure.
            }
        }
        return result;
    }
    if (msg == WM_UNINITMENUPOPUP)
        releasePopup(*s, (HMENU)wp);
    if (msg == WM_EXITMENULOOP)
        releasePopup(*s);
    if (type == TYPE_MENU && msg == menuSizeWindow && has(theme, 65)) {
        preparePopup(*s);
        if (s->destroyed || find(w) != s)
            return 0;
        return DefSubclassProc(w, msg, wp, lp);
    }
    if (type == TYPE_MENU && msg == WM_SHOWWINDOW && !wp)
        releasePopup(*s);
    if ((type == TYPE_WINDOW || type == TYPE_MENU) && frameMessage(*s, theme, msg, wp, lp, result))
        return result;
    // Native popup selection can redraw a single row without WM_PAINT.
    constexpr UINT menuSelectItem = 0x01e5; // MN_SELECTITEM
    if (type == TYPE_MENU && !s->paintingPopup && has(theme, 65)) {
        if (msg == WM_ERASEBKGND && s->popupFrame)
            return 1;
        const bool printing = msg == WM_PRINTCLIENT || msg == WM_PRINT;
        const bool printArea =
            msg == WM_PRINTCLIENT || (msg == WM_PRINT && (!lp || (lp & (PRF_CLIENT | PRF_NONCLIENT))));
        auto paintMenu = [&](bool nativeRowsReady) {
            if (printing) {
                const auto part = msg == WM_PRINTCLIENT      ? PopupArea::Client
                                  : lp && !(lp & PRF_CLIENT) ? PopupArea::Border
                                                             : PopupArea::Window;
                if (!printArea || !wp)
                    return false;
                // Animation buffers are rectangular and, unlike the window DC,
                // do not inherit the region set on #32768.
                HDC dc = (HDC)wp;
                const int saved = s->shaped ? SaveDC(dc) : 0;
                if (saved) {
                    HRGN mask = CreateRectRgn(0, 0, 0, 0);
                    if (mask && GetWindowRgn(w, mask) != ERROR) {
                        if (part == PopupArea::Client) {
                            RECT outer{};
                            POINT origin{};
                            GetWindowRect(w, &outer);
                            ClientToScreen(w, &origin);
                            OffsetRgn(mask, outer.left - origin.x, outer.top - origin.y);
                        }
                        ExtSelectClipRgn(dc, mask, RGN_AND);
                    }
                    if (mask)
                        DeleteObject(mask);
                }
                const bool painted = popup(*s, theme, dc, part, nativeRowsReady);
                if (saved)
                    RestoreDC(dc, saved);
                return painted;
            }
            HDC dc = GetWindowDC(w);
            if (!dc)
                return false;
            const bool painted = popup(*s, theme, dc, PopupArea::Window, nativeRowsReady) ||
                                 (msg == WM_NCPAINT && popup(*s, theme, dc, PopupArea::Border));
            ReleaseDC(w, dc);
            return painted;
        };
        // Submit plain menus in one blit, including animation/print frames.
        // No native background pass precedes the SHE image.
        if (msg == WM_NCPAINT || msg == WM_PAINT || printArea) {
            if (paintMenu(false)) {
                if (msg == WM_PAINT)
                    ValidateRect(w, nullptr);
                return 0;
            }
            if (s->destroyed || current.get() != &theme || find(w) != s)
                return 0;
        }
        if (printing || msg == WM_PAINT || msg == WM_MOUSEMOVE || msg == WM_KEYDOWN || msg == WM_MOUSELEAVE ||
            msg == WM_MOUSEWHEEL || msg == WM_VSCROLL || msg == menuSelectItem || (msg == WM_SHOWWINDOW && wp)) {
            // Let Windows maintain selection and dispatch owner-drawn rows.
            // Only those rows survive in a mixed menu.
            result = DefSubclassProc(w, msg, wp, lp);
            if (!s->destroyed && current.get() == &theme && find(w) == s && (printing || IsWindowVisible(w)))
                paintMenu(true);
            return result;
        }
    }
    if (editType(type)) {
        // Native focus handlers manage the selection and caret. They may send
        // WM_NCPAINT synchronously. Never paint a second frame on their return.
        if (msg == WM_SETFOCUS || msg == WM_KILLFOCUS)
            return DefSubclassProc(w, msg, wp, lp);
        if (msg == WM_NCPAINT) {
            if (editBorder(*s, theme, EditPaint::Frame) || s->destroyed)
                return 0;
            result = DefSubclassProc(w, msg, wp, lp);
            // Borderless edits can still have independently skinned scrollbars.
            if (!s->destroyed && current.get() == &theme && find(w) == s)
                scrollChrome(*s, theme);
            return result;
        }
        if (msg == WM_PRINT && (lp & PRF_NONCLIENT)) {
            result = DefSubclassProc(w, msg, wp, lp);
            if (!s->destroyed && find(w) == s && current.get() == &theme)
                editBorder(*s, theme, EditPaint::Print, (HDC)wp);
            return result;
        }
        bool appearanceChanged = msg == WM_ENABLE || msg == WM_THEMECHANGED || msg == WM_SYSCOLORCHANGE;
        if (msg == WM_STYLECHANGED && lp) {
            const auto& change = *reinterpret_cast<const STYLESTRUCT*>(lp);
            const DWORD mask = int(wp) == GWL_STYLE
                                   ? WS_BORDER | WS_DISABLED | ES_READONLY | WS_HSCROLL | WS_VSCROLL
                                   : WS_EX_CLIENTEDGE | WS_EX_STATICEDGE | WS_EX_WINDOWEDGE;
            appearanceChanged = ((change.styleNew ^ change.styleOld) & mask) != 0;
        }
        if (appearanceChanged || msg == EM_SETREADONLY) {
            const bool wasReadOnly = (style(w) & ES_READONLY) != 0;
            if (appearanceChanged || wasReadOnly != (wp != 0))
                s->editFill = CLR_INVALID;
            result = DefSubclassProc(w, msg, wp, lp);
            if (!s->destroyed && find(w) == s && current.get() == &theme &&
                (appearanceChanged || wasReadOnly != ((style(w) & ES_READONLY) != 0)))
                RedrawWindow(w, nullptr, nullptr, RDW_INVALIDATE | RDW_FRAME | RDW_NOCHILDREN);
            return result;
        }
    }
    if (msg >= WM_CTLCOLORMSGBOX && msg <= WM_CTLCOLORSTATIC) {
        auto child = find(reinterpret_cast<HWND>(lp));
        if (child) {
            HDC dc = reinterpret_cast<HDC>(wp);
            if (editType(child->type) && (msg == WM_CTLCOLOREDIT || msg == WM_CTLCOLORSTATIC)) {
                // Read-only edits report CTLCOLORSTATIC. Give the host a chance
                // to supply its own colors and keep them unless explicitly overridden.
                const auto native = DefSubclassProc(w, msg, wp, lp);
                if (child->destroyed || s->destroyed || current.get() != &theme || find(child->hwnd) != child)
                    return native;
                const bool disabled = !IsWindowEnabled(child->hwnd);
                const bool locked = disabled || (style(child->hwnd) & ES_READONLY);
                if (child->font)
                    SelectObject(dc, child->font);
                if (child->text != CLR_INVALID)
                    SetTextColor(dc, child->text);
                else if (disabled)
                    SetTextColor(dc, GetSysColor(COLOR_GRAYTEXT));
                else if (GetTextColor(dc) == GetSysColor(COLOR_WINDOWTEXT))
                    SetTextColor(dc, theme.table.colors[28]);
                auto rememberFill = [&](COLORREF color) {
                    if (child->editFill == color || color == CLR_INVALID)
                        return;
                    const COLORREF previous = editBackground(*child, theme);
                    child->editFill = color;
                    // A host brush change affects only the extra padding around the text.
                    if (previous != color && IsWindowVisible(child->hwnd))
                        editBorder(*child, theme, EditPaint::Padding);
                };
                if (child->brush) {
                    rememberFill(child->back);
                    SetBkColor(dc, child->back);
                    return (LRESULT)child->brush;
                }
                if (native && (HBRUSH)native != GetSysColorBrush(COLOR_WINDOW) &&
                    (HBRUSH)native != GetSysColorBrush(COLOR_BTNFACE)) {
                    LOGBRUSH lb{};
                    auto fill = GetBkColor(dc);
                    if ((HBRUSH)native == GetStockObject(DC_BRUSH))
                        fill = GetDCBrushColor(dc);
                    else if (GetObjectW((HBRUSH)native, sizeof(lb), &lb) && lb.lbStyle == BS_SOLID)
                        fill = lb.lbColor;
                    rememberFill(fill);
                    return native;
                }
                COLORREF color = locked ? GetSysColor(COLOR_BTNFACE) : theme.table.colors[16];
                rememberFill(color);
                SetBkColor(dc, color);
                SetDCBrushColor(dc, color);
                return (LRESULT)GetStockObject(DC_BRUSH);
            }
            if (child->font)
                SelectObject(dc, child->font);
            if (child->text != CLR_INVALID)
                SetTextColor(dc, child->text);
            else if (msg == WM_CTLCOLORSTATIC)
                SetTextColor(dc, theme.table.colors[IsWindowEnabled(child->hwnd) ? 61 : 62]);
            if (child->brush) {
                SetBkColor(dc, child->back);
                return (LRESULT)child->brush;
            }
            if (msg == WM_CTLCOLORSTATIC || msg == WM_CTLCOLORBTN || msg == WM_CTLCOLORDLG) {
                SetBkMode(dc, TRANSPARENT);
                return (LRESULT)brush(*s, theme);
            }
        }
    }
    // Controls that draw their full canvas already include the background.
    if (msg == WM_ERASEBKGND && custom(type))
        return 1;
    if (msg == WM_ERASEBKGND && (s->brush || type == TYPE_WINDOW || type == TYPE_MDICLIENT)) {
        if (type == TYPE_WINDOW && !s->brush && !GetClassLongPtrW(w, GCLP_HBRBACKGROUND)) {
            const auto handled = DefSubclassProc(w, msg, wp, lp);
            if (handled || !IsWindow(w))
                return handled;
        }
        RECT rc{};
        GetClientRect(w, &rc);
        FillRect((HDC)wp, &rc, brush(*s, theme));
        return 1;
    }
    if (type == TYPE_TABCTRL) {
        if (msg == TCM_SETCURSEL && s->disabled.contains(int(wp)))
            return -1;
        if (msg == WM_LBUTTONDOWN && s->disabled.contains(hoverIndex(*s, {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)})))
            return 0;
        if (msg == WM_KEYDOWN && !s->disabled.empty() &&
            (wp == VK_LEFT || wp == VK_RIGHT || wp == VK_UP || wp == VK_DOWN)) {
            const int step = (wp == VK_LEFT || wp == VK_UP) ? -1 : 1;
            int i = TabCtrl_GetCurSel(w);
            int n = TabCtrl_GetItemCount(w);
            if (n > 0 && s->disabled.contains((i + step + n) % n)) {
                for (int k = 1; k < n; k++) {
                    i = (i + step + n) % n;
                    if (s->disabled.contains(i))
                        continue;
                    NMHDR hdr{w, UINT_PTR(GetDlgCtrlID(w)), TCN_SELCHANGING};
                    if (!SendMessageW(GetParent(w), WM_NOTIFY, hdr.idFrom, (LPARAM)&hdr)) {
                        TabCtrl_SetCurSel(w, i);
                        hdr.code = TCN_SELCHANGE;
                        SendMessageW(GetParent(w), WM_NOTIFY, hdr.idFrom, (LPARAM)&hdr);
                    }
                    break;
                }
                return 0;
            }
        }
    }
    if (type != TYPE_WINDOW && !editType(type) &&
        (msg == WM_MOUSEMOVE || msg == WM_MOUSELEAVE || msg == WM_LBUTTONDOWN || msg == WM_LBUTTONUP ||
         msg == WM_CAPTURECHANGED || msg == WM_LBUTTONDBLCLK)) {
        const int lastHover = s->hover;
        const bool wasHot = s->hot, wasDown = s->down;
        if (msg == WM_MOUSEMOVE) {
            if (!s->hot) {
                TRACKMOUSEEVENT track{sizeof(track), TME_LEAVE, w, 0};
                TrackMouseEvent(&track);
            }
            s->hot = true;
            s->hover = hoverIndex(*s, {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)});
        } else if (msg == WM_MOUSELEAVE) {
            s->hot = false;
            s->hover = -1;
        } else if (msg == WM_LBUTTONDOWN || msg == WM_LBUTTONDBLCLK) {
            s->down = true;
            s->pressed = hoverIndex(*s, {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)});
        } else {
            s->down = false;
            s->pressed = -1;
        }
        if ((custom(type) || type == TYPE_COMBOBOX) &&
            (wasHot != s->hot || wasDown != s->down || lastHover != s->hover))
            repaint(w);
    }
    if (msg == WM_PAINT || msg == WM_PRINTCLIENT) {
        if (custom(type)) {
            PAINTSTRUCT ps{};
            HDC dc = msg == WM_PAINT ? BeginPaint(w, &ps) : (HDC)wp;
            if (dc && !drawControl(*s, theme, dc))
                DefSubclassProc(w, WM_PRINTCLIENT, (WPARAM)dc, PRF_CLIENT);
            if (msg == WM_PAINT)
                EndPaint(w, &ps);
            return 0;
        }
        if (type == TYPE_COMBOBOX || type == TYPE_DATETIME || type == TYPE_TOOLBAR || type == TYPE_REBAR ||
            type == TYPE_MONTHCAL) {
            result = DefSubclassProc(w, msg, wp, lp);
            if (!IsWindow(w))
                return result;
            HDC dc = msg == WM_PAINT ? GetDC(w) : (HDC)wp;
            if (dc)
                drawControl(*s, theme, dc);
            if (msg == WM_PAINT && dc)
                ReleaseDC(w, dc);
            return result;
        }
    }
    if ((msg == WM_HSCROLL || msg == WM_VSCROLL || msg == WM_NCMOUSEMOVE || msg == WM_MOUSEWHEEL) &&
        (style(w) & (WS_VSCROLL | WS_HSCROLL))) {
        result = DefSubclassProc(w, msg, wp, lp);
        if (IsWindow(w))
            scrollChrome(*s, theme);
        return result;
    }
    if (msg == WM_GETFONT && s->font)
        return (LRESULT)s->font;
    if (msg == WM_NCPAINT &&
        (type == TYPE_LISTBOX || type == TYPE_LISTVIEW || type == TYPE_TREEVIEW || type == TYPE_COMBOLBOX)) {
        result = DefSubclassProc(w, msg, wp, lp);
        if (!IsWindow(w))
            return result;
        scrollChrome(*s, theme);
        if ((style(w) & WS_BORDER) || (GetWindowLongW(w, GWL_EXSTYLE) & WS_EX_CLIENTEDGE)) {
            RECT r{};
            GetWindowRect(w, &r);
            OffsetRect(&r, -r.left, -r.top);
            HDC dc = GetWindowDC(w);
            HBRUSH pen = CreateSolidBrush(theme.table.colors[IsWindowEnabled(w) ? 15 : 17]);
            FrameRect(dc, &r, pen);
            DeleteObject(pen);
            ReleaseDC(w, dc);
        }
        return result;
    }
    result = DefSubclassProc(w, msg, wp, lp);
    if (msg == WM_CREATE && result != -1 && type == TYPE_WINDOW && IsWindow(w))
        frameChange(*s, false);
    if (IsWindow(w) &&
        (msg == WM_SETFOCUS || msg == WM_KILLFOCUS || msg == WM_ENABLE || msg == WM_SETTEXT || msg == WM_SETFONT ||
         msg == BM_SETCHECK || msg == BM_SETSTATE || msg == TCM_SETCURSEL ||
         (type == TYPE_PROGRESS && (msg == PBM_SETPOS || msg == PBM_DELTAPOS || msg == PBM_STEPIT))))
        repaint(w);
    return result;
}
LRESULT CALLBACK dispatch(HWND w, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR) {
    auto s = find(w);
    if (msg == WM_NCDESTROY) {
        if (s)
            s->destroyed = true;
        unbind(w, true);
        return DefSubclassProc(w, msg, wp, lp);
    }
    auto theme = current;
    if (!theme || !s || stopping)
        return DefSubclassProc(w, msg, wp, lp);
    try {
        return process(s, *theme, msg, wp, lp);
    } catch (...) {
        return DefSubclassProc(w, msg, wp, lp);
    }
}
} // namespace
Ref find(HWND w) {
    auto it = registry.find(w);
    return it == registry.end() ? nullptr : it->second;
}
int setTitleFont(HWND w, int mode, const LOGFONTW* font) try {
    if (mode < SKINH_TITLE_INHERIT || mode > SKINH_TITLE_CUSTOM || (!w && mode == SKINH_TITLE_INHERIT))
        return SRET_ERROR_PARAM;
    TitleStyle next{mode};
    if (mode == SKINH_TITLE_CUSTOM) {
        if (!font)
            return SRET_ERROR_PARAM;
        next.font = *font;
        next.font.lfFaceName[LF_FACESIZE - 1] = 0;
        HFONT test = CreateFontIndirectW(&next.font);
        if (!test)
            return SRET_ERROR_CREATE;
        DeleteObject(test);
    }
    if (w) {
        if (!local(w))
            return SRET_ERROR_PARAM;
        auto s = find(w);
        if (!s && classify(w) == TYPE_WINDOW)
            s = bind(w, TYPE_WINDOW, true);
        if (!s || s->type != TYPE_WINDOW)
            return SRET_ERROR_PARAM;
        s->title = next;
        refreshTitle(*s);
    } else {
        const auto snapshot = registry;
        options.title = next;
        for (auto& [hwnd, s] : snapshot)
            if (s->type == TYPE_WINDOW && s->title.mode == SKINH_TITLE_INHERIT && find(hwnd) == s)
                refreshTitle(*s);
    }
    return SRET_OK;
} catch (...) {
    return SRET_ERROR_CREATE;
}
int setBuffering(bool enabled) try {
    if (options.buffered == enabled)
        return SRET_OK;
    const auto snapshot = registry;
    options.buffered = enabled;
    for (auto& [w, s] : snapshot)
        if (s->appliedFrame && find(w) == s) {
            configureBuffer(*s, enabled);
            RedrawWindow(w, nullptr, nullptr, RDW_INVALIDATE | RDW_FRAME | RDW_ALLCHILDREN | RDW_ERASE);
        }
    return SRET_OK;
} catch (...) {
    return SRET_ERROR_CREATE;
}
void updateWindows(bool layout) {
    try {
        const auto snapshot = registry;
        for (auto& [w, s] : snapshot)
            if (find(w) == s)
                refresh(s, layout);
    } catch (...) {
    }
}
int activate(std::shared_ptr<Theme> next) {
    if (!hook)
        hook = SetWindowsHookExW(WH_CALLWNDPROC, observe, nullptr, GetCurrentThreadId());
    if (!hook)
        return SRET_ERROR_INVALID;
    if (!has(*next, 65))
        for (const auto& [w, state] : registry)
            releasePopup(*state);
    current = std::move(next);
    updateWindows();
    if (options.automatic)
        EnumThreadWindows(GetCurrentThreadId(), existing, 0);
    return SRET_OK;
}
void detachAll() {
    if (stopping)
        return;
    stopping = true;
    if (hook) {
        UnhookWindowsHookEx(hook);
        hook = nullptr;
    }
    while (!registry.empty())
        unbind(registry.begin()->first);
    current.reset();
    stopping = false;
}
int connect(HWND w, int type, bool deep) try {
    if (!local(w) || type < 0 || type > TYPE_PAINTCTRL || (type && type < 1001))
        return SRET_ERROR_PARAM;
    auto s = bind(w, type, true);
    if (!s)
        return SRET_ERROR;
    s->deep = deep;
    s->explicitAttach = true;
    if (current)
        refresh(s);
    if (deep)
        EnumChildWindows(w, children, 1);
    return SRET_OK;
} catch (...) {
    return SRET_ERROR_CREATE;
}
int disconnect(HWND w, bool deep) {
    if (!local(w))
        return SRET_ERROR_PARAM;
    if (deep)
        EnumChildWindows(w, children, -1);
    if (!find(w))
        return SRET_ERROR;
    unbind(w);
    return SRET_OK;
}
int setColor(HWND w, bool back, COLORREF color) try {
    auto s = find(w);
    if (!s)
        s = bind(w, 0, true);
    if (!s)
        return SRET_ERROR_PARAM;
    if (back) {
        HBRUSH next = CreateSolidBrush(color);
        if (!next)
            return SRET_ERROR_CREATE;
        if (s->brush)
            DeleteObject(s->brush);
        s->back = color;
        s->brush = next;
    } else
        s->text = color;
    if (!back && s->type == TYPE_WINDOW)
        refreshTitle(*s);
    else if (back && editType(s->type))
        RedrawWindow(w, nullptr, nullptr, RDW_INVALIDATE | RDW_FRAME | RDW_NOCHILDREN);
    else
        InvalidateRect(w, nullptr, TRUE);
    return SRET_OK;
} catch (...) {
    return SRET_ERROR_CREATE;
}
int setFont(HWND w, HFONT font, bool owned) try {
    auto s = find(w);
    if (!s)
        s = bind(w, 0, true);
    if (!s) {
        if (owned)
            DeleteObject(font);
        return SRET_ERROR_PARAM;
    }
    if (s->ownsFont && s->font != font)
        DeleteObject(s->font);
    s->ownsFont = owned || (s->ownsFont && s->font == font);
    s->font = font;
    if (s->type == TYPE_WINDOW)
        refreshTitle(*s);
    else
        repaint(w);
    return SRET_OK;
} catch (...) {
    if (owned)
        DeleteObject(font);
    return SRET_ERROR_CREATE;
}
int movable(HWND w, bool allowed) try {
    auto s = find(w);
    if (!s)
        s = bind(w, 0, true);
    if (!s)
        return SRET_ERROR_PARAM;
    s->movable = allowed;
    return SRET_OK;
} catch (...) {
    return SRET_ERROR_CREATE;
}
int titleMenu(HWND w, bool on, int h, int y, int r) {
    auto s = find(w);
    if (!s)
        return SRET_ERROR;
    if (s->type == TYPE_WINDOW) {
        s->menuOn = on;
        s->menuHeight = h;
        s->menuY = y;
        s->menuRight = r;
        refresh(s);
    }
    return SRET_OK;
}
int tabItem(HWND w, int i, bool on) try {
    auto s = find(w);
    if (!s || s->type != TYPE_TABCTRL)
        return 0;
    if (on)
        s->disabled.erase(i);
    else
        s->disabled.insert(i);
    repaint(w);
    return 1;
} catch (...) {
    return 0;
}
} // namespace pro
