#include "base_menu.h"
#include "ArcticUiControls.hpp"
#include "skin_changer.h"
#include "imgui.h"
#include "CsgoWeaponIcons.h"
#include <algorithm>
#include <fstream>
#include <string>
#include <cstdlib>
#include <cstdio>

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
    // Menu configuration only; no aiming or input automation is performed here.
    struct AimSettings {
        bool enabled = false;
        ImGuiKey key = ImGuiKey_MouseRight;
        int mode = 0, bone = 0;
        float smoothness = 5.f, fov = 120.f;
        int reactionDelay = 0;
        bool players = false, enemiesOnly = false, team = false;
        bool visibilityCheck = false, smokeCheck = false, flashCheck = false;
        bool recoilControl = false, silentAim = false, autoStop = false;
    };
    AimSettings aimSettings;
    bool capturingAimKey = false;
    int aimCaptureFrame = 0;

    const char* AimKeyName(ImGuiKey key) {
        switch(key) {
        case ImGuiKey_MouseLeft: return "Mouse 1";
        case ImGuiKey_MouseRight: return "Mouse 2";
        case ImGuiKey_MouseMiddle: return "Mouse 3";
        case ImGuiKey_MouseX1: return "Mouse 4";
        case ImGuiKey_MouseX2: return "Mouse 5";
        default: return ImGui::GetKeyName(key);
        }
    }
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
        aimSettings = AimSettings(); capturingAimKey = false;
        const bool leftDefault[4] = { false, false, false, false };
        const bool rightDefault[4] = { false, false, false, false };
        for (int i = 0; i < 4; ++i) {
            espLeft[i] = leftDefault[i];
            espRight[i] = rightDefault[i];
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

    void DrawEspPreview(ImVec2 at, ImVec2 available) {
        ImDrawList* d = ImGui::GetWindowDrawList();
        const float scale = std::max(.1f, std::min(available.x / 396.f, available.y / 383.f));
        const ImVec2 offset(at.x + (available.x - 396.f * scale) * .5f,
            at.y + (available.y - 383.f * scale) * .5f);
        auto p = [&](float x, float y) { return ImVec2(offset.x + (x - 487.f) * scale, offset.y + (y - 216.f) * scale); };
        auto rect = [&](float x, float y, float w, float h, ImU32 colour, float radius = 0.f) {
            d->AddRectFilled(p(x,y), p(x+w,y+h), colour, radius * scale);
        };
        auto border = [&](float x, float y, float w, float h, ImU32 colour, float radius = 0.f) {
            d->AddRect(p(x,y), p(x+w,y+h), colour, radius * scale);
        };
        auto label = [&](float x, float y, const char* text, float size, ImU32 colour) {
            d->AddText(ImGui::GetFont(), size * scale, p(x,y), colour, text);
        };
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
            ImFont* iconFont = csgo_icons::font;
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
        style.Colors[ImGuiCol_FrameBgHovered] = Color(30, 50, 81);
        style.Colors[ImGuiCol_FrameBgActive] = Color(40, 67, 104);
        style.Colors[ImGuiCol_PopupBg] = Color(8, 15, 29);
        style.Colors[ImGuiCol_Separator] = Color(38, 62, 98);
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
            if (page) {
                const char* pages[] = { "aimbot", "esp", "skins", "misc", "settings" };
                for (int i = 0; i < 5; ++i) if (std::string(page) == pages[i]) activeTab = i;
            }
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
        if (display.x <= 0 || display.y <= 0) return;
        const float scale = std::max(.1f, std::min({1.f, (display.x-20.f)/860.f, (display.y-20.f)/640.f}));
        const ImVec2 menuSize(860.f*scale,640.f*scale);
        ImGui::SetNextWindowSize(menuSize,ImGuiCond_Always);
        ImGui::SetNextWindowPos(ImVec2(display.x*.5f,display.y*.5f),ImGuiCond_FirstUseEver,ImVec2(.5f,.5f));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,ImVec2(0,0));
        const ImGuiWindowFlags flags=ImGuiWindowFlags_NoDecoration|ImGuiWindowFlags_NoSavedSettings|
            ImGuiWindowFlags_NoBackground|ImGuiWindowFlags_NoScrollWithMouse;
        if (ImGui::Begin("##ArcticPreview",nullptr,flags)) {
            const ImVec2 position=ImGui::GetWindowPos();
            ImGui::SetWindowPos(ImVec2(std::clamp(position.x,0.f,std::max(0.f,display.x-menuSize.x)),
                std::clamp(position.y,0.f,std::max(0.f,display.y-menuSize.y))));
            const ImVec2 origin=ImGui::GetWindowPos();
            ImDrawList* draw=ImGui::GetWindowDrawList();
            auto p=[&](float x,float y) {return ImVec2(origin.x+x*scale,origin.y+y*scale);};
            auto box=[&](float x,float y,float w,float h,ImU32 colour,float radius=0.f) {
                draw->AddRectFilled(p(x,y),p(x+w,y+h),colour,radius*scale);
            };
            auto text=[&](float x,float y,const char* value,float size,ImU32 colour) {
                draw->AddText(ImGui::GetFont(),size*scale,p(x,y),colour,value);
            };
            auto button=[&](const char* id,float x,float y,float w,float h) {
                ImGui::SetCursorScreenPos(p(x,y));return ImGui::InvisibleButton(id,ImVec2(w*scale,h*scale));
            };
            box(0,0,860,640,IM_COL32(6,14,26,255),12);
            box(1,1,858,58,IM_COL32(9,19,34,255),11);
            box(1,60,67,579,IM_COL32(8,17,31,255),11);
            draw->AddRect(p(0,0),p(860,640),IM_COL32(52,75,106,210),12*scale);
            draw->AddLine(p(0,60),p(860,60),IM_COL32(31,48,72,255));
            draw->AddLine(p(68,60),p(68,640),IM_COL32(31,48,72,255));
            ImFont* titleFont=gTitleFont?gTitleFont:ImGui::GetFont();
            draw->AddText(titleFont,20*scale,p(24,18),WHITE,"ARCTIC");
            const float brandWidth=titleFont->CalcTextSizeA(20*scale,10000,0,"ARCTIC").x/scale;
            text(24+brandWidth+12,25,"INTERNAL",10,MUTED);
            button("##dragHeader",238,4,192,48);
            if(ImGui::IsItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Left)) {
                const ImVec2 delta=ImGui::GetIO().MouseDelta;
                ImGui::SetWindowPos(ImVec2(origin.x+delta.x,origin.y+delta.y));
            }
            ImGui::PushFont(ImGui::GetFont(),13.f*scale);
            ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding,5.f*scale);
            ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,ImVec2(8*scale,6*scale));
            ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing,ImVec2(8*scale,7*scale));
            static char settingsSearch[96]{};
            ImGui::PushFont(ImGui::GetFont(),14.f*scale);
            ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding,18.f*scale);
            ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,ImVec2(40*scale,11*scale));
            ImGui::SetCursorScreenPos(p(446,12));ImGui::SetNextItemWidth(390*scale);
            if(activeTab==2) {
                auto& skins=skin_changer::Get();
                ImGui::InputTextWithHint("##settingsSearch","Search weapons...",skins.weaponSearch,sizeof(skins.weaponSearch));
            } else ImGui::InputTextWithHint("##settingsSearch","Search settings...",settingsSearch,sizeof(settingsSearch));
            draw->AddCircle(p(466,28),6.f*scale,MUTED,32,1.6f*scale);
            draw->AddLine(p(470.5f,32.5f),p(475,37),MUTED,1.6f*scale);
            ImGui::PopStyleVar(2);ImGui::PopFont();
            auto matches=[&](const char* value) {
                std::string label=value, query=settingsSearch;
                std::transform(label.begin(),label.end(),label.begin(),[](unsigned char c){return char(std::tolower(c));});
                std::transform(query.begin(),query.end(),query.begin(),[](unsigned char c){return char(std::tolower(c));});
                return query.empty() || label.find(query)!=std::string::npos;
            };
            auto icon=[&](int index,ImVec2 centre,ImU32 colour) {
                auto q=[&](float x,float y){return ImVec2(centre.x+x*scale,centre.y+y*scale);};
                auto line=[&](float ax,float ay,float bx,float by){draw->AddLine(q(ax,ay),q(bx,by),colour,1.7f*scale);};
                if(index==0) {
                    draw->AddCircle(centre,8*scale,colour,32,1.7f*scale);
                    draw->AddCircleFilled(centre,1.5f*scale,colour);
                    line(-12,0,-5,0);line(5,0,12,0);line(0,-12,0,-5);line(0,5,0,12);
                } else if(index==1) {
                    draw->AddBezierCubic(q(-12,0),q(-5,-10),q(5,-10),q(12,0),colour,1.7f*scale);
                    draw->AddBezierCubic(q(-12,0),q(-5,10),q(5,10),q(12,0),colour,1.7f*scale);
                    draw->AddCircle(centre,4*scale,colour,24,1.7f*scale);
                } else if(index==2) {
                    draw->AddCircle(centre,10*scale,colour,32,1.7f*scale);
                    for(ImVec2 dot:{ImVec2(-4,-4),ImVec2(2,-5),ImVec2(-5,2)})draw->AddCircleFilled(q(dot.x,dot.y),1.5f*scale,colour);
                    draw->AddCircle(q(4,4),3*scale,colour,24,1.7f*scale);
                } else if(index==3) {
                    for(int n=0;n<4;++n)draw->AddRect(q((n%2)*11-9,(n/2)*11-9),q((n%2)*11-2,(n/2)*11-2),colour,1.5f*scale,0,1.7f*scale);
                } else {
                    line(-10,-7,10,-7);line(-10,0,10,0);line(-10,7,10,7);
                    draw->AddCircleFilled(q(-3,-7),2.6f*scale,colour);
                    draw->AddCircleFilled(q(4,0),2.6f*scale,colour);
                    draw->AddCircleFilled(q(-4,7),2.6f*scale,colour);
                }
            };
            for(int i=0;i<5;++i) {
                ImGui::PushID(i);const float y=82.f+i*52.f;
                const bool selected=i==activeTab;
                if(selected) {
                    box(10,y,48,42,IM_COL32(15,29,48,255),8);
                    draw->AddRect(p(10,y),p(58,y+42),IM_COL32(77,119,179,120),8*scale,0,scale);
                }
                icon(i,p(34,y+21),selected?IM_COL32(223,233,246,255):IM_COL32(137,158,188,255));
                if(button("##tab",10,y,48,42)) {activeTab=i;settingsSearch[0]=0;capturingAimKey=false;}
                ImGui::PopID();
            }
            text(94,80,tabs[activeTab],24,WHITE);
            const char* descriptions[]={"Configure aim behaviour and targeting options.","Configure player and world overlay previews.",
                "Choose finishes and adjust local presets.","Additional interface preview options.","Appearance, interface and session settings."};
            text(94,114,descriptions[activeTab],12,MUTED);
            bool openColourPicker=false;
            auto beginCard=[&](const char* id,const char* title,float x,float y,float w,float h) {
                ImGui::SetCursorScreenPos(p(x,y));
                ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,ImVec2(14*scale,14*scale));
                ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding,9*scale);
                ImGui::PushStyleColor(ImGuiCol_ChildBg,ImVec4(.041f,.073f,.123f,1));
                ImGui::PushStyleColor(ImGuiCol_Border,ImVec4(.15f,.23f,.35f,.7f));
                ImGui::BeginChild(id,ImVec2(w*scale,h*scale),ImGuiChildFlags_Borders,ImGuiWindowFlags_NoScrollbar);
                ImGui::PushFont(titleFont,14*scale);ImGui::TextUnformatted(title);ImGui::PopFont();
                ImGui::Separator();ImGui::Spacing();
            };
            auto endCard=[&]() {ImGui::EndChild();ImGui::PopStyleColor(2);ImGui::PopStyleVar(2);};
            auto section=[&](const char* title){ImGui::Spacing();ImGui::TextDisabled("%s",title);ImGui::Separator();};
            auto swatch=[&](const char* id,ImVec4& colour,bool* enabled,const char* title) {
                ImGui::SameLine();
                ImGui::SetCursorPosX(ImGui::GetWindowWidth()-32.f*scale);
                if(ImGui::ColorButton(id,colour,ImGuiColorEditFlags_NoTooltip|ImGuiColorEditFlags_NoDragDrop,ImVec2(18*scale,18*scale))) {
                    editedColour=&colour;editedColourEnabled=enabled;editedColourTitle=title;
                    editedColourPopupPos=ImGui::GetItemRectMin();openColourPicker=true;
                }
            };
            auto check=[&](const char* id,const char* title,bool& value,ImVec4* colour=nullptr,bool always=false) {
                if(!always && !matches(title))return;
                ImGui::PushID(id);
                ImGui::BeginGroup();
                if(arctic_ui::Checkbox("##check",ImGui::GetCursorScreenPos(),&value,scale))profileSaved=false;
                ImGui::SameLine(0,9*scale);ImGui::TextUnformatted(title);
                if(colour)swatch("##colour",*colour,&value,title);
                ImGui::EndGroup();ImGui::PopID();
            };
            auto select=[&](const char* id,const char* title,const char* const* options,int count,int& value,ImVec4* colour=nullptr) {
                if(!matches(title))return;
                ImGui::PushID(id);
                ImGui::AlignTextToFramePadding();ImGui::TextUnformatted(title);
                const float rightPadding=colour?42.f:0.f;
                ImGui::SameLine(ImGui::GetWindowWidth()*.49f);
                ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x-rightPadding*scale);
                const ImVec2 at=ImGui::GetCursorScreenPos();
                const float width=ImGui::CalcItemWidth(), height=ImGui::GetFrameHeight();
                ImDrawList* list=ImGui::GetWindowDrawList();
                if(ImGui::BeginCombo("##select","",ImGuiComboFlags_NoArrowButton)) {
                    ImGui::PushStyleVar(ImGuiStyleVar_SelectableTextAlign,ImVec2(.5f,.5f));
                    for(int n=0;n<count;++n)if(ImGui::Selectable(options[n],n==value)){value=n;profileSaved=false;}
                    ImGui::PopStyleVar();ImGui::EndCombo();
                }
                const ImVec2 size=ImGui::CalcTextSize(options[value]);
                list->AddText(ImVec2(at.x+(width-size.x)*.5f,at.y+(height-size.y)*.5f),ImGui::GetColorU32(ImGuiCol_Text),options[value]);
                if(colour)swatch("##colour",*colour,nullptr,title);
                ImGui::PopID();
            };
            if(activeTab==0) {
                beginCard("##aimGeneral","Targeting",94,152,364,468);
                check("aimEnabled","Enable Aimbot",aimSettings.enabled,nullptr,true);
                if(!aimSettings.enabled)capturingAimKey=false;
                ImGui::BeginDisabled(!aimSettings.enabled);
                if(matches("Aim Key")) {
                    ImGui::AlignTextToFramePadding();ImGui::TextUnformatted("Aim Key");
                    ImGui::SameLine(ImGui::GetWindowWidth()*.49f);
                    const char* keyText=capturingAimKey?"Press a key...":AimKeyName(aimSettings.key);
                    if(ImGui::Button(keyText,ImVec2(ImGui::GetContentRegionAvail().x,0))) {
                        capturingAimKey=true;aimCaptureFrame=ImGui::GetFrameCount();
                    }
                }
                if(capturingAimKey && ImGui::GetFrameCount()>aimCaptureFrame+1) {
                    if(ImGui::IsKeyPressed(ImGuiKey_Escape,false))capturingAimKey=false;
                    else for(int key=ImGuiKey_NamedKey_BEGIN;key<=ImGuiKey_MouseX2;++key) {
                        if(key>=ImGuiKey_GamepadStart && key<ImGuiKey_MouseLeft)continue;
                        if(ImGui::IsKeyPressed(static_cast<ImGuiKey>(key),false)) {
                            aimSettings.key=static_cast<ImGuiKey>(key);capturingAimKey=false;profileSaved=false;break;
                        }
                    }
                }
                const char* aimModes[]={"On Hold","Toggle"};
                const char* bones[]={"Head","Neck","Chest","Stomach","Pelvis"};
                select("aimMode","Aim Mode",aimModes,2,aimSettings.mode);
                select("aimBone","Target Bone",bones,5,aimSettings.bone);
                auto aimSlider=[&](const char* id,const char* title,float& value,float min,float max,const char* format="%.0f") {
                    if(!matches(title))return;
                    ImGui::Spacing();ImGui::TextUnformatted(title);
                    const ImVec2 labelAt=ImGui::GetItemRectMin();
                    char number[24];std::snprintf(number,sizeof(number),format,value);
                    arctic_ui::SliderValue(number,ImVec2(ImGui::GetWindowPos().x+ImGui::GetWindowWidth()-14*scale,labelAt.y),scale,WHITE);
                    ImGui::SetNextItemWidth(-1);
                    if(arctic_ui::SliderFloat(id,&value,min,max,scale))profileSaved=false;
                };
                aimSlider("##smoothness","Smoothness",aimSettings.smoothness,1,10,"%.1f");
                aimSlider("##fov","FOV",aimSettings.fov,1,180);
                if(matches("Reaction Delay")) {
                    ImGui::Spacing();ImGui::TextUnformatted("Reaction Delay");
                    const ImVec2 at=ImGui::GetItemRectMin();
                    char delay[24];std::snprintf(delay,sizeof(delay),"%d ms",aimSettings.reactionDelay);
                    arctic_ui::SliderValue(delay,ImVec2(ImGui::GetWindowPos().x+ImGui::GetWindowWidth()-14*scale,at.y),scale,WHITE);
                    ImGui::SetNextItemWidth(-1);
                    if(arctic_ui::SliderInt("##reactionDelay",&aimSettings.reactionDelay,0,500,scale))profileSaved=false;
                }
                ImGui::EndDisabled();endCard();
                beginCard("##aimFilters","Filters & Tweaks",474,152,364,468);
                ImGui::BeginDisabled(!aimSettings.enabled);
                check("aimPlayers","Target Players",aimSettings.players);
                check("aimEnemiesOnly","Target Enemies Only",aimSettings.enemiesOnly);
                check("aimTeam","Target Team",aimSettings.team);
                check("aimVisibility","Visibility Check",aimSettings.visibilityCheck);
                check("aimSmoke","Smoke Check",aimSettings.smokeCheck);
                check("aimFlash","Flash Check",aimSettings.flashCheck);
                check("aimRecoil","Recoil Control",aimSettings.recoilControl);
                check("aimSilent","Silent Aim",aimSettings.silentAim);
                check("aimAutoStop","Auto Stop",aimSettings.autoStop);
                ImGui::EndDisabled();endCard();
            } else if(activeTab==2) {
                ImGui::SetCursorScreenPos(p(94,152));
                ImGui::BeginChild("##skinsBody",ImVec2(744*scale,468*scale),0,ImGuiWindowFlags_NoScrollbar|ImGuiWindowFlags_NoBackground);
                const float skinScale=scale*744.f/827.f;
                const ImVec2 at=ImGui::GetCursorScreenPos();
                skin_changer::Render(ImGui::GetWindowDrawList(),ImVec2(at.x-253*skinScale,at.y-174*skinScale),skinScale,activeProfile,&profileSaved,1.f);
                ImGui::SetCursorScreenPos(ImVec2(at.x,at.y+506*skinScale));ImGui::Dummy(ImVec2(1,1));
                ImGui::EndChild();
            } else if(activeTab==1) {
                beginCard("##playerCard","Players & world",94,152,364,468);
                check("master","ESP enabled",espEnabled,nullptr,true);
                ImGui::BeginDisabled(!espEnabled);
                section("PLAYERS");check("team","Team check",espExtras[4]);
                int boxMode=espLeft[3]?2:(espLeft[0]?1:0);
                const char* boxes[]={"Off","2D","3D"};
                select("box","Box",boxes,3,boxMode,espLeft[3]?&espPalette.box3d:&espPalette.box);
                espLeft[0]=boxMode==1;espLeft[3]=boxMode==2;
                check("name","Player name",espLeft[1],&espPalette.name);
                check("health","Health bar",espLeft[2],&espPalette.health);
                check("skeleton","Skeleton",espExtras[1],&espPalette.skeleton);
                check("distance","Distance label",espExtras[3],&espPalette.distance);
                section("WORLD");
                const char* world[]={"Weapons","Chickens","Hostages","Other entities"};
                for(int i=0;i<4;++i){ImGui::PushID(i);check("world",world[i],espRight[i],&espPalette.world[i]);ImGui::PopID();}
                section("CHAMS");const char* chams[]={"Off","Flat","Shaded","Glow"};
                select("chams","Style",chams,4,chamsMode);
                check("visible","Visible",chamsInView,&chamsVisible);
                check("occluded","Behind walls",chamsBehindWalls,&chamsOccluded);
                ImGui::EndDisabled();endCard();
                beginCard("##previewCard","Preview",474,152,364,250);
                DrawEspPreview(ImGui::GetCursorScreenPos(),ImGui::GetContentRegionAvail());endCard();
                beginCard("##extraCard","Extra",474,418,364,202);
                ImGui::BeginDisabled(!espEnabled);
                check("snap","Snap lines",espExtras[0],&espPalette.snap);
                const char* weapons[]={"Off","Text","Icons"};
                select("weapon","Weapon",weapons,3,weaponLabelMode,&espPalette.weapon);espExtras[2]=weaponLabelMode!=0;
                const char* details[]={"Radar (2D)","Grenade prediction","Defuse kit","Dropped bomb","Spectator list"};
                for(int i=0;i<5;++i){ImGui::PushID(i);check("detail",details[i],espDetails[i],&espPalette.details[i]);ImGui::PopID();}
                if(matches("Max distance")) {
                    ImGui::TextUnformatted("Max distance");char distance[24];std::snprintf(distance,sizeof(distance),"%.0f m",espRange);
                    const ImVec2 labelAt=ImGui::GetItemRectMin();
                    arctic_ui::SliderValue(distance,ImVec2(ImGui::GetWindowPos().x+ImGui::GetWindowWidth()-14*scale,labelAt.y),scale,WHITE);
                    ImGui::SetNextItemWidth(-1);
                    if(arctic_ui::SliderFloat("##range",&espRange,1,100,scale))profileSaved=false;
                }
                ImGui::EndDisabled();endCard();
            } else {
                const char* miscGeneral[]={"Show status","Display counters","Screen indicators","Debug labels"};
                const char* miscVisual[]={"Compact overlay","Highlight items","Show notifications","Extra markers"};
                const char* settingGeneral[]={"Enable animations","Compact mode","Debug layout","Extra borders"};
                const char* settingVisual[]={"Blue accents","Preview grid","Show status","Extra markers"};
                const char* const* left=activeTab==3?miscGeneral:settingGeneral;
                const char* const* right=activeTab==3?miscVisual:settingVisual;
                bool* leftState=activeTab==3?miscLeft:settingsLeft;
                bool* rightState=activeTab==3?miscRight:settingsRight;
                beginCard("##generalCard",activeTab==4?"Interface":"General",94,152,364,468);
                for(int i=0;i<4;++i){ImGui::PushID(i);check("left",left[i],leftState[i]);ImGui::PopID();}endCard();
                beginCard("##visualCard",activeTab==4?"Appearance & session":"Visuals",474,152,364,468);
                for(int i=0;i<4;++i){ImGui::PushID(i);check("right",right[i],rightState[i]);ImGui::PopID();}
                if(activeTab==4) {
                    section("SESSION");ImGui::TextDisabled("Close Arctic safely.");
                    if(ImGui::Button("Unload",ImVec2(-1,28*scale)))*stopRequested=true;
                }
                endCard();
            }
            if(openColourPicker) {ImGui::OpenPopup("##LiveColourPicker");ImGui::SetNextWindowPos(editedColourPopupPos,ImGuiCond_Appearing);}
            ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,ImVec2(12*scale,12*scale));
            if(ImGui::BeginPopup("##LiveColourPicker",ImGuiWindowFlags_NoMove)) {
                if(editedColour) {
                    ImGui::TextUnformatted(editedColourTitle.c_str());ImGui::SetNextItemWidth(236*scale);
                    if(ImGui::ColorPicker4("##liveValue",&editedColour->x,ImGuiColorEditFlags_NoTooltip|ImGuiColorEditFlags_AlphaBar|ImGuiColorEditFlags_NoSidePreview|ImGuiColorEditFlags_NoOptions)) {
                        if(editedColourEnabled)*editedColourEnabled=true;profileSaved=false;
                    }
                }
                ImGui::EndPopup();
            }
            ImGui::PopStyleVar();ImGui::PopStyleVar(3);ImGui::PopFont();
        }
        ImGui::End();ImGui::PopStyleVar();
    }
}
