#include "src/menu/InterFonts.hpp"
#include <cstdio>
#include <initializer_list>

int main() {
    for (bool fallback : {false, true}) {
        ImGui::CreateContext();
        auto& io = ImGui::GetIO();
        io.IniFilename = nullptr;
        ImFont* regular = fallback ? io.Fonts->AddFontDefault() : nullptr;
        ImFont *bold = nullptr, *medium = nullptr, *semi = nullptr;
        arctic_inter::Configure(io, regular, bold, medium, semi);
        if (!regular || io.FontDefault != regular) return 1;
        const int count = io.Fonts->Fonts.Size;
        arctic_inter::Configure(io, regular, bold, medium, semi);
        if (io.Fonts->Fonts.Size != count) return 2;
        unsigned char* pixels = nullptr;
        int width = 0, height = 0;
        io.Fonts->GetTexDataAsRGBA32(&pixels, &width, &height);
        if (!pixels || width <= 0 || height <= 0) return 3;
        for (auto* font : {regular, bold, medium, semi}) {
            if (!font || std::strncmp(font->GetDebugName(), "Inter-", 6)) return 4;
            for (int c = 32; c < 127; ++c)
                if (!font->IsGlyphInFont(c)) return 5;
            if (font->CalcTextSizeA(16, 1000, 0, "WWW").x <= font->CalcTextSizeA(16, 1000, 0, "iii").x)
                return 6;
            std::puts(font->GetDebugName());
        }
        ImGui::DestroyContext();
    }
}
