#pragma once
#include "imgui.h"
#ifdef _WIN32
#include <windows.h>
#endif
#include <string>
#include <algorithm>
#include <cctype>

// Self-contained DLL resource loader: embeds the user's font as RCDATA.
// Add CsgoFontResource.rc to the DLL project as a Resource Compiler item.
#include "CsgoFontResource.h"

namespace csgo_icons {
inline ImFont* font = nullptr;
inline std::string lastError;
inline void Reset() {font=nullptr;lastError.clear();}

// Call after ImGui::CreateContext(), before the first font-atlas build/upload.
// 'module' must be the HMODULE of this DLL, NOT GetModuleHandle(nullptr).
#ifdef _WIN32
inline bool LoadFromResource(HMODULE module) {
    if (font) return true;
    if (!ImGui::GetCurrentContext()) {
        lastError = "ImGui context is not ready";
        return false;
    }
    if (!module) {
        lastError = "Missing DLL module handle";
        return false;
    }
    HRSRC resource = FindResourceW(module, MAKEINTRESOURCEW(IDR_CSGO_ICON_FONT), MAKEINTRESOURCEW(10));
    if (!resource) {
        lastError = "Embedded icon font resource not found";
        return false;
    }
    HGLOBAL loaded = LoadResource(module, resource);
    const DWORD bytes = SizeofResource(module, resource);
    const void* data = loaded ? LockResource(loaded) : nullptr;
    if (!data || !bytes) {
        lastError = "Could not read embedded icon font";
        return false;
    }
    ImFontConfig config{};
    // The resource data belongs to the module, not the ImGui font atlas.
    config.FontDataOwnedByAtlas = false;
    config.OversampleH = 2;
    config.OversampleV = 2;
    static const ImWchar ranges[] = { 0x41, 0x5A, 0x61, 0x7A, 0 };
    font = ImGui::GetIO().Fonts->AddFontFromMemoryTTF(
        const_cast<void*>(data), static_cast<int>(bytes), 20.f, &config, ranges);
    if (!font) {
        lastError = "Failed to register embedded icon font";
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

