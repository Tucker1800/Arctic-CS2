#pragma once
#include "imgui.h"
#include <algorithm>

namespace arctic_theme {
inline const ImVec4 defaultMenu{6.f/255,14.f/255,26.f/255,1};
inline const ImVec4 defaultAccent{0.f,170.f/255,1,1};
inline const ImVec4 defaultButton{25.f/255,44.f/255,84.f/255,1};
inline const ImVec4 defaultToggle{.03f,.56f,1,1};
inline ImVec4 Accent() { return defaultAccent; }
inline ImVec4 Button() { return defaultButton; }
inline ImVec4 Toggle() { return defaultToggle; }
inline ImVec4 Tone(ImVec4 c,float factor,float alpha=1.f) {
    return {std::clamp(c.x*factor,0.f,1.f),std::clamp(c.y*factor,0.f,1.f),std::clamp(c.z*factor,0.f,1.f),alpha};
}
inline ImVec4 Border() { return ImVec4(.18f,.45f,.67f,.9f); }
inline ImVec4 Text() { return ImVec4(242.f/255,246.f/255,1,1); }
inline ImVec4 Muted() { return ImVec4(150.f/255,179.f/255,204.f/255,1); }
inline ImVec4 Surface(float factor=1.f) { return Tone(defaultMenu,factor); }
inline ImVec4 TabSurface() { return Tone(defaultAccent,.20f); }
inline void Reset() {}
// Scoped per menu frame; the game's ImGui state is restored afterwards.
struct Scope {
    Scope() {
        ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize,1.f);
        ImGui::PushStyleColor(ImGuiCol_Text,Text());
        ImGui::PushStyleColor(ImGuiCol_TextDisabled,Muted());
        ImGui::PushStyleColor(ImGuiCol_Border,Border());
        ImGui::PushStyleColor(ImGuiCol_Separator,Border());
        ImGui::PushStyleColor(ImGuiCol_Button,Button());
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered,Tone(Button(),1.5f));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive,Tone(Button(),2.f));
        ImGui::PushStyleColor(ImGuiCol_FrameBg,Surface(1.8f));
        ImGui::PushStyleColor(ImGuiCol_FrameBgHovered,Tone(Button(),1.3f));
        ImGui::PushStyleColor(ImGuiCol_FrameBgActive,Tone(Button(),1.7f));
        ImGui::PushStyleColor(ImGuiCol_SliderGrab,Accent());
        ImGui::PushStyleColor(ImGuiCol_SliderGrabActive,Tone(Accent(),1.2f));
        ImGui::PushStyleColor(ImGuiCol_Header,Tone(Accent(),.4f));
        ImGui::PushStyleColor(ImGuiCol_HeaderHovered,Tone(Accent(),.6f));
        ImGui::PushStyleColor(ImGuiCol_HeaderActive,Tone(Accent(),.8f));
        ImGui::PushStyleColor(ImGuiCol_NavCursor,Accent());
        ImGui::PushStyleColor(ImGuiCol_PopupBg,Surface(1.5f));
    }
    ~Scope() { ImGui::PopStyleColor(17);ImGui::PopStyleVar(); }
};
}
