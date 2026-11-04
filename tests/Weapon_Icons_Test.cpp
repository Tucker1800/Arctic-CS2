#include "../src/resources/CsgoWeaponIcons.h"
#include <cassert>
#include <cstdio>
int wmain(int argc,wchar_t** argv) {
    if(argc!=2) return 2;
    // Read embedded resources without executing the DLL or installing hooks.
    HMODULE module=LoadLibraryExW(argv[1],nullptr,LOAD_LIBRARY_AS_DATAFILE);
    assert(module);
    for(int cycle=0;cycle<2;++cycle) {
        ImGui::CreateContext();ImGui::GetIO().Fonts->AddFontDefault();
        assert(csgo_icons::LoadFromResource(module));
        unsigned char* pixels;int width,height;
        ImGui::GetIO().Fonts->GetTexDataAsRGBA32(&pixels,&width,&height);
        for(const char* weapon:{"ak47","awp","deagle","m4a1 silencer","usp silencer","knife"}) {
            const char glyph=csgo_icons::Glyph(weapon);
            assert(glyph && csgo_icons::font->IsGlyphInFont(glyph));
            char text[]{glyph,0};
            assert(csgo_icons::font->CalcTextSizeA(18.f,1000.f,0,text).x>0);
        }
        assert(csgo_icons::Glyph("weapon_m4a1_silencer")==csgo_icons::Glyph("m4a1 silencer"));
        assert(csgo_icons::Glyph("unknown")==0);
        csgo_icons::Reset();ImGui::DestroyContext();assert(!csgo_icons::font);
    }
    FreeLibrary(module);
    std::puts("PASS: embedded weapon font, common glyphs, sizing, aliases and context recreation");
}
