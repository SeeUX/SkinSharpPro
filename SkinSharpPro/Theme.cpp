#include "Engine.h"
#include "third_party/lzma/LzmaDec.h"
#include <cstdlib>
#include <cmath>
#include <bcrypt.h>
#pragma comment(lib, "bcrypt.lib")

namespace pro {
BitmapDC::BitmapDC(HDC ref, int w, int h) {
    if (w > 0 && h > 0)
        select(ref, CreateCompatibleBitmap(ref, w, h));
}
bool BitmapDC::select(HDC ref, HBITMAP image) {
    bitmap = image;
    if (!bitmap)
        return false;
    dc = CreateCompatibleDC(ref);
    if (dc && (previous = SelectObject(dc, bitmap)) != nullptr)
        return true;
    if (dc)
        DeleteDC(dc);
    dc = nullptr;
    return false;
}
BitmapDC::~BitmapDC() {
    if (dc) {
        SelectObject(dc, previous);
        DeleteDC(dc);
    }
    if (bitmap)
        DeleteObject(bitmap);
}
Theme::~Theme() {
    if (draw)
        DrawDibClose(draw);
    if (background)
        DeleteObject(background);
    for (auto f : normal)
        if (f)
            DeleteObject(f);
    for (auto f : bold)
        if (f)
            DeleteObject(f);
}
namespace {
DWORD word32(const BYTE* p) {
    DWORD n;
    memcpy(&n, p, sizeof n);
    return n;
}
void* allocLz(ISzAllocPtr, size_t n) {
    return std::malloc(n);
}
void freeLz(ISzAllocPtr, void* p) {
    std::free(p);
}
const ISzAlloc allocator = {allocLz, freeLz};

// Compatibility with the legacy SHE password verifier, using Windows CNG.
bool accepted(const BYTE* check, LPCSTR password) {
    if (std::all_of(check, check + 16, [](BYTE b) { return !b; }))
        return true;
    if (!password)
        return false;
    BCRYPT_ALG_HANDLE provider{};
    if (BCryptOpenAlgorithmProvider(&provider, BCRYPT_MD5_ALGORITHM, nullptr, 0) < 0)
        return false;
    BYTE digest[16]{};
    auto status =
        BCryptHash(provider, nullptr, 0, (PUCHAR)password, ULONG(strlen(password)), digest, sizeof digest);
    BCryptCloseAlgorithmProvider(provider, 0);
    int diff = 0;
    for (int i = 0; i < 16; i++)
        diff |= (digest[i] ^ check[i]);
    SecureZeroMemory(digest, sizeof digest);
    return status >= 0 && diff == 0;
}

bool inside(const Part& p, int w, int h) {
    return !p.present() || (p.x >= 0 && p.y >= 0 && p.x <= w - p.w && p.y <= h - p.h);
}
bool valid(const Slice& s, int width, int height) {
    if (!s.base.present())
        return true;
    return inside(s.base, width, height) && inside(s.overlay, width, height) &&
           std::min({s.l, s.t, s.r, s.b}) >= 0 && s.l < s.base.w - s.r && s.t < s.base.h - s.b && s.dx >= -65536 &&
           s.dx <= 65536 && s.dy >= -65536 && s.dy <= 65536;
}
} // namespace

int Theme::load(const BYTE* file, size_t len, LPCSTR password) {
    if (!file || len < 20 || len > limit || memcmp(file, ".SHE", 4))
        return SRET_ERROR_FORMAT;
    if (file[4] != 0 || file[5] != 3)
        return SRET_ERROR_VERSION;
    const DWORD size = word32(file + 6);
    if (size < 364 || size > limit || word32(file + 11) > limit)
        return SRET_ERROR_FORMAT;
    std::vector<BYTE> bytes(size);
    SizeT count = size, compressed = len - 15;
    ELzmaStatus status{};
    const auto result = LzmaDecode(bytes.data(), &count, file + 15, &compressed, file + 10, 5, LZMA_FINISH_ANY,
                                   &status, &allocator);
    if (result != SZ_OK || count != size)
        return SRET_ERROR_FORMAT;
    if (!accepted(bytes.data(), password))
        return SRET_ERROR_PASSWORD;

    size_t cursor = 320;
    auto read = [&](int i, void* dst, size_t cap, size_t item) {
        const size_t n = word32(bytes.data() + 272 + i * 4);
        if (n > (size - 44 - cursor) / item)
            return false;
        memcpy(dst, bytes.data() + cursor, std::min(cap, n) * item);
        cursor += n * item;
        return true;
    };
    if (!read(0, orig.metrics.data(), 25, 4) || !read(1, orig.colors.data(), 64, 4) ||
        !read(2, orig.pairs.data(), 15, 8) || !read(3, &orig.rect, 1, 16) ||
        !read(4, orig.slices.data(), 302, 72) || !read(5, orig.fonts.data(), 13, 76))
        return SRET_ERROR_FORMAT;
    memcpy(&bmi, bytes.data() + cursor, sizeof bmi);
    cursor += sizeof bmi;
    const auto& head = bmi.bmiHeader;
    const int w = head.biWidth, h = head.biHeight, depth = head.biBitCount;
    if (head.biSize != 40 || head.biCompression != BI_RGB || head.biPlanes != 1 || (depth != 24 && depth != 32) ||
        w <= 0 || h <= 0 || w > 32768 || h > 32768 || size - cursor != size_t((w * depth + 31) / 32 * 4) * h)
        return SRET_ERROR_CREATE;
    for (const auto& s : orig.slices)
        if (!valid(s, w, h))
            return SRET_ERROR_FORMAT;
    original.assign(bytes.data() + cursor, bytes.data() + size);
    void* data = nullptr;
    HBITMAP bmp = CreateDIBSection(nullptr, &bmi, DIB_RGB_COLORS, &data, nullptr, 0);
    if (!source.select(nullptr, bmp) || !data)
        return SRET_ERROR_CREATE;
    bits = static_cast<BYTE*>(data);
    memcpy(bits, original.data(), original.size());
    draw = DrawDibOpen();
    if (!draw)
        return SRET_ERROR_CREATE;
    table = orig;
    for (int i = 0; i < 13; i++) {
        auto spec = orig.fonts[i].font;
        if (!spec.lfFaceName[0])
            continue;
        spec.lfFaceName[LF_FACESIZE - 1] = 0;
        spec.lfWeight = FW_NORMAL;
        normal[i] = CreateFontIndirectA(&spec);
        spec.lfWeight = FW_BOLD;
        bold[i] = CreateFontIndirectA(&spec);
    }
    NONCLIENTMETRICSW metrics{sizeof(metrics)};
    if (SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof(metrics), &metrics, 0)) {
        auto fallback = [&](int index, LOGFONTW lf) {
            if (!normal[index]) {
                lf.lfWeight = FW_NORMAL;
                normal[index] = CreateFontIndirectW(&lf);
            }
            if (!bold[index]) {
                lf.lfWeight = FW_BOLD;
                bold[index] = CreateFontIndirectW(&lf);
            }
        };
        fallback(0, metrics.lfCaptionFont);
        fallback(1, metrics.lfSmCaptionFont);
        fallback(2, metrics.lfMenuFont);
        fallback(3, metrics.lfMenuFont);
        fallback(9, metrics.lfStatusFont);
    }
    brush();
    return SRET_OK;
}

