#include "src/menu/MenuFonts.hpp"
#include <cstdio>
int main() {
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
    menu_fonts::Load(io);
    auto& f = menu_fonts::faces;
    int count = io.Fonts->Fonts.Size;
    if (count != 7 || io.FontDefault != f.label) return 1;
    menu_fonts::Load(io);
    if (io.Fonts->Fonts.Size != count) return 2;
    for (int glyph : {0xf007,0xf0ac,0xf06e,0xf0e7,0xf080,0xf15c,0xf53f,0xf013,0xf05b,0xf1fc,0xf1de,0xf02d,0xf0c0})
        if (!f.icons->IsGlyphInFont(glyph)) return 6;
    for (auto* font : {f.secondary, f.label, f.heading, f.brand})
        if (!font->IsGlyphInFont(0x0416)) return 7;
    for (auto* face : {f.secondary, f.label, f.heading, f.brand, f.pixel, f.icons, f.brands}) {
        if (!face) return 3;
        std::puts(face->GetDebugName());
        int ch = face == f.brands ? 0xf1b6 : face == f.icons ? 0xf007 : 'A';
        if (!face->IsGlyphInFont(ch)) return 4;
        auto* baked = face->GetFontBaked(16.f);
        if (!baked || !baked->FindGlyphNoFallback(ch)) return 5;
    }
    ImGui::DestroyContext();
}
