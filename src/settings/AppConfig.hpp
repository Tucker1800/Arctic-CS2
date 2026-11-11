#pragma once
#include "imgui.h"
#include <string>
#include <filesystem>

struct AppConfig
{   // General settings
    int tab = 2;
    bool searchOpen = false;
    bool focusSearch = false;
    char searchText[96]{};
    int previewTeam = 0;
    bool animations = false;
    ImVec4 customAccent = ImVec4(.43f, .57f, 1.f, 1.f);
    std::string aimKeyLabel = "Mouse 2 (Right)";
    bool capturingAimKey = false;
    int captureStartedFrame = -1;
    bool aimEnabled = false;
    bool visibilityCheck = false;
    bool targetTeam = false;
    bool ignoreFlash = false;
    bool drawFov = false;
    int aimMode = 2;
    int targetBone = 0;
    float fov = 78.f;
    float smoothing = 5.5f;

    bool espEnabled = false;
    bool playerBoxes = false;
    bool skeleton = false;
    bool names = false;
    bool health = false;
    bool distance = false;
    bool glow = false;
    bool visibleOnly = false;
    int boxStyle = 0;
    int espTeam = 0;

    bool bunnyHop = false;
    bool autoStrafe = false;
    bool recoilCrosshair = false;
    bool hitMarker = false;
    bool spectatorList = false;
    bool watermark = false;
    bool noScope = false;
    bool soundIndicators = false;

    int weapon = 0;
    int paint = 0;
    float wear = 0.08f;
    int seed = 17;
    bool statTrak = false;
    bool customName = false;

    int accentChoice = 0;
    float opacity = 0.97f;
    bool subtleGlow = false;
    bool compactLabels = false;
};


AppConfig& Config();

bool LoadConfig();

bool SaveConfig();

std::filesystem::path ConfigDirectory();

const std::string& ConfigStatus();
