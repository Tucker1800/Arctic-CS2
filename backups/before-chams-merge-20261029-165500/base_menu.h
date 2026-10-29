#pragma once
struct ImFont;

// UI-only preview. Call Configure() after ImGui::CreateContext(), then
// Render() once between ImGui::NewFrame() and ImGui::Render().
namespace base_ui {
struct LiveEspSettings {
    bool enabled, box2d, name, health, teamCheck, box3d;
    unsigned int boxColour, nameColour, healthColour;
    bool snapLines = false, distanceLabel = false;
    float maxDistance = 0.f;
    unsigned int snapColour = 0, distanceColour = 0;
    bool droppedWeapons = false;
    unsigned int weaponWorldColour = 0;
    bool playerWeapon = false, defuseKit = false, chickens = false, hostages = false, droppedBomb = false;
    unsigned int playerWeaponColour = 0, kitColour = 0, chickenColour = 0, hostageColour = 0, bombColour = 0;
    bool radar = false;
    unsigned int radarColour = 0;
    bool experimentalGlow = false;
    unsigned int glowColour = 0;
    bool experimentalTint = false;
    unsigned int tintColour = 0;
};
LiveEspSettings GetLiveEspSettings();
struct LiveChamsSettings {
    int style=0; // Off, Flat, Shaded, Glow
    bool visible=true, behindWalls=false;
    unsigned visibleColour=0, hiddenColour=0;
};
LiveChamsSettings GetLiveChamsSettings();

void Configure();
void Reset();
void SetTitle(const char* title, const char* subtitle);
void SetTitleFont(ImFont* font);
void Render(bool* visible, bool* stopRequested);
}
