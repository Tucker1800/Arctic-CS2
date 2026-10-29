#include <windows.h>
#include <cstdio>

int wmain(int argc, wchar_t** argv) {
    if (argc < 2 || argc > 3) return 2;
    HMODULE dll=LoadLibraryW(argv[1]);
    if (!dll) { std::printf("LoadLibrary failed: %lu\n",GetLastError()); return 1; }
    auto stop=reinterpret_cast<void(*)()>(GetProcAddress(dll,"ArcticRequestStop"));
    if (!stop) return 3;
    if (argc == 3) Sleep(wcstoul(argv[2], nullptr, 10));
    stop();
    for (int i=0;i<500;++i) {
        if (!GetModuleHandleW(L"ArcticCS2Internal.dll")) {
            std::puts("PASS: DLL loaded, stop requested and worker unloaded it");
            return 0;
        }
        Sleep(20);
    }
    std::puts("FAIL: DLL did not unload after stop request");
    return 4;
}
