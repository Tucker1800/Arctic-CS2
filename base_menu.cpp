#include "base_menu.h"
#include "skin_changer.h"
#include "imgui.h"
#ifdef _WIN32
#include "CsgoWeaponIcons.h"
#endif
#include <algorithm>
#include <fstream>
#include <string>
#include <cstdlib>

namespace {
    // Five pages in the same order as the sidebar and icon switch.
    int activeTab = 1;
    int activeProfile = 0;
    bool profileSaved = false;
    std::string menuTitle = "CS2";
    std::string menuSubtitle = "EXTERNAL";
    ImFont* gTitleFont = nullptr;

    const char* tabs[5] = { "Aimbot", "ESP", "Skin Changer", "Misc", "Settings" };

    // Boolean flags
    bool espEnabled = false;
    bool espLeft[4] = { false, false, false, false };
    bool espRight[4] = { false, false, false, false };
    bool espExtras[5] = { false, false, false, false, false };
    bool espDetails[5] = { false, false, false, false, false };
    float espRange = 50.f;
    int chamsMode = 0; // Material style: Off, Flat, Shaded, Glow.
    int weaponLabelMode = 0; // 0 = Off, 1 = Text, 2 = Icons.
    bool chamsInView = false;
    bool chamsBehindWalls = false;
    ImVec4 chamsVisible = ImVec4(.22f, .65f, 1.f, 1.f);
    ImVec4 chamsOccluded = ImVec4(.75f, .32f, 1.f, 1.f);
    bool aimLeft[4] = { false, false, false, false };
    bool aimRight[4] = { false, false, false, false };
    bool miscLeft[4] = { false, false, false, false };
    bool miscRight[4] = { false, false, false, false };
    bool settingsLeft[4] = { false, false, false, false };
    bool settingsRight[4] = { false, false, false, false };

    // Color palette for ESP and Chams.
    struct EspPalette {
        ImVec4 box = ImVec4(1.f, .19f, .39f, 1.f);
        ImVec4 name = ImVec4(.95f, .97f, 1.f, 1.f);
        ImVec4 health = ImVec4(.25f, .96f, .53f, 1.f);
        ImVec4 box3d = ImVec4(.65f, .42f, 1.f, 1.f);
        ImVec4 skeleton = ImVec4(.4f, .8f, 1.f, 1.f);
        ImVec4 distance = ImVec4(.65f, .85f, 1.f, 1.f);
        ImVec4 team = ImVec4(.1f, .7f, 1.f, 1.f);
        ImVec4 snap = ImVec4(1.f, .8f, .25f, 1.f);
        ImVec4 weapon = ImVec4(.3f, 1.f, .55f, 1.f);
        ImVec4 world[4] = { ImVec4(.3f,1.f,.55f,1.f),ImVec4(.8f,.3f,1.f,1.f),ImVec4(.95f,.45f,.85f,1.f),ImVec4(1.f,.85f,.25f,1.f) };
        ImVec4 details[5] = { ImVec4(1.f,.25f,.45f,1.f),ImVec4(.4f,.75f,1.f,1.f),ImVec4(.3f,1.f,.65f,1.f),ImVec4(1.f,.7f,.2f,1.f),ImVec4(.65f,.7f,1.f,1.f) };
    };

    EspPalette espPalette;

    ImVec4* editedColour = nullptr;
    
    bool* editedColourEnabled = nullptr;
    
    std::string editedColourTitle;
    
    ImVec2 editedColourPopupPos;

    constexpr ImU32 WHITE = IM_COL32(242, 246, 255, 255);
    constexpr ImU32 MUTED = IM_COL32(150, 179, 204, 255);
    constexpr ImU32 BLUE = IM_COL32(68, 109, 255, 255);
    constexpr ImU32 BORDER = IM_COL32(65, 86, 137, 150);
    constexpr ImU32 PANEL = IM_COL32(4, 15, 32, 255);
    constexpr ImU32 INNER = IM_COL32(16, 30, 53, 255);
    constexpr ImU32 LINE = IM_COL32(45, 74, 127, 160);


    ImVec4 Color(int r, int g, int b, float a = 1.f) {
        return ImVec4(r / 255.f, g / 255.f, b / 255.f, a);
    }

    void ResetValues() {
        editedColour = nullptr;editedColourEnabled = nullptr;
        espPalette = EspPalette();
        chamsMode = 0;weaponLabelMode = 0;chamsInView = false;chamsBehindWalls = false;
        chamsVisible = ImVec4(.22f, .65f, 1.f, 1.f);chamsOccluded = ImVec4(.75f, .32f, 1.f, 1.f);
        espEnabled = false;
        const bool leftDefault[4] = { false, false, false, false };
        const bool rightDefault[4] = { false, false, false, false };
        for (int i = 0; i < 4; ++i) {
            espLeft[i] = leftDefault[i];
            espRight[i] = rightDefault[i];
            aimLeft[i] = false;
            aimRight[i] = false;
            miscLeft[i] = false;
            miscRight[i] = false;
            settingsLeft[i] = false;
            settingsRight[i] = false;
        }
        const bool extraDefaults[5] = { false, false, false, false, false };
        const bool detailDefaults[5] = { false, false, false, false, false };
        for (int i = 0;i < 5;++i) { espExtras[i] = extraDefaults[i]; espDetails[i] = detailDefaults[i]; }
        espRange = 50.f;
        skin_changer::Reset();
        profileSaved = false;
    }