void Theme::brush() {
    if (background)
        DeleteObject(background);
    background = nullptr;
    const auto& p = table.slices[271].base;
    if (p.present()) {
        BitmapDC tile(source.dc, p.w, p.h);
        if (tile.dc && BitBlt(tile.dc, 0, 0, p.w, p.h, source.dc, p.x, p.y, SRCCOPY))
            background = CreatePatternBrush(tile.bitmap);
    }
    if (!background)
        background = CreateSolidBrush(GetSysColor(COLOR_BTNFACE));
}

namespace {
// SkinH works in HSL with 8-bit lookup indices, then applies brightness to RGB.
COLORREF transform(COLORREF c, int hue, int sat, int bri) {
    const int r = GetRValue(c), g = GetGValue(c), b = GetBValue(c);
    const int lo = std::min({r, g, b}), hi = std::max({r, g, b});
    const double l = (lo + hi) * 0.5 / 255.0;
    double angle = 0, s = 0;
    if (hi != lo) {
        const double maxv = hi / 255.0, minv = lo / 255.0, delta = maxv - minv;
        s = delta / (l >= 0.5 ? 2.0 - maxv - minv : maxv + minv);
        angle = (hi == r   ? (g - b) / 255.0 / delta
                 : hi == g ? (b - r) / 255.0 / delta + 2
                           : (r - g) / 255.0 / delta + 4) /
                6.0;
        if (angle < 0)
            angle += 1.0;
    }
    int h = std::clamp(int(angle * 255), 0, 255) + hue * 255 / 360;
    if (h < 0)
        h += 255;
    if (h > 255)
        h -= 255;
    s = std::min(255, std::clamp(int(s * 255), 0, 255) * (255 + 255 * sat / 100) / 255) / 255.0;
    const double high = l >= 0.5 ? s + l - s * l : (s + 1) * l, low = 2 * l - high;
    auto channel = [&](double x) {
        if (x < 0)
            x += 6;
        if (x > 6)
            x -= 6;
        const double v = x < 1   ? (high - low) * x + low
                         : x < 3 ? high
                         : x < 4 ? (high - low) * (4 - x) + low
                                 : low;
        const int k = std::clamp(int(v * 255), 0, 255);
        return std::clamp(k + (bri > 0 ? (255 - k) : k) * bri / 200, 0, 255);
    };
    const double a = (h / 255.0) * 6.0;
    return RGB(channel(a + 2), channel(a), channel(a - 2));
}
} // namespace
int Theme::adjust(int h, int s, int b) {
    if (h < -180 || h > 180 || s < -100 || s > 100 || b < -100 || b > 100)
        return SRET_ERROR_PARAM;
    if (h == hue && s == sat && b == bri)
        return SRET_OK;
    hue = h;
    sat = s;
    bri = b;
    GdiFlush();
    table = orig;
    memcpy(bits, original.data(), original.size());
    // Even a reset after a prior adjustment goes through 8-bit HSL quantization.
    {
        const auto& head = bmi.bmiHeader;
        const int step = head.biBitCount / 8, stride = (head.biWidth * step + 3) & ~3;
        for (int y = 0; y < head.biHeight; y++) {
            BYTE* p = bits + y * stride;
            for (int x = 0; x < head.biWidth; x++, p += step) {
                const auto v = transform(RGB(p[2], p[1], p[0]), h, s, b);
                p[0] = GetBValue(v);
                p[1] = GetGValue(v);
                p[2] = GetRValue(v);
            }
        }
        auto change = [&](COLORREF& k) {
            if (k)
                k = transform(k, h, s, b);
        };
        for (auto& c : table.colors)
            change(c);
        for (auto& rec : table.slices) {
            change(rec.base.key);
            change(rec.overlay.key);
        }
    }
    brush();
    return SRET_OK;
}
} // namespace pro
