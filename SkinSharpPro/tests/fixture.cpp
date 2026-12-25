#include "../SkinH.h"
#include <cstdio>
int wmain(int argc, wchar_t** argv) {
    if (argc != 2)
        return 1;
    HMODULE lib = LoadLibraryW(argv[1]);
    if (!lib)
        return 2;
    auto load = reinterpret_cast<decltype(&SkinH_AttachEx)>(GetProcAddress(lib, "SkinH_AttachEx"));
    auto release = reinterpret_cast<decltype(&SkinH_Detach)>(GetProcAddress(lib, "SkinH_Detach"));
    if (!load || !release)
        return 3;
    int absent = load("obj\\known.she", nullptr);
    int present = load("obj\\known.she", "fixture-01");
    printf("SHE fixture: missing=%d supplied=%d\n", absent, present);
    release();
    return absent == 1 && present == 0 ? 0 : 4;
}
