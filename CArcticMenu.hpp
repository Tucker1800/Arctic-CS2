#pragma once

// Arctic five-tab menu: ImGui-only visual preview.
// Controls affect local previews; Skin Changer presets use local files.
struct ImFont;
void ConfigureArcticMenuFonts(ImFont* regular, ImFont* semibold);

class CArcticMenu final
{
public:
    auto OnRenderMenu(bool* visible = nullptr) -> void;
};

auto GetArcticMenu() -> CArcticMenu*;

// Screen-space rectangle of the draggable ImGui panel, for screenshot cropping.
struct ArcticMenuBounds { float x = 0.f, y = 0.f, width = 0.f, height = 0.f; };
bool GetArcticMenuBounds(ArcticMenuBounds& output);
