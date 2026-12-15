#ifndef _CRT_SECURE_NO_WARNINGS
#define _CRT_SECURE_NO_WARNINGS
#endif
#pragma once
#include "imgui.h"
#include <cstdlib>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>

namespace menu_fonts {
struct Faces {
    ImFont *secondary{}, *label{}, *heading{}, *brand{}, *pixel{}, *icons{}, *brands{};
};
inline Faces faces;
inline ImFont* Or(ImFont* face, ImFont* fallback) { return face ? face : fallback; }

// External font assets stay local. An explicit directory takes precedence.
inline void Load(ImGuiIO& io) {
    auto& atlas = *io.Fonts;
    if (atlas.Locked) return;
    namespace fs = std::filesystem;
    fs::path custom, shared;
    if (const auto* dir = std::getenv("ARCTIC_FONT_DIR")) custom = dir;
    if (const auto* home = std::getenv("USERPROFILE"))
        shared = fs::path(home) / "Documents" / "Cheating" / "NL" / "Neverlose-UI";
    auto load = [&](const char* name, float size, bool pixel = false) -> ImFont* {
        for (ImFont* font : atlas.Fonts)
            if (std::string_view(font->GetDebugName()) == name) return font;
        for (const auto& dir : {custom, shared, fs::path("Fonts"), fs::path("assets/fonts")}) {
            if (dir.empty()) continue;
            std::ifstream file(dir / name, std::ios::binary | std::ios::ate);
            const auto length = file.tellg();
            if (length < 1024 || length > 8388608) continue;
            const int bytes = static_cast<int>(length);
            auto* data = static_cast<char*>(ImGui::MemAlloc(bytes));
            if (!data) return nullptr;
            if (!file.seekg(0).read(data, bytes)) { ImGui::MemFree(data); continue; }
            ImFontConfig cfg;
            std::snprintf(cfg.Name, sizeof(cfg.Name), "%s", name);
            if (pixel) { cfg.PixelSnapH = true; cfg.OversampleH = cfg.OversampleV = 1; }
            return atlas.AddFontFromMemoryTTF(data, bytes, size, &cfg);
        }
        return nullptr;
    };
    faces.label = load("MuseoSansCyrl-500.otf", 18);
    faces.secondary = load("MuseoSansCyrl-300.otf", 16);
    faces.heading = load("MuseoSansCyrl-700.otf", 20);
    faces.brand = load("MuseoSansCyrl-900.otf", 24);
    faces.pixel = load("Newest_Pixel.ttf", 12, true);
    faces.icons = load("Font_Awesome_6_Pro_Regular.otf", 20);
    faces.brands = load("Font_Awesome_6_Brands_Regular.otf", 20);
    if (faces.label) io.FontDefault = faces.label;
}

inline bool Icon(ImDrawList* draw, ImVec2 centre, float size, ImU32 ink, ImWchar glyph, bool brand = false) {
    auto* font = brand ? faces.brands : faces.icons;
    if (!font || !glyph || !font->IsGlyphInFont(glyph)) return false;
    const char text[] = {char(0xe0 | (glyph >> 12)), char(0x80 | ((glyph >> 6) & 63)),
                         char(0x80 | (glyph & 63)), 0};
    const auto extent = font->CalcTextSizeA(size, 10000.f, 0.f, text);
    draw->AddText(font, size, {centre.x - extent.x * .5f, centre.y - extent.y * .5f}, ink, text);
    return true;
}
}
