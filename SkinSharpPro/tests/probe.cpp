#define NOMINMAX
#include "../SkinH.h"
#include <cstdio>
#include <vector>
#include <fstream>
#include <algorithm>
#include <filesystem>
#include <cstdint>
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")
// probe DLL skin payload output, one isolated process per implementation
int wmain(int argc, wchar_t** argv) {
    if (argc != 5)
        return 1;
    std::ifstream skin(std::filesystem::path(argv[2]), std::ios::binary);
    std::ifstream raw(std::filesystem::path(argv[3]), std::ios::binary);
    std::ofstream output(std::filesystem::path(argv[4]), std::ios::binary);
    std::vector<BYTE> data(std::istreambuf_iterator<char>(skin), {});
    if (!raw || !output || data.empty())
        return 2;
    HMODULE mod = LoadLibraryW(argv[1]);
    if (!mod)
        return 3;
#define GET(fn)                                                                                                   \
    auto fn##Fn = reinterpret_cast<decltype(&fn)>(GetProcAddress(mod, #fn));                                      \
    if (!fn##Fn)                                                                                                  \
    return 4
    GET(SkinH_SetMode);
    GET(SkinH_AttachRes);
    GET(SkinH_AdjustHSV);
    GET(SkinH_NineBlt);
    GET(SkinH_GetIntMetric);
    GET(SkinH_Detach);
    SkinH_SetModeFn(FALSE);
    int status = SkinH_AttachResFn(data.data(), DWORD(data.size()), nullptr, 0, 0, 0);
    if (status) {
        printf("attach failed %d\n", status);
        return 5;
    }
    for (int i = 0; i < 25; i++) {
        int actual = SkinH_GetIntMetricFn(i), expected = 0;
        raw.seekg(320 + 4 * i);
        raw.read((char*)&expected, 4);
        if (actual != expected)
            return 6;
    }
    HDC dc = CreateCompatibleDC(nullptr);
    BITMAPINFO info{};
    constexpr int W = 512, H = 512;
    info.bmiHeader = {40, W, -H, 1, 32, BI_RGB};
    void* ptr = nullptr;
    HBITMAP image = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &ptr, nullptr, 0);
    if (!image)
        return 7;
    auto old = SelectObject(dc, image);
    const int settings[][3] = {{0, 0, 0}, {43, 20, 10}, {-120, -40, -25}, {0, 0, 0}};
    for (auto& a : settings) {
        if (SkinH_AdjustHSVFn(a[0], a[1], a[2]))
            return 8;
        for (int i = 0; i < 302; i++) {
            int dims[4]{};
            raw.seekg(0x32c + 72 * i);
            raw.read((char*)dims, 16);
            if (!raw || dims[2] > 400 || dims[3] > 400)
                return 9;
            for (int expand = 0; expand < 2; expand++) {
                int w = std::max(1, dims[2]) + expand * 37, h = std::max(1, dims[3]) + expand * 16;
                GdiFlush();
                auto* pix = static_cast<DWORD*>(ptr);
                for (int y = 0; y < h; y++)
                    std::fill_n(pix + W * y, w, 0x13579bu);
                if (!SkinH_NineBltFn(dc, 0, 0, w, h, i))
                    return 10;
                GdiFlush();
                for (int y = 0; y < h; y++) {
                    for (int x = 0; x < w; x++)
                        pix[y * W + x] &= 0xffffffu;
                    output.write((char*)(pix + y * W), 4 * w);
                }
            }
        }
    }
    SelectObject(dc, old);
    DeleteObject(image);
    DeleteDC(dc);
    SkinH_DetachFn();
    return output ? 0 : 11;
}
