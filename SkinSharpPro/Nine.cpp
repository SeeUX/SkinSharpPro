#include "Engine.h"
#include <cstdlib>

namespace pro {
namespace {
// The phase is anchored to the destination, so partial repaints produce
// identical pixels. One threshold for R,G,B keeps neutral gradients neutral.
constexpr BYTE bayer[8][8] = {{0, 48, 12, 60, 3, 51, 15, 63}, {32, 16, 44, 28, 35, 19, 47, 31},
                              {8, 56, 4, 52, 11, 59, 7, 55},  {40, 24, 36, 20, 43, 27, 39, 23},
                              {2, 50, 14, 62, 1, 49, 13, 61}, {34, 18, 46, 30, 33, 17, 45, 29},
                              {10, 58, 6, 54, 9, 57, 5, 53},  {42, 26, 38, 22, 41, 25, 37, 21}};
// A glossy face often has a hard reflection between two soft gradients.
// Use the original atlas so color adjustments cannot move that edge.
int glossSplit(const Theme& theme, const Slice& rec, bool vertical) {
    const auto& p = rec.base;
    const int w = p.w - rec.l - rec.r, h = p.h - rec.t - rec.b;
    const int length = vertical ? h : w, across = vertical ? w : h;
    if (length < 4 || across < 1)
        return 0;
    const auto& head = theme.bmi.bmiHeader;
    const int bytes = head.biBitCount / 8, stride = (head.biWidth * bytes + 3) & ~3;
    const auto start = theme.original.data() + (head.biHeight - 1 - p.y - rec.t) * stride + (p.x + rec.l) * bytes;
    const int step = vertical ? -stride : bytes, cross = vertical ? bytes : -stride;
    auto keyed = [&](const BYTE* pixel) { return p.key && RGB(pixel[2], pixel[1], pixel[0]) == p.key; };
    auto difference = [&](const BYTE* a, const BYTE* b) {
        return std::max({std::abs(a[0] - b[0]), std::abs(a[1] - b[1]), std::abs(a[2] - b[2])});
    };
    // Require a jump stronger than the neighboring slopes on a majority
    // of scan lines. Ignore holes, borders and ordinary continuous ramps.
    const int lines = std::min(5, across);
    const int margin = std::max(2, (length + 3) / 4);
    int best = 0, split = 0;
    for (int i = margin; i <= length - margin; ++i) {
        int votes = 0, score = 0;
        for (int j = 0; j < lines; ++j) {
            const auto b = start + i * step + ((2 * j + 1) * across / (2 * lines)) * cross;
            const auto a = b - step;
            if (keyed(a) || keyed(b) || keyed(a - step) || keyed(b + step))
                continue;
            const int jump = difference(a, b);
            const int contrast = 2 * jump - difference(a - step, a) - difference(b, b + step);
            if (jump >= 6 && contrast >= std::max(6, jump / 2)) {
                ++votes;
                score += contrast;
            }
        }
        if (votes * 2 > lines && score > best) {
            best = score;
            split = i;
        }
    }
    return split;
}
struct Sample {
    int a, b, f;
    Sample() = default;
    Sample(int i, int src, int dst, int split) {
        int offset = 0;
        if (split) {
            const int cut = int((int64_t(split) * dst + src / 2) / src);
            if (i < cut) {
                src = split;
                dst = cut;
            } else {
                offset = split;
                i -= cut;
                src -= split;
                dst -= cut;
            }
        }
        // Interpolate between the endpoints of this stretchable patch only.
        // No texel from an adjoining atlas sprite can enter the filter.
        const int pos = dst == 1 ? (src - 1) * 128 : int(int64_t(i) * (src - 1) * 256 / (dst - 1));
        a = offset + (pos >> 8);
        b = std::min(a + 1, offset + src - 1);
        f = pos & 255;
    }
};
inline DWORD mix4(DWORD a, DWORD b, DWORD c, DWORD d, int fx, int fy, int bias) {
    if (a == b && c == d && a == c)
        return a;
    auto channel = [&](int shift) {
        auto value = [&](DWORD p) { return int((p >> shift) & 255); };
        const int low = value(a) * (256 - fx) + value(b) * fx;
        const int high = value(c) * (256 - fx) + value(d) * fx;
        return DWORD((low * (256 - fy) + high * fy + bias) >> 16) << shift;
    };
    return channel(0) | channel(8) | channel(16);
}
bool smoothStretch(const Theme& theme, HDC target, int x, int y, int w, int h, int u, int v, int sw, int sh,
                   COLORREF key, bool masked, int splitX, int splitY) {
    if (int64_t(w) * h > 16 * 1024 * 1024)
        return false;
    BITMAPINFO info{};
    info.bmiHeader = {sizeof(BITMAPINFOHEADER), w, -h, 1, 32, BI_RGB};
    void* data{};
    BitmapDC surface;
    if (!surface.select(target, CreateDIBSection(nullptr, &info, DIB_RGB_COLORS, &data, nullptr, 0)))
        return false;
    const auto& hdr = theme.bmi.bmiHeader;
    const int bytes = hdr.biBitCount / 8, stride = (hdr.biWidth * bytes + 3) & ~3;
    const auto pixel = [&](const BYTE* row, int col) {
        const BYTE* p = row + col * bytes;
        return DWORD(p[0]) | (DWORD(p[1]) << 8) | (DWORD(p[2]) << 16);
    };
    const DWORD transparent = RGB(GetBValue(key), GetGValue(key), GetRValue(key));
    const auto origin = theme.bits + (hdr.biHeight - 1 - v) * stride + u * bytes;
    // Build the horizontal map once per patch. Fall back to legacy stretching
    // if scratch storage cannot be obtained.
    auto map = std::unique_ptr<Sample[]>(new (std::nothrow) Sample[w]);
    if (!map)
        return false;
    for (int i = 0; i < w; i++)
        map[i] = Sample(i, sw, w, splitX);
    for (int j = 0; j < h; j++) {
        Sample row(j, sh, h, splitY);
        auto p = origin - row.a * stride, q = origin - row.b * stride;
        auto out = static_cast<DWORD*>(data) + j * w;
        for (int i = 0; i < w; i++) {
            const auto [l, r, fx] = map[i];
            DWORD a = pixel(p, l), b = pixel(p, r), c = pixel(q, l), d = pixel(q, r);
            const DWORD nearest = row.f < 128 ? (fx < 128 ? a : b) : (fx < 128 ? c : d);
            if (masked) {
                // Keep the binary outline and never interpolate the key color.
                if (nearest == transparent) {
                    out[i] = transparent;
                    continue;
                }
                if (a == transparent)
                    a = nearest;
                if (b == transparent)
                    b = nearest;
                if (c == transparent)
                    c = nearest;
                if (d == transparent)
                    d = nearest;
            }
            const int bias = bayer[(j + y) & 7][(i + x) & 7] * 1024 + 512;
            DWORD result = mix4(a, b, c, d, fx, row.f, bias);
            out[i] = (masked && result == transparent) ? nearest : result;
        }
    }
    if (masked)
        return TransparentBlt(target, x, y, w, h, surface.dc, 0, 0, w, h, key) != FALSE;
    return BitBlt(target, x, y, w, h, surface.dc, 0, 0, SRCCOPY) != FALSE;
}
} // namespace
bool Theme::paint(HDC dst, RECT area, int index) const {
    if (!dst || index < 0 || index >= int(table.slices.size()))
        return false;
    const Slice& rec = table.slices[index];
    const Part& p = rec.base;
    const auto width = int64_t(area.right) - area.left, height = int64_t(area.bottom) - area.top;
    if (!p.present() || width <= 0 || height <= 0 || width > 65536 || height > 65536)
        return false;
    if (area.left < -1000000 || area.top < -1000000 || area.right > 1000000 || area.bottom > 1000000)
        return false;
    // Use the same seam on all three patches of a stretched row or column.
    const int splitX = options.smooth && width > p.w ? glossSplit(*this, orig.slices[index], false) : 0;
    const int splitY = options.smooth && height > p.h ? glossSplit(*this, orig.slices[index], true) : 0;
    auto blit = [&](int x, int y, int w, int h, int u, int v, int sw, int sh, COLORREF key, bool masked,
                    bool filter = false) {
        if (w <= 0 || h <= 0 || sw <= 0 || sh <= 0)
            return;
        if (w == sw && h == sh) {
            if (masked)
                TransparentBlt(dst, x, y, w, h, source.dc, u, v, sw, sh, key);
            else
                BitBlt(dst, x, y, w, h, source.dc, u, v, SRCCOPY);
            return;
        }
        if (options.smooth && filter && (w > sw || h > sh) && (sw > 1 || sh > 1) &&
            smoothStretch(*this, dst, x, y, w, h, u, v, sw, sh, key, masked, w > sw ? splitX : 0,
                          h > sh ? splitY : 0))
            return;
        auto stretch = [&](HDC dc, int left, int top) {
            if (!DrawDibDraw(draw, dc, left, top, w, h, const_cast<BITMAPINFOHEADER*>(&bmi.bmiHeader), bits, u, v,
                             sw, sh, 0x1000))
                StretchBlt(dc, left, top, w, h, source.dc, u, v, sw, sh, SRCCOPY);
        };
        if (!masked) {
            stretch(dst, x, y);
            return;
        }
        BitmapDC temp(dst, w, h);
        if (!temp.dc)
            return;
        stretch(temp.dc, 0, 0);
        TransparentBlt(dst, x, y, w, h, temp.dc, 0, 0, w, h, key);
    };
    const int l = rec.l, t = rec.t, r = rec.r, b = rec.b;
    const int sx[] = {p.x, p.x + l, p.x + p.w - r, p.x + p.w};
    const int sy[] = {p.y, p.y + t, p.y + p.h - b, p.y + p.h};
    const int dx[] = {area.left, area.left + l, area.right - r, area.right};
    const int dy[] = {area.top, area.top + t, area.bottom - b, area.bottom};
    const auto m = rec.mode;
    const DWORD repeats[] = {0, m / 10000, 0, m / 1000 % 10, m / 100 % 10, m / 10 % 10, 0, m % 10, 0};
    for (int j = 0; j < 3; j++)
        for (int i = 0; i < 3; i++) {
            const int sw = sx[i + 1] - sx[i], sh = sy[j + 1] - sy[j];
            const int dw = dx[i + 1] - dx[i], dh = dy[j + 1] - dy[j];
            if (sw <= 0 || sh <= 0 || dw <= 0 || dh <= 0)
                continue;
            if (!repeats[3 * j + i]) {
                blit(dx[i], dy[j], dw, dh, sx[i], sy[j], sw, sh, p.key, p.key != 0, true);
            } else {
                RECT clip{};
                if (GetClipBox(dst, &clip) == NULLREGION)
                    continue;
                const int firstX = std::max(0, int(clip.left) - dx[i]) / sw * sw;
                const int firstY = std::max(0, int(clip.top) - dy[j]) / sh * sh;
                for (int y = firstY; y < dh && dy[j] + y < clip.bottom; y += sh)
                    for (int x = firstX; x < dw && dx[i] + x < clip.right; x += sw) {
                        int cw = std::min(sw, dw - x), ch = std::min(sh, dh - y);
                        // The transparent tail uses the full source tile when scaling.
                        blit(dx[i] + x, dy[j] + y, cw, ch, sx[i], sy[j], p.key ? sw : cw, p.key ? sh : ch, p.key,
                             p.key != 0);
                    }
            }
        }
    const auto& o = rec.overlay;
    if (o.present()) {
        if (m & 0xf00000)
            blit(area.left, area.top, int(width), int(height), o.x, o.y, o.w, o.h, o.key, true);
        else
            blit((area.left + area.right) / 2 - o.w / 2 + rec.dx, (area.top + area.bottom) / 2 - o.h / 2 + rec.dy,
                 o.w, o.h, o.x, o.y, o.w, o.h, o.key, true);
    }
    return true;
}
} // namespace pro