    // Draw a graident pill with rounded corners
    void GradientPill(ImDrawList* d, ImVec2 a, ImVec2 b,
        float rounding, ImU32 left, ImU32 right) {
        const int first = d->VtxBuffer.Size;
        d->AddRectFilled(a, b, IM_COL32(255, 255, 255, 255), rounding);
        const float span = std::max(1.f, b.x - a.x);
        const int lr = (left >> IM_COL32_R_SHIFT) & 255;
        const int lg = (left >> IM_COL32_G_SHIFT) & 255;
        const int lb = (left >> IM_COL32_B_SHIFT) & 255;
        const int rr = (right >> IM_COL32_R_SHIFT) & 255;
        const int rg = (right >> IM_COL32_G_SHIFT) & 255;
        const int rb = (right >> IM_COL32_B_SHIFT) & 255;
        for (int i = first; i < d->VtxBuffer.Size; ++i) {
            ImDrawVert& v = d->VtxBuffer[i];
            float t = std::max(0.f, std::min(1.f, (v.pos.x - a.x) / span));
            int alpha = (v.col >> IM_COL32_A_SHIFT) & 255;
            v.col = IM_COL32(
                static_cast<int>(lr + (rr - lr) * t),
                static_cast<int>(lg + (rg - lg) * t),
                static_cast<int>(lb + (rb - lb) * t), alpha);
        }
    }

} 

    // Menu API
    namespace base_ui {

    void Reset() { activeTab = 0; ResetValues(); }
    
    // Title
    void SetTitle(const char* title, const char* subtitle) {
        menuTitle = title ? title : "CS2";
        menuSubtitle = subtitle ? subtitle : "EXTERNAL";
    }

    void SetTitleFont(ImFont* font) { gTitleFont = font; }

    // Base menu
    void Configure() {
        ImGui::StyleColorsDark();
        ImGuiStyle& style = ImGui::GetStyle();
        style.WindowRounding = 15.f;
        style.ChildRounding = 9.f;
        style.FrameRounding = 8.f;
        style.WindowBorderSize = 0.f;
        style.FrameBorderSize = 0.f;
        style.WindowPadding = ImVec2(0.f, 0.f);
        style.Colors[ImGuiCol_Text] = Color(242, 246, 255);
        style.Colors[ImGuiCol_TextDisabled] = Color(150, 179, 204);
        style.Colors[ImGuiCol_WindowBg] = Color(8, 15, 29);
        style.Colors[ImGuiCol_Button] = Color(25, 44, 84);
        style.Colors[ImGuiCol_ButtonHovered] = Color(38, 67, 130);
        style.Colors[ImGuiCol_ButtonActive] = Color(55, 92, 176);
        style.Colors[ImGuiCol_FrameBg] = Color(14, 25, 46);
        style.Colors[ImGuiCol_CheckMark] = Color(255, 255, 255);
        style.Colors[ImGuiCol_SliderGrab] = Color(94, 125, 255);
    }

    int GetWeaponLabelMode() { return weaponLabelMode; }

    LiveEspSettings GetLiveEspSettings() {
        return { espEnabled, espLeft[0], espLeft[1], espLeft[2], espExtras[4], espLeft[3],
            ImGui::ColorConvertFloat4ToU32(espLeft[3] ? espPalette.box3d : espPalette.box),
            ImGui::ColorConvertFloat4ToU32(espPalette.name),
            ImGui::ColorConvertFloat4ToU32(espPalette.health), espExtras[0], espExtras[3], espRange,
            ImGui::ColorConvertFloat4ToU32(espPalette.snap),
            ImGui::ColorConvertFloat4ToU32(espPalette.distance), espRight[0],
            ImGui::ColorConvertFloat4ToU32(espPalette.world[0]),
            espExtras[2], espDetails[2], espRight[1], espRight[2], espDetails[3],
            ImGui::ColorConvertFloat4ToU32(espPalette.weapon), ImGui::ColorConvertFloat4ToU32(espPalette.details[2]),
            ImGui::ColorConvertFloat4ToU32(espPalette.world[1]), ImGui::ColorConvertFloat4ToU32(espPalette.world[2]),
            ImGui::ColorConvertFloat4ToU32(espPalette.details[3]), espDetails[0],
            ImGui::ColorConvertFloat4ToU32(espPalette.details[0]),
            false,
            ImGui::ColorConvertFloat4ToU32(chamsVisible) };
    }

    LiveChamsSettings GetLiveChamsSettings() {
        return { espEnabled ? chamsMode : 0,chamsInView,chamsBehindWalls,
            ImGui::ColorConvertFloat4ToU32(chamsVisible),ImGui::ColorConvertFloat4ToU32(chamsOccluded) };
    }

    void Render(bool* visible, bool* stopRequested) {
        if (!visible || !*visible || !stopRequested) return;
        static bool selectedInitialPage = false;
        if (!selectedInitialPage) {
            const char* page = std::getenv("ARCTIC_PAGE");
            if (page && std::string(page) == "skins") activeTab = 2;
            if (std::getenv("ARCTIC_CAPTURE")) {
                const char* effect = std::getenv("ARCTIC_CHAMS");
                if (effect) chamsMode = std::string(effect) == "flat" ? 1 : (std::string(effect) == "off" ? 0 : (std::string(effect) == "shaded" ? 2 : 3));
                chamsBehindWalls = std::getenv("ARCTIC_OCCLUDED") != nullptr;
            }
            selectedInitialPage = true;
        }

        if (std::getenv("ARCTIC_CAPTURE") && std::getenv("ARCTIC_PAGE"))
            activeTab = std::string(std::getenv("ARCTIC_PAGE")) == "skins" ? 2 : 1;
        const ImVec2 display = ImGui::GetIO().DisplaySize;
        if (display.x <= 0.f || display.y <= 0.f) return;

        // Use the full design size, shrinking only when the host window requires it.
        const float desiredScale = 1.f;
        constexpr float verticalRatio = 1.f;
        const float fit = std::max(0.1f, std::min(1.f,
            std::min((display.x - 20.f) / 1100.f, (display.y - 20.f) / 720.f)));
        const float scale = desiredScale * fit;
        ImGui::SetNextWindowSize(ImVec2(1100.f * fit, 720.f * fit), ImGuiCond_Always);
        ImGui::SetNextWindowPos(ImVec2(display.x * .5f, display.y * .5f),
            ImGuiCond_FirstUseEver, ImVec2(.5f, .5f));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.f, 0.f));

        const ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration |
            ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBackground |
            ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse;
        const bool open = ImGui::Begin("##ArcticPreview", nullptr, flags);
        if (open) {
            ImDrawList* d = ImGui::GetWindowDrawList();
            // Keep the header controls reachable when the host viewport changes size.
            const ImVec2 currentPos = ImGui::GetWindowPos();
            const ImVec2 panelSize = ImGui::GetWindowSize();
            const ImVec2 boundedPos(
                std::clamp(currentPos.x, 0.f, std::max(0.f, display.x - panelSize.x)),
                std::clamp(currentPos.y, 0.f, std::max(0.f, display.y - panelSize.y)));
            ImGui::SetWindowPos(boundedPos);
            const ImVec2 origin = ImGui::GetWindowPos();
            
            auto p = [&](float x, float y) -> ImVec2 {
                return ImVec2(origin.x + x * scale, origin.y + y * scale * verticalRatio);
                };
            auto rect = [&](float x, float y, float w, float h, ImU32 color, float r = 0.f) {
                d->AddRectFilled(p(x, y), p(x + w, y + h), color, r * scale);
                };
            auto border = [&](float x, float y, float w, float h, ImU32 color, float r = 0.f) {
                d->AddRect(p(x, y), p(x + w, y + h), color, r * scale, 0, scale);
                };
            auto line = [&](float x1, float y1, float x2, float y2) {
                d->AddLine(p(x1, y1), p(x2, y2), LINE, scale);
                };
            auto label = [&](float x, float y, const char* msg, float fontSize, ImU32 color) {
                d->AddText(ImGui::GetFont(), fontSize * scale * .85f, p(x, y), color, msg);
                };
            auto hit = [&](const char* id, float x, float y, float w, float h) -> bool {
                ImGui::SetCursorScreenPos(p(x, y));
                return ImGui::InvisibleButton(id, ImVec2(w * scale, h * scale * verticalRatio));
                };
            
            // Every swatch opens one shared picker bound directly to the live value.
            auto colourSwatch = [&](const char* id, float x, float y, ImVec4& colour, bool* enabled, const char* title) {
                const bool clicked = hit(id, x, y, 17, 21);
                const bool hovered = ImGui::IsItemHovered();
                rect(x, y + 1, 17, 20, ImGui::ColorConvertFloat4ToU32(colour), 3);
                border(x, y + 1, 17, 20, hovered ? WHITE : IM_COL32(165, 184, 223, 180), 3);
                if (clicked) {
                    editedColour = &colour;editedColourEnabled = enabled;editedColourTitle = title;
                    editedColourPopupPos = p(x + 23, y);
                }
                if (hovered) ImGui::SetTooltip("Edit %s colour", title);
                return clicked;
                };
           
            bool openColourPicker = false;

            // Gradient button with hover and click effects
            auto gradientButton = [&](const char* id, const char* msg, float x, float y, float w, float h)->bool {
                ImGui::PushID(id);
                bool clicked = hit("##button", x, y, w, h);
                bool hovered = ImGui::IsItemHovered();
                bool held = ImGui::IsItemActive();
                ImU32 left = IM_COL32(38, 105, 255, 255), right = IM_COL32(28, 164, 255, 255);
                if (hovered) { left = IM_COL32(65, 131, 255, 255);right = IM_COL32(68, 196, 255, 255); }
                if (held) { left = IM_COL32(34, 83, 210, 255);right = IM_COL32(18, 108, 204, 255); }
                GradientPill(d, p(x, y), p(x + w, y + h), 8.f * scale, left, right);
                border(x, y, w, h, IM_COL32(126, 151, 255, 180), 8.f);
                ImVec2 t = ImGui::GetFont()->CalcTextSizeA(12.75f * scale, 10000.f, 0.f, msg);
                d->AddText(ImGui::GetFont(), 12.75f * scale,
                    ImVec2(p(x, y).x + (w * scale - t.x) * .5f, p(x, y).y + (h * scale * verticalRatio - t.y) * .5f), WHITE, msg);
                ImGui::PopID();
                return clicked;
                };

            // Toggle switch with hover and click effects
            auto toggle = [&](const char* id, float x, float y, bool& state) {
                ImGui::PushID(id);
                bool clicked = hit("##toggle", x, y, 80, 33);
                bool hovered = ImGui::IsItemHovered();
                if (clicked) { state = !state;profileSaved = false; }
                ImU32 left = state ? IM_COL32(38, 105, 255, 255) : IM_COL32(23, 41, 76, 255);
                ImU32 right = state ? IM_COL32(28, 164, 255, 255) : IM_COL32(18, 42, 82, 255);
                if (hovered) {
                    left = state ? IM_COL32(65, 131, 255, 255) : IM_COL32(35, 56, 97, 255);
                    right = state ? IM_COL32(68, 196, 255, 255) : IM_COL32(32, 64, 104, 255);
                }
                GradientPill(d, p(x, y), p(x + 80, y + 33), 16.5f * scale, left, right);
                border(x, y, 80, 33, state ? IM_COL32(145, 165, 255, 150) : IM_COL32(80, 99, 143, 160), 16.5f);
                label(x + (state ? 13.f : 40.f), y + 8, state ? "ON" : "OFF", 12, state ? WHITE : MUTED);
                d->AddCircleFilled(p(x + (state ? 64.f : 16.f), y + 16.5f), 12.f * scale,
                    state ? IM_COL32(244, 247, 255, 255) : IM_COL32(178, 190, 220, 255), 32);
                ImGui::PopID();
                };
            auto icon = [&](int type, float x, float y, ImU32 color) {
                auto iline = [&](float ax, float ay, float bx, float by) {
                    d->AddLine(p(x + ax, y + ay), p(x + bx, y + by), color, 2.f * scale);
                    };
                const ImVec2 c = p(x, y);
                if (type == 0) { // crosshair
                    d->AddCircle(c, 8.f * scale, color, 32, 2.f * scale);
                    d->AddCircleFilled(c, 2.f * scale, color);
                    iline(-13, 0, -6, 0); iline(6, 0, 13, 0);
                    iline(0, -13, 0, -6); iline(0, 6, 0, 13);
                }
                else if (type == 1) { // eye
                    d->AddBezierCubic(p(x - 12, y), p(x - 6, y - 10), p(x + 6, y - 10), p(x + 12, y), color, 2.f * scale);
                    d->AddBezierCubic(p(x - 12, y), p(x - 6, y + 10), p(x + 6, y + 10), p(x + 12, y), color, 2.f * scale);
                    d->AddCircle(c, 4.f * scale, color, 24, 2.f * scale);
                }
                else if (type == 2) { // paintbrush, Skin Changer
                    iline(-4, 5, 9, -8);iline(-1, 8, 12, -5);iline(9, -8, 12, -5);
                    d->AddCircleFilled(p(x - 6, y + 9), 4.5f * scale, color, 24);
                }
                else if (type == 3) { // miscellaneous, four diamonds
                    for (int i = 0;i < 4;++i) {
                        float cx = (i % 2 ? 6.f : -6.f), cy = (i / 2 ? 6.f : -6.f);
                        d->AddRectFilled(p(x + cx - 3, y + cy - 3), p(x + cx + 3, y + cy + 3), color, 1.f * scale);
                    }
                }
                else { // settings sliders
                    iline(-11, -7, 11, -7); iline(-11, 0, 11, 0); iline(-11, 7, 11, 7);
                    d->AddCircleFilled(p(x - 3, y - 7), 3.f * scale, color);
                    d->AddCircleFilled(p(x + 5, y), 3.f * scale, color);
                    d->AddCircleFilled(p(x - 5, y + 7), 3.f * scale, color);
                }
                };

            // Card with heading and border
            auto card = [&](float x, float y, float w, float h, const char* heading) {
                rect(x, y, w, h, PANEL, 11);
                border(x, y, w, h, BORDER, 11);
                GradientPill(d, p(x + 1, y + 1), p(x + w - 1, y + h - 1), 10.f * scale,
                    IM_COL32(18, 31, 55, 255), IM_COL32(13, 23, 44, 255));
                if (heading && heading[0]) label(x + 13, y + 27, heading, 13, MUTED);
                };

            // Row with label and toggle switch
            auto row = [&](float x, float y, float w, const char* title, bool& state, const char* id) {
                label(x + 32, y + 9, title, 16, WHITE);
                toggle(id, x + w - 108, y + 2, state);
                };

            // Background / header / sidebar
            rect(0, 0, 1100, 720, PANEL, 16);
            GradientPill(d, p(1, 1), p(1099, 71), 15 * scale, IM_COL32(6, 24, 54, 255), IM_COL32(8, 20, 47, 255));
            rect(1, 72, 224, 647, IM_COL32(10, 20, 39, 255), 10);
            border(0, 0, 1100, 720, BLUE, 16);
            line(0, 72, 1100, 72);
            line(225, 72, 225, 720);
            ImFont* titleFace = gTitleFont;
            if (!titleFace && ImGui::GetIO().Fonts->Fonts.Size > 1)
                titleFace = ImGui::GetIO().Fonts->Fonts.back();
            if (!titleFace) titleFace = ImGui::GetFont();
            d->AddText(titleFace, 23.f * scale, p(26, 22), WHITE, menuTitle.c_str());
            float titleW = titleFace->CalcTextSizeA(23.f * scale, 10000.f, 0.f, menuTitle.c_str()).x / scale;
            label(26 + titleW + 18, 32, menuSubtitle.c_str(), 13, MUTED);

            // Header drag area, never overlaps close/minimise controls.
            hit("##dragHeader", 270, 4, 708, 63);
            if (ImGui::IsItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Left)) {
                const ImVec2 delta = ImGui::GetIO().MouseDelta;
                ImGui::SetWindowPos(ImVec2(origin.x + delta.x, origin.y + delta.y));
            }
            label(1001, 27, "-", 22, WHITE);
            label(1053, 26, "x", 22, WHITE);
            if (hit("##minimize", 990, 10, 42, 49)) *visible = false;
            if (hit("##close", 1040, 10, 48, 49)) *stopRequested = true;

            // Sidebar
            label(22, 100, "MENU", 13, MUTED);
            for (int i = 0;i < 5;++i) {
                ImGui::PushID(i);
                float y = 135.f + i * 54.f;
                bool selected = (i == activeTab);
                // Draw a glowing border when the tab is selected
                if (selected) {
                    for (int glow = 4;glow > 0;--glow) d->AddRect(p(7 - glow, y - glow), p(212 + glow, y + 47 + glow), IM_COL32(65, 89, 255, 16), 8 * scale);
                    GradientPill(d, p(7, y), p(212, y + 47), 8 * scale, IM_COL32(13, 63, 157, 255), IM_COL32(24, 131, 234, 255));
                    rect(7, y + 1, 5, 45, BLUE, 3);
                    border(7, y, 205, 47, BORDER, 8);
                }
                icon(i, 39, y + 23.5f, selected ? IM_COL32(143, 170, 255, 255) : IM_COL32(135, 155, 195, 255));
                label(65, y + 12, tabs[i], 17, selected ? WHITE : MUTED);
                if (hit("##tab", 7, y, 205, 47)) activeTab = i;
                ImGui::PopID();
            }

            // Reset button
            if (gradientButton("ResetAll", "Reset all", 18, 600, 189, 42)) ResetValues();
            rect(22, 664, 60, 25, IM_COL32(18, 34, 68, 255), 5);
            border(22, 664, 60, 25, LINE, 5);
            label(34, 670, "INS", 13, MUTED);
            label(94, 669, "Show / hide", 13, MUTED);

            const char* subtitle =
                activeTab == 0 ? "Configure aim and indicator previews." :
                activeTab == 1 ? "Configure player and world overlay previews." :
                activeTab == 2 ? "Preview finishes, wear and local presets." :
                activeTab == 3 ? "Additional interface preview options." :
                "Change the appearance and layout.";

            label(253, 92, tabs[activeTab], 27, WHITE);
            label(253, 139, subtitle, 14, MUTED);

            ImGui::PushFont(ImGui::GetFont(), 12.75f * scale);

            // Skin Changer has its own three-column gallery. All other pages
            // retain the two-column toggle layout.
            if (activeTab == 2) {
                skin_changer::Render(d, origin, scale, activeProfile, &profileSaved, verticalRatio);
            }
            else {
                const char* headingLeft = "AIMBOT PREVIEW";
                const char* headingRight = "VISUAL OPTIONS";
                static const char* aimL[4] = { "Enable preview","Show FOV circle","Draw crosshair","Target indicators" };
                static const char* aimR[4] = { "Visibility preview","Show radius","Highlight targets","Show labels" };
                static const char* espL[4] = { "2D Box","Show Name","Health Bar","3D Boxes" };
                static const char* espR[4] = { "Weapons Box","Chickens Box","Hostages Box","Other Entities" };
                static const char* miscL[4] = { "Show status","Display counters","Screen indicators","Debug labels" };
                static const char* miscR[4] = { "Compact overlay","Highlight items","Show notifications","Extra markers" };
                static const char* settingsL[4] = { "Enable animations","Display tooltips","Compact mode","Debug layout" };
                static const char* settingsR[4] = { "Blue accents","Show hints","Extra borders","Preview grid" };
                const char* const* leftLabels = aimL;
                const char* const* rightLabels = aimR;
                bool* leftValues = aimLeft;
                bool* rightValues = aimRight;
               
                // Set the headings and toggle labels based on the active tab
                if (activeTab == 1) {
                    headingLeft = "PLAYERS";headingRight = "WORLD";
                    leftLabels = espL;rightLabels = espR;
                    leftValues = espLeft;rightValues = espRight;
                } // Aim tab is the default, so no need to set anything for activeTab == 0
                else if (activeTab == 3) {
                    headingLeft = "MISCELLANEOUS";headingRight = "DISPLAY";
                    leftLabels = miscL;rightLabels = miscR;
                    leftValues = miscLeft;rightValues = miscRight;
                } // Miscellaneous tab
                else if (activeTab == 4) {
                    headingLeft = "INTERFACE";headingRight = "APPEARANCE";
                    leftLabels = settingsL;rightLabels = settingsR;
                    leftValues = settingsLeft;rightValues = settingsRight;
                }
                // Draw the left and right columns of toggles
                if (activeTab == 1) {
                    rect(870, 103, 210, 48, INNER, 9);
                    border(870, 103, 210, 48, BORDER, 9);
                    label(883, 120, "ESP enabled", 14, WHITE);
                    toggle("EnableESP", 991, 110, espEnabled);
                    card(253, 175, 218, 270, "PLAYERS");
                    card(253, 455, 218, 158, "WORLD");
                    card(481, 175, 408, 438, "PREVIEW");
                    card(899, 175, 181, 288, "EXTRA");
                    card(899, 475, 181, 138, "CHAMS");

                    // Compact row with label, toggle and optional colour swatch
                    auto compactRow = [&](const char* id, float x, float y, float w, const char* name, bool& value, ImVec4* colour) {
                        ImGui::PushID(id);
                        label(x, y + 5, name, w < 180 ? 12.f : 13.f, espEnabled ? WHITE : MUTED);
                        const float tx = x + w - (colour ? 65.f : 38.f);
                        const float swatchX = x + w - 17.f;
                        // If a colour is provided, draw the swatch and open the colour picker on click.
                        if (colour && colourSwatch("##colour", swatchX, y + 3, *colour, &value, name)) openColourPicker = true;
                        if (hit("##toggle", tx, y, 38, 28)) { value = !value;profileSaved = false; }
                        const bool hovered = ImGui::IsItemHovered();
                        const ImU32 left = value ? (hovered ? IM_COL32(65, 131, 255, 255) : IM_COL32(38, 105, 255, 255)) : (hovered ? IM_COL32(35, 56, 97, 255) : IM_COL32(23, 41, 76, 255));
                        const ImU32 right = value ? (hovered ? IM_COL32(68, 196, 255, 255) : IM_COL32(28, 164, 255, 255)) : (hovered ? IM_COL32(32, 64, 104, 255) : IM_COL32(18, 42, 82, 255));
                        GradientPill(d, p(tx, y + 4), p(tx + 38, y + 24), 10 * scale, left, right);
                        border(tx, y + 4, 38, 20, value ? IM_COL32(145, 165, 255, 150) : IM_COL32(80, 99, 143, 160), 10);
                        d->AddCircleFilled(p(tx + (value ? 29.f : 9.f), y + 14), 6.f * scale, value ? WHITE : IM_COL32(178, 190, 220, 255));
                        ImGui::PopID();
                        };

                    // Disable all player ESP options when the master toggle is off.
                    ImGui::BeginDisabled(!espEnabled);
                    compactRow("team", 266, 220, 192, "Team check", espExtras[4], nullptr);
                    label(266, 252, "Box", 13, espEnabled ? WHITE : MUTED);
                    const char* boxModes[] = { "Off","2D","3D" };
                    int boxMode = espLeft[3] ? 2 : (espLeft[0] ? 1 : 0);
                   
                    // The box mode selector is a dropdown with the same style as the weapon mode selector.
                    if (hit("##boxMode", 357, 247, 76, 28)) ImGui::OpenPopup("##boxModeOptions");
                    const bool boxHovered = ImGui::IsItemHovered();
                    
                    // Dropdowns match the dark-navy inactive toggle treatment.
                    rect(357, 250, 76, 22, boxHovered ? IM_COL32(30, 57, 94, 255) : IM_COL32(16, 37, 72, 255), 5);
                    border(357, 250, 76, 22, IM_COL32(80, 105, 149, 190), 5);
                    {
                        const float fs = 12.f * scale;
                        ImFont* f = ImGui::GetFont();
                        const ImVec2 ts = f->CalcTextSizeA(fs, 10000.f, 0.f, boxModes[boxMode]);
                        d->AddText(f, fs, ImVec2(p(395, 253).x - ts.x * .5f, p(395, 253).y), WHITE, boxModes[boxMode]);
                    }
                    d->AddTriangleFilled(p(420, 259), p(427, 259), p(423.5f, 263), MUTED);
                    ImGui::SetNextWindowPos(p(357, 277), ImGuiCond_Appearing);
                    // Box mode selector popup
                    if (ImGui::BeginPopup("##boxModeOptions")) {
                        for (int mode = 0;mode < 3;mode++) {
                            if (ImGui::Selectable(boxModes[mode], boxMode == mode, 0, ImVec2(65 * scale, 20 * scale))) {
                                espLeft[0] = mode == 1;espLeft[3] = mode == 2;profileSaved = false;
                            }
                        }
                        ImGui::EndPopup();
                    }

                    // Colour swatch for the box colour, which is either the 2D or 3D box colour depending on the selected mode.
                    ImVec4& boxColour = espLeft[3] ? espPalette.box3d : espPalette.box;
                    if (colourSwatch("##boxColour", 441, 250, boxColour, espLeft[3] ? &espLeft[3] : &espLeft[0], "Box")) openColourPicker = true;
                    compactRow("name", 266, 274, 192, "Player name", espLeft[1], &espPalette.name);
                    compactRow("health", 266, 301, 192, "Health bar", espLeft[2], &espPalette.health);
                    compactRow("skeleton", 266, 328, 192, "Skeleton", espExtras[1], &espPalette.skeleton);
                    compactRow("distance", 266, 355, 192, "Distance label", espExtras[3], &espPalette.distance);
                    static const char* worldNames[] = { "Weapons","Chickens","Hostages","Other entities" };
                    for (int i = 0;i < 4;i++) { ImGui::PushID(i);compactRow("world", 266, 495 + i * 27, 192, worldNames[i], espRight[i], &espPalette.world[i]);ImGui::PopID(); }
                    compactRow("snap", 912, 220, 155, "Snap lines", espExtras[0], &espPalette.snap);
                   
                    // Weapon display selector replaces the separate weapon toggle:
                    // Off keeps all features disabled by default; Text / Icons enable the label.
                    label(912, 251, "Weapon", 12, espEnabled ? WHITE : MUTED);
                    const char* weaponModes[] = { "Off","Text","Icons" };
                    
                    // The weapon mode selector is a dropdown with the same style as the box mode selector.
                    if (hit("##weaponMode", 984, 246, 61, 28)) ImGui::OpenPopup("##weaponModeOptions");
                    const bool weaponHovered = ImGui::IsItemHovered();
                    rect(984, 250, 61, 22, weaponHovered ? IM_COL32(30, 57, 94, 255) : IM_COL32(16, 37, 72, 255), 5);
                    border(984, 250, 61, 22, IM_COL32(80, 105, 149, 190), 5);
                    {
                        ImFont* f = ImGui::GetFont();const float fs = 11.f * scale;
                        const ImVec2 ts = f->CalcTextSizeA(fs, 10000.f, 0.f, weaponModes[weaponLabelMode]);
                        d->AddText(f, fs, ImVec2(p(1012, 254).x - ts.x * .5f, p(1012, 254).y), WHITE, weaponModes[weaponLabelMode]);
                    }
                    d->AddTriangleFilled(p(1037, 259), p(1043, 259), p(1040, 263), MUTED);
                    
                    // Colour swatch for the weapon label colour, which is only active when the label is enabled.
                    if (colourSwatch("##weaponColour", 1050, 249, espPalette.weapon, nullptr, "Weapon label")) openColourPicker = true;
                    ImGui::SetNextWindowPos(p(984, 277), ImGuiCond_Appearing);
                   
                    // Weapon mode selector popup
                    if (ImGui::BeginPopup("##weaponModeOptions")) {
                        for (int mode = 0;mode < 3;++mode) if (ImGui::Selectable(weaponModes[mode], weaponLabelMode == mode, 0, ImVec2(66 * scale, 20 * scale))) {
                            weaponLabelMode = mode;espExtras[2] = mode != 0;profileSaved = false;
                        }
                        ImGui::EndPopup();
                    }
                    static const char* details[] = { "Radar (2D)","Grenade prediction","Defuse kit","Dropped bomb","Spectator list" };
                    for (int i = 0;i < 5;i++) { ImGui::PushID(i);compactRow("detail", 912, 272 + i * 26, 155, details[i], espDetails[i], &espPalette.details[i]);ImGui::PopID(); }
                    label(912, 411, "Max distance", 12, MUTED);
                    ImGui::SetCursorScreenPos(p(912, 434));ImGui::SetNextItemWidth(155 * scale);
                    ImGui::SliderFloat("##range", &espRange, 1, 100, "%.0f m");
                    label(912, 529, "Style", 12, WHITE);
                    const char* chamsModes[] = { "Off","Flat","Shaded","Glow" };
                    // The chams mode selector is a dropdown with the same style as the box and weapon mode selectors.
                    if (hit("##chamsMode", 988, 524, 79, 27)) ImGui::OpenPopup("##chamsStyles");
                    const bool chamsHovered = ImGui::IsItemHovered();
                    rect(988, 527, 79, 22, chamsHovered ? IM_COL32(30, 57, 94, 255) : IM_COL32(16, 37, 72, 255), 5);
                    border(988, 527, 79, 22, IM_COL32(80, 105, 149, 190), 5);
                    {
                        ImFont* f = ImGui::GetFont();const float fs = 12.f * scale;
                        const ImVec2 ts = f->CalcTextSizeA(fs, 10000.f, 0.f, chamsModes[chamsMode]);
                        d->AddText(f, fs, ImVec2(p(1026.5f, 531).x - ts.x * .5f, p(1026.5f, 531).y), WHITE, chamsModes[chamsMode]);
                    }
                    d->AddTriangleFilled(p(1055, 535), p(1061, 535), p(1058, 539), MUTED);
                    ImGui::SetNextWindowPos(p(988, 552), ImGuiCond_Appearing);
                    // Chams mode selector popup
                    if (ImGui::BeginPopup("##chamsStyles")) {
                        for (int mode = 0;mode < 4;mode++) if (ImGui::Selectable(chamsModes[mode], chamsMode == mode, 0, ImVec2(65 * scale, 20 * scale))) { chamsMode = mode;profileSaved = false; }
                        ImGui::EndPopup();
                    }
                    compactRow("chamsVisible", 912, 554, 155, "Visible", chamsInView, &chamsVisible);
                    compactRow("chamsOccluded", 912, 582, 155, "Behind walls", chamsBehindWalls, &chamsOccluded);
                    ImGui::EndDisabled();
                    
                    // The preview area is a 2D grid with a character texture on top. The grid is drawn first, then the character is drawn, then the chams effect is applied if enabled.
                    auto ink = [](const ImVec4& color) {return ImGui::ColorConvertFloat4ToU32(color);};
                    
                    // Native grid background with a transparent character texture on top.
                    GradientPill(d, p(487, 216), p(883, 599), 0, IM_COL32(6, 17, 34, 255), IM_COL32(12, 24, 47, 255));
                    d->PushClipRect(p(487, 216), p(883, 599), true);
                    for (int i = 0;i <= 17;i++) {
                        const float xx = 487 + i * 24.f;
                        d->AddLine(p(xx, 216), p(xx, 599), i % 4 == 0 ? IM_COL32(72, 105, 163, 43) : IM_COL32(62, 89, 139, 25), scale);
                    }
                    for (int i = 0;i <= 13;i++) {
                        const float yy = 216 + i * 30.f;
                        d->AddLine(p(487, yy), p(883, yy), i % 4 == 0 ? IM_COL32(72, 105, 163, 43) : IM_COL32(62, 89, 139, 25), scale);
                    }
                    for (int i = 12;i > 0;i--) d->AddEllipseFilled(p(681, 430), ImVec2((48 + i * 5.f) * scale, (58 + i * 5.f) * scale), IM_COL32(49, 78, 163, 3));
                    d->AddEllipseFilled(p(681, 563), ImVec2(60 * scale, 8 * scale), IM_COL32(2, 7, 18, 160));
                    
                    // Preview artwork uses transparent padding; a wider display rect keeps the figure natural.
                    const float characterLeft = 517.f, characterRight = 845.f;
                    const float characterTop = 303.f, characterBottom = 563.f;
                    ImTextureID character = catalogue_images::GetESPPreview();
                    const ImTextureID mask = catalogue_images::GetESPPreviewMask();
                    const bool showChams = espEnabled && chamsMode != 0 && mask;
                    const bool wallPreview = espEnabled && chamsBehindWalls;
                   
                    // The chams effect is applied by drawing the mask and character textures with the selected colour and opacity. The effect varies based on the selected chams mode.
                    auto effect = [&](const ImVec4& color) {
                        if (chamsMode == 1) d->AddImage(mask, p(characterLeft, characterTop), p(characterRight, characterBottom), ImVec2(0, 0), ImVec2(1, 1), ink(color));
                        else if (chamsMode == 2) d->AddImage(character, p(characterLeft, characterTop), p(characterRight, characterBottom), ImVec2(0, 0), ImVec2(1, 1), ink(color));
                        else {
                            for (int ring = 5;ring >= 1;ring--) for (int direction = 0;direction < 8;direction++) {
                                const float angle = direction * 3.14159265f / 4.f;
                                const float dx = std::cos(angle) * ring, dy = std::sin(angle) * ring;
                                ImVec4 halo = color;halo.w *= .04f;
                                d->AddImage(mask, p(characterLeft + dx, characterTop + dy), p(characterRight + dx, characterBottom + dy), ImVec2(0, 0), ImVec2(1, 1), ink(halo));
                            }
                            d->AddImage(character, p(characterLeft, characterTop), p(characterRight, characterBottom));
                            ImVec4 wash = color;wash.w *= .22f;
                            d->AddImage(mask, p(characterLeft, characterTop), p(characterRight, characterBottom), ImVec2(0, 0), ImVec2(1, 1), ink(wash));
                        }
                        };
                  
                     // The character texture is drawn first, then the chams effect is applied on top if enabled. If the character texture is not yet loaded, a loading message is displayed instead.
                    if (character) d->AddImage(character, p(characterLeft, characterTop), p(characterRight, characterBottom));
                    else label(617, 400, "Loading character...", 14, MUTED);
                    if (showChams && chamsInView) effect(chamsVisible);
                    if (wallPreview) {
                        rect(681, 327, 80, 237, IM_COL32(21, 34, 55, 255), 3);
                        border(681, 327, 80, 237, IM_COL32(67, 89, 126, 210), 3);
                        for (int y = 349;y < 560;y += 28) d->AddLine(p(683, y), p(759, y), IM_COL32(53, 73, 106, 100), scale);
                        if (showChams) { d->PushClipRect(p(681, 327), p(761, 564), true);effect(chamsOccluded);d->PopClipRect(); }
                        label(734, 335, "WALL", 9, MUTED);
                    }
                    d->PopClipRect();

                    // The ESP preview is drawn on top of the character and chams effect. It includes a box, name label, health bar, and snap line if enabled.
                    if (espEnabled) {
                        {
                            // Match the live overlay: precisely centred navy labels, thin box,
                            // highlighted corners, and a slim outlined health bar.
                            const float cx = 681.f;
                            const float top = 305.f, bottom = 563.f;
                            const float halfWidth = 52.f;
                            const float cornerLength = 12.f;
                            const ImU32 c = ink(espLeft[3] ? espPalette.box3d : espPalette.box);
                            const ImU32 navy = IM_COL32(6, 16, 37, 226);
                            const ImU32 tagBorder = IM_COL32(66, 101, 194, 200);
                            const ImU32 black = IM_COL32(0, 0, 0, 255);

                            // These labels have constant font sizes; only their *positions*
                            // use the preview scale, never the size of the character.
                            auto centredPreviewLabel = [&](const char* txt, float y, float fontSize, ImU32 textColour, bool tag) {
                                ImFont* font = ImGui::GetFont();
                                const float fontPixels = fontSize * scale;
                                const ImVec2 textSize = font->CalcTextSizeA(fontPixels, 10000.f, 0.f, txt);
                                const float tagW = textSize.x / scale + 16.f;
                                const float tagH = fontSize + 9.f;
                                if (tag) {
                                    rect(cx - tagW * .5f, y, tagW, tagH, navy, 4);
                                    border(cx - tagW * .5f, y, tagW, tagH, tagBorder, 4);
                                }
                                const ImVec2 at = p(cx - tagW * .5f + 8.f, y + (tag ? 3.f : 0.f));
                                const ImVec2 centredAt(p(cx, y).x - textSize.x * .5f, at.y);
                                d->AddText(font, fontPixels, ImVec2(centredAt.x + scale, centredAt.y + scale), black, txt);
                                d->AddText(font, fontPixels, centredAt, textColour, txt);
                                return tagH;
                                };
                           
                                // The ESP preview box is drawn with a filled rectangle, a border, and highlighted corners. The name label, health bar, and snap line are drawn based on the enabled options.
                            if (espLeft[0] || espLeft[3]) {
                                d->AddRectFilled(p(cx - halfWidth, top), p(cx + halfWidth, bottom), IM_COL32(5, 12, 27, 14));
                                d->AddRect(p(cx - halfWidth - 1, top - 1), p(cx + halfWidth + 1, bottom + 1), IM_COL32(0, 0, 0, 235), 0, 0, 3.f * scale);
                                d->AddRect(p(cx - halfWidth, top), p(cx + halfWidth, bottom), c, 0, 0, 1.2f * scale);
                                for (int ix = 0;ix < 2;++ix) for (int iy = 0;iy < 2;++iy) {
                                    const float x = cx + (ix ? halfWidth : -halfWidth), y = iy ? bottom : top;
                                    const float sx = ix ? -1.f : 1.f, sy = iy ? -1.f : 1.f;
                                    d->AddLine(p(x, y), p(x + sx * cornerLength, y), black, 1.8f * scale);
                                    d->AddLine(p(x, y), p(x, y + sy * cornerLength), black, 1.8f * scale);
                                }
                            }

                            // The name label is drawn above the box, the health bar is drawn to the left of the box, and the snap line is drawn from the bottom of the box to a fixed point on the screen.
                            if (espLeft[1]) centredPreviewLabel("Enemy", top - 30.f, 11.f, ink(espPalette.name), true);
                            if (espLeft[2]) {
                                rect(cx - halfWidth - 8.f, top - 1.f, 5.f, bottom - top + 2.f, IM_COL32(0, 0, 0, 225), 1);
                                rect(cx - halfWidth - 7.f, top, 3.f, bottom - top, IM_COL32(32, 46, 70, 210));
                                rect(cx - halfWidth - 7.f, top, 3.f, bottom - top, ink(espPalette.health));
                            }

                            // The snap line is drawn from the bottom of the box to a fixed point on the screen, using the snap line colour from the ESP palette.
                            if (espExtras[0]) d->AddLine(p(685, 597), p(cx, bottom), ink(espPalette.snap), scale);
                            if (espLeft[3]) {
                                const ImU32 boxColor = ink(espPalette.box3d);
                                d->AddRect(p(cx - halfWidth + 8, top - 8), p(cx + halfWidth + 8, bottom - 8), boxColor);
                                d->AddLine(p(cx - halfWidth, top), p(cx - halfWidth + 8, top - 8), boxColor);
                                d->AddLine(p(cx + halfWidth, bottom), p(cx + halfWidth + 8, bottom - 8), boxColor);
                                d->AddLine(p(cx + halfWidth, top), p(cx + halfWidth + 8, top - 8), boxColor);
                                d->AddLine(p(cx - halfWidth, bottom), p(cx - halfWidth + 8, bottom - 8), boxColor);
                            }
                           
                            //  The skeleton is drawn as a circle for the head, a line for the spine, and lines for the arms and legs. The skeleton colour is taken from the ESP palette.
                            if (espExtras[1]) {
                                const ImU32 skeletonColor = ink(espPalette.skeleton);
                                const float bodyHeight = bottom - top;
                                d->AddCircle(p(cx, top + bodyHeight * .08f), 9 * scale, skeletonColor);
                                d->AddLine(p(cx, top + bodyHeight * .15f), p(cx, top + bodyHeight * .57f), skeletonColor);
                                d->AddLine(p(cx, top + bodyHeight * .57f), p(cx - 25, bottom - 3), skeletonColor);
                                d->AddLine(p(cx, top + bodyHeight * .57f), p(cx + 25, bottom - 3), skeletonColor);
                                d->AddLine(p(cx - 30, top + bodyHeight * .3f), p(cx + 30, top + bodyHeight * .3f), skeletonColor);
                            }

                            // Single expanding dark tag: Weapon | Distance, or the one enabled item.
                            const bool weaponOn = espExtras[2] && weaponLabelMode != 0;
                            const bool distanceOn = espExtras[3];
                            if (weaponOn || distanceOn) {
                                ImFont* f = ImGui::GetFont();
                                const float fs = 11.f * scale;
                                const char* weaponText = "AK-47";
                                const char* distanceText = "12 m";
                                ImFont* iconFont = nullptr;
#ifdef _WIN32
                                iconFont = csgo_icons::font;
#endif
                                const char iconText[] = { 'A', '\0' }; // Bundled font: AK-47.
                                const float iconSize = 18.f * scale;
                                const bool useWeaponIcon = weaponLabelMode == 2 && iconFont && iconFont->IsGlyphInFont(iconText[0]);
                                const float weaponW = weaponOn ? (useWeaponIcon
                                    ? iconFont->CalcTextSizeA(iconSize, 10000.f, 0.f, iconText).x / scale
                                    : f->CalcTextSizeA(fs, 10000.f, 0.f, weaponText).x / scale) : 0.f;
                                const float distanceW = distanceOn ? f->CalcTextSizeA(fs, 10000.f, 0.f, distanceText).x / scale : 0.f;
                                const float separatorW = weaponOn && distanceOn ? 13.f : 0.f;
                                const float tagW = weaponW + distanceW + separatorW + 18.f;
                                const float tagY = bottom + 6.f;
                                const float left = cx - tagW * .5f;
                                rect(left, tagY, tagW, 23.f, navy, 4);
                                border(left, tagY, tagW, 23.f, tagBorder, 4);
                                float nextX = left + 9.f;
                               
                                // Draw the weapon and distance labels with a shadow effect for better visibility. The inlineText lambda function handles the text rendering with a shadow.
                                auto inlineText = [&](const char* txt, float x, ImU32 colour) {
                                    const ImVec2 at = p(x, tagY + 5.f);
                                    d->AddText(f, fs, ImVec2(at.x + scale, at.y + scale), black, txt);
                                    d->AddText(f, fs, at, colour, txt);
                                    };
                                
                                    //  The weapon label can be either text or an icon, depending on the selected mode. The distance label is always text. The labels are drawn in a single row with a separator if both are enabled.
                                if (weaponOn) {
                                    if (useWeaponIcon) {
                                        const ImVec2 at = p(nextX, tagY + (23.f - iconSize / scale) * .5f);
                                        d->AddText(iconFont, iconSize, ImVec2(at.x + scale, at.y + scale), black, iconText);
                                        d->AddText(iconFont, iconSize, at, ink(espPalette.weapon), iconText);
                                    }
                                    else inlineText(weaponText, nextX, ink(espPalette.weapon));
                                    nextX += weaponW;
                                }
                                
                                //  The separator is drawn as a vertical line between the weapon and distance labels if both are enabled. The distance label is drawn to the right of the separator.
                                if (weaponOn && distanceOn) {
                                    inlineText("|", nextX + 4.f, IM_COL32(114, 142, 188, 255));
                                    nextX += separatorW;
                                }
                                if (distanceOn) inlineText(distanceText, nextX, ink(espPalette.distance));
                            }
                        }
                        
                        //  The world ESP preview is drawn as a series of boxes with labels for weapons, chickens, hostages, and other entities. The boxes are drawn with a border and filled with the corresponding colour from the ESP palette. The labels are drawn above the boxes with a shadow effect for better visibility.
                        if (espRight[0] && espExtras[2]) { rect(501, 557, 91, 27, IM_COL32(4, 15, 30, 210), 4);border(501, 557, 91, 27, ink(espPalette.world[0]), 4);label(510, 564, "AK-47  â€¢  12 m", 11, ink(espPalette.weapon)); }
                        for (int item = 1;item < 4;item++) if (espRight[item]) {
                            const char* labels[] = { "","Chicken","Hostage","Entity" };
                            const float yy = 465.f + (item - 1) * 28.f;
                            border(501, yy, 83, 23, ink(espPalette.world[item]), 3);
                            label(508, yy + 5, labels[item], 10, ink(espPalette.world[item]));
                        }

                        // The extra ESP preview is drawn as a series of labels for team filter, trajectory, kit, bomb, and spectators. The labels are drawn with a shadow effect for better visibility. The trajectory is drawn as a cubic Bezier curve with the corresponding colour from the ESP palette.
                        if (espExtras[4]) label(766, 228, "TEAM FILTER", 10, ink(espPalette.team));
                        if (espDetails[1]) {
                            d->AddBezierCubic(p(780, 557), p(800, 472), p(836, 472), p(859, 557), ink(espPalette.details[1]), 1.5f * scale);
                            label(789, 561, "TRAJECTORY", 9, ink(espPalette.details[1]));
                        }
                        if (espDetails[2]) { border(840, 508, 18, 18, ink(espPalette.details[2]), 3);label(797, 513, "KIT", 9, ink(espPalette.details[2])); }
                        if (espDetails[3]) { rect(840, 539, 18, 12, ink(espPalette.details[3]), 2);label(797, 539, "BOMB", 9, ink(espPalette.details[3])); }
                        if (espDetails[4]) label(766, 250, "SPECTATORS  2", 10, ink(espPalette.details[4]));
                        if (espDetails[0]) { d->AddCircleFilled(p(552, 260), 32 * scale, IM_COL32(6, 17, 33, 210));d->AddCircle(p(552, 260), 32 * scale, IM_COL32(92, 160, 240, 255));d->AddLine(p(523, 260), p(581, 260), LINE);d->AddLine(p(552, 231), p(552, 289), LINE);for (int i = 0;i < 3;i++) d->AddCircleFilled(p(540 + i * 10, 250 + i * 7), 2.5f * scale, ink(espPalette.details[0])); }
                    }
                    label(497, 601, "CHARACTER PREVIEW  /  LOCAL OVERLAYS", 10, MUTED);
                }
                else {
                    const float y = 175.f, h = 429.f;
                    card(253, y, 396, h, headingLeft);
                    card(660, y, 420, h, headingRight);
                    const float start = y + 60.f;
                    for (int i = 0;i < 4;++i) {
                        ImGui::PushID(i);
                        row(253, start + 54.f * i, 396, leftLabels[i], leftValues[i], "LeftOption");
                        row(660, start + 54.f * i, 420, rightLabels[i], rightValues[i], "RightOption");
                        if (i < 3) {
                            float py = start + 50.f + 54.f * i;
                            line(285, py, 617, py);line(688, py, 1048, py);
                        }
                        ImGui::PopID();
                    }
                }
            }

            ImGui::PopFont();
            
            // Clean footer: profile controls removed (skin presets remain in sidecar).
            if (openColourPicker) {
                ImGui::OpenPopup("##LiveColourPicker");
                ImGui::SetNextWindowPos(editedColourPopupPos, ImGuiCond_Appearing);
            }
            ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(12 * scale, 12 * scale));
            ImGui::PushFont(ImGui::GetFont(), 13.f * scale);
            
            // Live colour picker popup: updates the preview in real time as the user adjusts the colour sliders. The editedColour pointer is set to the selected colour, and the editedColourEnabled pointer is set to true if the colour is enabled.
            if (ImGui::BeginPopup("##LiveColourPicker", ImGuiWindowFlags_NoMove)) {
                if (editedColour) {
                    ImGui::TextUnformatted(editedColourTitle.c_str());
                    ImGui::SetNextItemWidth(236 * scale);
                    const ImGuiColorEditFlags pickerFlags = ImGuiColorEditFlags_InputRGB | ImGuiColorEditFlags_DisplayRGB | ImGuiColorEditFlags_DisplayHex | ImGuiColorEditFlags_Uint8 | ImGuiColorEditFlags_PickerHueBar | ImGuiColorEditFlags_AlphaBar | ImGuiColorEditFlags_NoSidePreview | ImGuiColorEditFlags_NoOptions;
                    if (ImGui::ColorPicker4("##liveValue", &editedColour->x, pickerFlags)) {
                        if (editedColourEnabled) *editedColourEnabled = true;
                        profileSaved = false;
                    }
                    ImGui::TextDisabled("Updates the preview live");
                }
                ImGui::EndPopup();
            }
            ImGui::PopFont();
            ImGui::PopStyleVar();
        }
        ImGui::End();
        ImGui::PopStyleVar();
    }

}
