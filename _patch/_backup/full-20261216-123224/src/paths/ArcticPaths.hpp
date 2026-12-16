#pragma once
#include <windows.h>
#include <filesystem>

// The payload is manual-mapped and has no module path, so the host executable
// (cs2.exe, inside win64) is the only stable anchor for data files.
namespace arctic::paths {
inline std::filesystem::path GameDir() {
    static wchar_t buffer[32768]{};
    static bool ready = false;
    if (!ready) {
        ready = true;
        const DWORD n = GetModuleFileNameW(nullptr, buffer, 32768);
        if (!n || n >= 32768) buffer[0] = 0;
        else if (wchar_t* slash = wcsrchr(buffer, L'\\')) *slash = 0;
    }
    return std::filesystem::path(buffer);
}

inline std::filesystem::path TempDir() {
    wchar_t temp[MAX_PATH + 1]{};
    return GetTempPathW(MAX_PATH + 1, temp) ? std::filesystem::path(temp) : std::filesystem::path(L".");
}

inline std::filesystem::path DataFile(const wchar_t* name) {
    const auto dir = GameDir();
    return (dir.empty() ? TempDir() : dir) / name;
}

inline std::filesystem::path CollisionDir() {
    const auto dir = GameDir();
    return (dir.empty() ? TempDir() : dir) / L"collision";
}
} // namespace arctic::paths
