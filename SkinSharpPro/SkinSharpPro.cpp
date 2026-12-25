#include "Controls.h"

namespace pro {
thread_local Options options;
thread_local std::shared_ptr<Theme> current;
namespace {
#ifdef SKINH_DLL
HMODULE image{};
#endif
thread_local HINSTANCE instance{};
int fromBytes(const BYTE* p, size_t n, LPCSTR pass, int h, int s, int b) {
    if (!p)
        return SRET_ERROR_PARAM;
    try {
        auto next = std::make_shared<Theme>();
        if (int err = next->load(p, n, pass))
            return err;
        if (int err = next->adjust(h, s, b))
            return err;
        return activate(std::move(next));
    } catch (...) {
        return SRET_ERROR_CREATE;
    }
}
int fromFile(HANDLE f, LPCSTR pass, int h, int s, int b) {
    if (f == INVALID_HANDLE_VALUE)
        return SRET_ERROR_READ;
    std::unique_ptr<void, decltype(&CloseHandle)> handle(f, &CloseHandle);
    LARGE_INTEGER length{};
    if (!GetFileSizeEx(f, &length) || length.QuadPart <= 0 || length.QuadPart > limit)
        return SRET_ERROR_READ;
    std::unique_ptr<BYTE[]> data(new (std::nothrow) BYTE[length.LowPart]);
    DWORD read = 0;
    if (!data)
        return SRET_ERROR_CREATE;
    if (!ReadFile(f, data.get(), length.LowPart, &read, nullptr) || read != length.LowPart)
        return SRET_ERROR_READ;
    return fromBytes(data.get(), read, pass, h, s, b);
}
} // namespace
} // namespace pro
using namespace pro;
#ifdef SKINH_DLL
BOOL WINAPI DllMain(HINSTANCE dll, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH)
        image = dll;
    return TRUE;
}
#endif
#define API extern "C" int __stdcall
API SkinH_Init(HINSTANCE module) {
    instance = module;
    return SRET_OK;
}
API SkinH_Detach() {
    detachAll();
    return SRET_OK;
}
API SkinH_Free() {
    detachAll();
    instance = nullptr;
    options = {};
    return SRET_OK;
}
API SkinH_Attach() {
    HMODULE module = instance;
#ifdef SKINH_DLL
    if (!module)
        module = image;
#endif
    wchar_t file[MAX_PATH + 16]{};
    DWORD n = GetModuleFileNameW(module, file, MAX_PATH);
    if (!n || n >= MAX_PATH)
        return SRET_ERROR_READ;
    wchar_t* last = wcsrchr(file, L'\\');
    if (!last)
        return SRET_ERROR_READ;
    wcscpy_s(last + 1, 16, L"skinh.she");
    return fromFile(CreateFileW(file, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr), nullptr,
                    0, 0, 0);
}
API SkinH_AttachExt(LPCSTR path, LPCSTR pass, int h, int s, int b) {
    if (!path)
        return SRET_ERROR_PARAM;
    return fromFile(CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr), pass, h,
                    s, b)
               ? SRET_ERROR
               : SRET_OK;
}
API SkinH_AttachEx(LPCSTR path, LPCSTR pass) {
    return SkinH_AttachExt(path, pass, 0, 0, 0);
}
API SkinH_AttachRes(LPBYTE data, DWORD len, LPCSTR pass, int h, int s, int b) {
    if (!data)
        return SRET_ERROR_PARAM;
    return fromBytes(data, len, pass, h, s, b) ? SRET_ERROR : SRET_OK;
}
API SkinH_AttachResEx(LPCSTR name, LPCSTR type, LPCSTR pass, int h, int s, int b) {
    HMODULE app = GetModuleHandleW(nullptr);
    HRSRC res = name && type ? FindResourceA(app, name, type) : nullptr;
    if (!res)
        return SRET_ERROR_PARAM;
    HGLOBAL block = LoadResource(app, res);
    return SkinH_AttachRes(static_cast<LPBYTE>(LockResource(block)), SizeofResource(app, res), pass, h, s, b);
}
API SkinH_AdjustHSV(int h, int s, int b) {
    if (current && current->hue == h && current->sat == s && current->bri == b)
        return SRET_OK;
    if (!current || current->adjust(h, s, b) != 0)
        return SRET_ERROR;
    updateWindows(false);
    return SRET_OK;
}
API SkinH_SetTitleFontW(HWND w, int mode, const LOGFONTW* font) {
    return setTitleFont(w, mode, font);
}
API SkinH_SetSmoothGradient(BOOL enable) {
    if (options.smooth != (enable != FALSE)) {
        options.smooth = enable != FALSE;
        updateWindows(false);
    }
    return SRET_OK;
}
API SkinH_SetDoubleBuffer(BOOL enable) {
    return setBuffering(enable != FALSE);
}
API SkinH_NineBlt(HDC dc, int l, int t, int r, int b, int id) {
    if (!current || !dc || id < 0 || id >= 302)
        return 0;
    current->paint(dc, {l, t, r, b}, id);
    return 1; // Valid empty slots are intentional no-ops.
}
API SkinH_GetIntMetric(int index) {
    if (index < 0 || index >= 25)
        return -1;
    return current ? current->table.metrics[index] : 0;
}
API SkinH_GetColor(HWND wnd, int x, int y) {
    HDC dc = GetWindowDC(wnd);
    if (!dc)
        return -1;
    COLORREF pixel = GetPixel(dc, x, y);
    ReleaseDC(wnd, dc);
    return int(pixel);
}
API SkinH_SetMode(BOOL automatic) {
    options.automatic = automatic != 0;
    return SRET_OK;
}
API SkinH_AttachWindow(HWND w, BOOL deep) {
    return connect(w, TYPE_UNKNOWN, deep != 0);
}
API SkinH_DetachWindow(HWND w, BOOL deep) {
    return disconnect(w, deep != 0);
}
API SkinH_DetachEx(HWND w) {
    return disconnect(w, false);
}
API SkinH_Map(HWND w, int type) {
    return connect(w, type, false);
}
API SkinH_SetWindowAlpha(HWND w, int alpha) {
    if (!IsWindow(w))
        return SRET_ERROR_PARAM;
    auto ex = GetWindowLongPtrW(w, GWL_EXSTYLE);
    if (alpha == 255)
        SetWindowLongPtrW(w, GWL_EXSTYLE, ex & ~LONG_PTR(WS_EX_LAYERED));
    else {
        if (!(ex & WS_EX_LAYERED))
            SetWindowLongPtrW(w, GWL_EXSTYLE, ex | WS_EX_LAYERED);
        SetLayeredWindowAttributes(w, 0, BYTE(alpha), LWA_ALPHA);
    }
    if (auto state = find(w); state && state->type == TYPE_WINDOW && state->appliedFrame)
        configureBuffer(*state, options.buffered);
    return SRET_OK;
}
API SkinH_SetMenuAlpha(int alpha) {
    options.menuAlpha = std::clamp(alpha, 0, 255);
    return SRET_OK;
}
API SkinH_SetFont(HWND w, HFONT font) {
    return setFont(w, font, false);
}
API SkinH_SetFontEx(HWND w, LPCSTR name, int h, int width, int weight, int italic, int under, int strike) {
    if (!IsWindow(w))
        return SRET_ERROR_PARAM;
    HFONT font = CreateFontA(h, width, 0, 0, weight, italic, under, strike, 0, 0, 0, 0, 0, name);
    return font ? setFont(w, font, true) : SRET_ERROR_CREATE;
}
API SkinH_SetBackColor(HWND w, int r, int g, int b) {
    return setColor(w, true, RGB(r, g, b));
}
API SkinH_SetForeColor(HWND w, int r, int g, int b) {
    return setColor(w, false, (r == -1 && g == -1 && b == -1) ? CLR_INVALID : RGB(r, g, b));
}
API SkinH_SetWindowMovable(HWND w, BOOL allowed) {
    return movable(w, allowed != 0);
}
API SkinH_SetTitleMenuBar(HWND w, BOOL enabled, int height, int top, int right) {
    return titleMenu(w, enabled != 0, height, top, right);
}
API SkinH_LockUpdate(HWND w, int lock) {
    return LockWindowUpdate(lock ? w : nullptr);
}
API SkinH_EnableTabCtrlItem(HWND w, int index, BOOL enabled) {
    return tabItem(w, index, enabled != 0);
}
API SkinH_SetAero(int enable) {
    options.aero.active = enable != 0;
    updateWindows();
    return 0;
}
API SkinH_AdjustAero(int a, int d, int sharp, int size, int x, int y, int r, int g, int b) {
    auto& o = options.aero;
    if (a)
        o.opacity = std::clamp(a, 1, 255);
    if (d)
        o.dark = std::clamp(d, 1, 255);
    if (sharp)
        o.sharp = std::clamp(sharp, 1, 20);
    if (size > 0 && size < 20)
        o.size = size;
    if (x)
        o.dx = std::clamp(x, -200, 200);
    if (y)
        o.dy = std::clamp(y, -200, 200);
    if (r != -1 && g != -1 && b != -1)
        o.color = RGB(r, g, b);
    return SkinH_SetAero(TRUE);
}
// This independent engine has no vendor license service or signature authority.
API SkinH_Auth(LPCSTR) {
    SetLastError(ERROR_NOT_SUPPORTED);
    return SRET_ERROR_INVALID;
}
API SkinH_VerifySign() {
    SetLastError(ERROR_NOT_SUPPORTED);
    return SRET_ERROR_INVALID;
}
