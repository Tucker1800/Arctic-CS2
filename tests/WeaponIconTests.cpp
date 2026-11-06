#include "src/resources/CsgoWeaponIcons.h"
#include <cstdio>
#include <stdexcept>
int wmain(int argc,wchar_t** argv) {
    const HMODULE source=argc>1?LoadLibraryExW(argv[1],nullptr,LOAD_LIBRARY_AS_DATAFILE_EXCLUSIVE|LOAD_LIBRARY_AS_IMAGE_RESOURCE):GetModuleHandleW(nullptr);
    auto* context=ImGui::CreateContext();
    try {
        if(!csgo_icons::LoadFromResource(source))throw std::runtime_error(csgo_icons::lastError);
        if(!ImGui::GetIO().Fonts->Build())throw std::runtime_error("Font atlas build failed");
        for(const char* weapon:{"ak47","awp","knife","m4a1_silencer","usp_silencer","mp9","deagle"}) {
            const char glyph=csgo_icons::Glyph(weapon);
            if(!glyph || !csgo_icons::font->IsGlyphInFont(static_cast<ImWchar>(glyph)))throw std::runtime_error("Missing weapon glyph");
        }
        std::puts("PASS: embedded weapon font loads, atlas builds, and rifle/sniper/knife/pistol/SMG glyphs exist");
    }catch(const std::exception& e){std::fprintf(stderr,"FAIL: %s\n",e.what());csgo_icons::Reset();ImGui::DestroyContext(context);if(argc>1 && source)FreeLibrary(source);return 1;}
    csgo_icons::Reset();ImGui::DestroyContext(context);if(argc>1 && source)FreeLibrary(source);return 0;
}
