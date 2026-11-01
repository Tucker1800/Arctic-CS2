#pragma once
#ifdef _WIN32
#include <windows.h>
#include <string>
#include <cctype>

namespace embedded_assets {
struct Bytes {
    const void* data = nullptr;
    DWORD size = 0;
    explicit operator bool() const { return data && size; }
};
// Resolve this module, never the host executable. Bytes remain valid until unload.
inline Bytes Find(std::string path) {
    for (char& c : path) {
        if (c == '\\') c = '/';
        c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    }
    const auto assets = path.rfind("ASSETS/");
    if (assets != std::string::npos) path.erase(0, assets);
    HMODULE module = nullptr;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                           GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           reinterpret_cast<LPCWSTR>(&Find), &module)) return {};
    for(char& c:path) if(!((c>='A' && c<='Z') || (c>='0' && c<='9'))) c='_';
    const std::string name = "ARCTIC_" + path;
    HRSRC resource = FindResourceA(module, name.c_str(), MAKEINTRESOURCEA(10));
    if (!resource) return {};
    const auto loaded = LoadResource(module, resource);
    return {loaded ? LockResource(loaded) : nullptr, SizeofResource(module, resource)};
}
inline std::string Text(const char* path) {
    const auto bytes = Find(path);
    return bytes ? std::string(static_cast<const char*>(bytes.data), bytes.size) : std::string{};
}
}
#endif
