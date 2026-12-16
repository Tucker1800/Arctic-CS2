#include "src/runtime/Lazy_Static.h"
#pragma once
#include "imgui.h"
#ifdef _WIN32
#include <windows.h>
#endif
#include <string>
#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cwchar>
#include <vector>

// Self-contained DLL resource loader: embeds the user's font as RCDATA.
// Add src/resources/CsgoFontResource.rc to the DLL project as a Resource Compiler item.
#include "src/resources/CsgoFontResource.h"

namespace csgo_icons {
inline ImFont* font = nullptr;
inline std::string lastError;
inline void Reset() {font=nullptr;lastError.clear();}

#ifdef _WIN32
// Backing store for the disk fallback. The atlas does not own the data, so it has
// to outlive the call and must not move.
inline std::vector<std::uint8_t>& DiskBuffer() {
    auto& buffer = arctic::lazyStatic<std::vector<std::uint8_t>>();
    return buffer;
}

// Reads 'leaf' from the directory holding the host executable. A mapper that strips
// .rsrc leaves no resource to find, and the asset root is that same directory.
inline bool ReadFromExeDir(const wchar_t* leaf, const void*& data, std::size_t& size) {
    if (!leaf) return false;

    wchar_t dir[MAX_PATH];
    const DWORD len = GetModuleFileNameW(nullptr, dir, DWORD(std::size(dir)));
    if (!len || len >= DWORD(std::size(dir))) return false;

    wchar_t* slash = nullptr;
    for (wchar_t* p = dir; *p; ++p)
        if (*p == L'\\' || *p == L'/') slash = p;
    if (!slash) return false;
    slash[1] = 0;   // keep the separator

    wchar_t path[MAX_PATH];
    if (std::wcslen(dir) + std::wcslen(leaf) >= std::size(path)) return false;
    wcscpy_s(path, dir);
    wcscat_s(path, leaf);

    const HANDLE file = CreateFileW(path, GENERIC_READ,
        FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING,
        FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return false;

    LARGE_INTEGER fileSize{};
    if (!GetFileSizeEx(file, &fileSize) || fileSize.QuadPart <= 0
        || fileSize.QuadPart > 8 * 1024 * 1024) {
        CloseHandle(file);
        return false;
    }

    auto& buffer = DiskBuffer();
    buffer.resize(std::size_t(fileSize.QuadPart));

    DWORD read = 0;
    const BOOL ok = ReadFile(file, buffer.data(), DWORD(buffer.size()), &read, nullptr);
    CloseHandle(file);
    if (!ok || read != buffer.size()) { buffer.clear(); return false; }

    data = buffer.data();
    size = buffer.size();
    return true;
}
#endif

// Call after ImGui::CreateContext(), before the first font-atlas build/upload.
// 'module' must be the HMODULE of this DLL, NOT GetModuleHandle(nullptr).
#ifdef _WIN32
inline bool LoadFromResource(HMODULE module, const wchar_t* diskLeaf = nullptr) {
    if (font) return true;
    if (!ImGui::GetCurrentContext()) {
        lastError = "ImGui context is not ready";
        return false;
    }
    if (!module) {
        lastError = "Missing DLL module handle";
        return false;
    }

    const void* data = nullptr;
    DWORD bytes = 0;
    const HRSRC resource = FindResourceW(module, MAKEINTRESOURCEW(IDR_CSGO_ICON_FONT), MAKEINTRESOURCEW(10));
    if (resource) {
        const HGLOBAL loaded = LoadResource(module, resource);
        bytes = SizeofResource(module, resource);
        data = loaded ? LockResource(loaded) : nullptr;
    }

    if (!data || !bytes) {
        // No .rsrc in the image: read the same font from beside the executable.
        static const wchar_t* const candidates[] = {
            L"csgo_icon_font.ttf", L"csgo_icons.ttf", L"icons.ttf", L"weapon_icons.ttf"
        };
        const void* diskData = nullptr;
        std::size_t diskSize = 0;
        bool fromDisk = diskLeaf ? ReadFromExeDir(diskLeaf, diskData, diskSize) : false;

        for (std::size_t i = 0; !fromDisk && i < std::size(candidates); ++i)
            fromDisk = ReadFromExeDir(candidates[i], diskData, diskSize);

        if (!fromDisk) {
            lastError = "Icon font not in resources and not on disk";
            return false;
        }
        data = diskData;
        bytes = DWORD(diskSize);
    }

    ImFontConfig config{};
    // Neither the resource nor the disk buffer is owned by the atlas.
    config.FontDataOwnedByAtlas = false;
    config.OversampleH = 2;
    config.OversampleV = 2;
    static const ImWchar ranges[] = { 0x41, 0x5A, 0x61, 0x7A, 0 };
    font = ImGui::GetIO().Fonts->AddFontFromMemoryTTF(
        const_cast<void*>(data), static_cast<int>(bytes), 20.f, &config, ranges);
    if (!font) {
        lastError = "Failed to register icon font";
        return false;
    }
    lastError.clear();
    return true;
}
#endif // _WIN32
inline char Glyph(std::string weapon) {
    std::transform(weapon.begin(), weapon.end(), weapon.begin(), [](unsigned char c){return char(std::tolower(c));});
    if(weapon.rfind("weapon_",0)==0) weapon.erase(0,7);
    std::replace(weapon.begin(),weapon.end(),'_',' ');
    // Mapping verified against the supplied font's visible glyphs.
    if(weapon == "ak47") return 'A';
    if(weapon == "aug") return 'B';
    if(weapon == "awp") return 'C';
    if(weapon == "c4") return 'D';
    if(weapon == "deagle") return 'E';
    if(weapon == "elite") return 'F';
    if(weapon == "famas") return 'G';
    if(weapon == "fiveseven") return 'H';
    if(weapon == "flashbang") return 'I';
    if(weapon == "g3sg1") return 'J';
    if(weapon == "glock") return 'K';
    if(weapon == "hegrenade") return 'L';
    if(weapon == "hkp2000") return 'f';
    if(weapon == "m249") return 'M';
    if(weapon == "m4a1") return 'N';
    if(weapon == "sg556" || weapon == "sg553" || weapon == "sg 553") return 'O';
    if(weapon == "m4a1 silencer") return 'R';
    if(weapon == "mac10") return 'P';
    if(weapon == "p90") return 'Q';
    if(weapon == "molotov") return 'm';
    if(weapon == "incgrenade") return 'm';
    if(weapon == "smokegrenade") return 'S';
    if(weapon == "mp5sd") return 'T';
    if(weapon == "mag7") return 'U';
    if(weapon == "galilar") return 'V';
    if(weapon == "negev") return 'W';
    if(weapon == "mp7") return 'X';
    if(weapon == "scar20") return 'Y';
    if(weapon == "sawedoff") return 'a';
    if(weapon == "ump45") return 'b';
    if(weapon == "p250") return 'c';
    if(weapon == "nova") return 'd';
    if(weapon == "ssg08") return 'e';
    if(weapon == "usp silencer") return 'g';
    if(weapon == "decoy") return 'j';
    if(weapon == "taser") return 'h';
    if(weapon == "xm1014") return 's';
    if(weapon == "mp9") return 'o';
    if(weapon == "tec9") return 'r';
    if(weapon == "bizon") return 'Z';
    if(weapon == "cz75a") return 'i';
    if(weapon == "revolver") return 's';
    if(weapon.find("knife") != std::string::npos || weapon.find("bayonet") != std::string::npos) return 'v';
    return '\0'; // Fall back to text for anything not present in this font.
}
}