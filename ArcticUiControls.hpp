#pragma once
#include "imgui.h"
#include <algorithm>
#include <string>
#include <cfloat>

namespace arctic_ui {
inline bool animationsEnabled=false;
inline void GradientRect(ImDrawList* draw, ImVec2 min, ImVec2 max, float rounding, ImU32 left, ImU32 right) {
    const int first = draw->VtxBuffer.Size;
    draw->AddRectFilled(min, max, left, rounding);
    const float width = std::max(1.f, max.x - min.x);
    for (int i = first; i < draw->VtxBuffer.Size; ++i) {
        ImDrawVert& vertex = draw->VtxBuffer[i];
        const float t = std::clamp((vertex.pos.x - min.x) / width, 0.f, 1.f);
        ImU32 colour = 0;
        for (int shift : { IM_COL32_R_SHIFT, IM_COL32_G_SHIFT, IM_COL32_B_SHIFT, IM_COL32_A_SHIFT }) {
            const int a = (left >> shift) & 255, b = (right >> shift) & 255;
            colour |= ImU32(a + (b - a) * t) << shift;
        }
        vertex.col = colour;
    }
}

// Native button behaviour preserves pointer, keyboard and disabled-state handling.
inline bool Toggle(const char* id, ImVec2 position, bool* value, float scale) {
    ImGui::SetCursorScreenPos(position);
    const bool changed=ImGui::InvisibleButton(id,ImVec2(36*scale,18*scale),ImGuiButtonFlags_EnableNav);
    if(changed)*value=!*value;
    const bool hovered=ImGui::IsItemHovered();
    const ImVec2 min=ImGui::GetItemRectMin(),max=ImGui::GetItemRectMax();
    ImDrawList* draw=ImGui::GetWindowDrawList();
    ImVec4 left=*value?ImVec4(.13f,.36f,.81f,1):ImVec4(.075f,.12f,.20f,1);
    ImVec4 right=*value?ImVec4(.18f,.56f,.93f,1):ImVec4(.13f,.21f,.32f,1);
    if(hovered){left.x+=.035f;left.y+=.035f;left.z+=.035f;right.x+=.035f;right.y+=.035f;right.z+=.035f;}
    GradientRect(draw,min,max,9*scale,ImGui::GetColorU32(left),ImGui::GetColorU32(right));
    draw->AddRect(min,max,ImGui::GetColorU32(ImVec4(.31f,.42f,.60f,.65f)),9*scale,0,scale);
    auto* storage=ImGui::GetStateStorage();
    const ImGuiID animationId=ImGui::GetID(id)^0x7139u;
    const float target=*value?1.f:0.f;
    float progress=storage->GetFloat(animationId,target);
    progress=animationsEnabled?progress+(target-progress)*std::min(1.f,ImGui::GetIO().DeltaTime*18.f):target;
    storage->SetFloat(animationId,progress);
    const ImVec2 knob(min.x+(9+18*progress)*scale,min.y+9*scale);
    draw->AddCircleFilled(ImVec2(knob.x,knob.y+scale),6.5f*scale,ImGui::GetColorU32(IM_COL32(0,0,0,80)));
    draw->AddCircleFilled(knob,6.5f*scale,ImGui::GetColorU32(*value?ImVec4(.96f,.98f,1,1):ImVec4(.57f,.65f,.77f,1)),24);
    if(ImGui::IsItemFocused())draw->AddRect(ImVec2(min.x-2*scale,min.y-2*scale),ImVec2(max.x+2*scale,max.y+2*scale),ImGui::GetColorU32(IM_COL32(96,165,255,220)),11*scale,0,scale);
    return changed;
}
inline bool MoreButton(const char* id,ImVec2 position,float scale) {
    ImGui::SetCursorScreenPos(position);
    const bool pressed=ImGui::InvisibleButton(id,ImVec2(18*scale,18*scale),ImGuiButtonFlags_EnableNav);
    ImDrawList* draw=ImGui::GetWindowDrawList();
    const ImU32 colour=ImGui::GetColorU32(ImGui::IsItemHovered()?ImGuiCol_Text:ImGuiCol_TextDisabled);
    for(int i=0;i<3;++i)draw->AddCircleFilled(ImVec2(position.x+(4+5*i)*scale,position.y+9*scale),1.4f*scale,colour,12);
    return pressed;
}
inline bool DropdownButton(const char* id,const char* label,float width,float scale) {
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding,7*scale);
    ImGui::PushStyleVar(ImGuiStyleVar_ButtonTextAlign,ImVec2(.5f,.5f));
    ImGui::PushStyleColor(ImGuiCol_Button,ImGui::GetStyleColorVec4(ImGuiCol_FrameBg));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered,ImGui::GetStyleColorVec4(ImGuiCol_FrameBgHovered));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive,ImGui::GetStyleColorVec4(ImGuiCol_FrameBgActive));
    const std::string text=std::string(label)+"###"+id;
    const bool pressed=ImGui::Button(text.c_str(),ImVec2(width,ImGui::GetFrameHeight()));
    ImGui::PopStyleColor(3);ImGui::PopStyleVar(2);return pressed;
}
inline bool BeginDropdownPopup(const char* id,ImVec2 at,float width,float height,float scale) {
    ImGui::SetNextWindowPos(ImVec2(at.x,at.y+height+6*scale),ImGuiCond_Appearing);
    ImGui::SetNextWindowSizeConstraints(ImVec2(width,0),ImVec2(width,FLT_MAX));
    ImGui::PushStyleVar(ImGuiStyleVar_PopupRounding,10*scale);
    ImGui::PushStyleVar(ImGuiStyleVar_PopupBorderSize,scale);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,ImVec2(8*scale,8*scale));
    ImGui::PushStyleColor(ImGuiCol_PopupBg,ImVec4(.03f,.065f,.12f,1));
    ImGui::PushStyleColor(ImGuiCol_Border,ImVec4(.18f,.30f,.47f,.85f));
    ImGui::PushStyleColor(ImGuiCol_HeaderHovered,ImVec4(.13f,.25f,.43f,1));
    if(ImGui::BeginPopup(id,ImGuiWindowFlags_NoMove|ImGuiWindowFlags_NoScrollbar))return true;
    ImGui::PopStyleColor(3);ImGui::PopStyleVar(3);return false;
}
inline void EndDropdownPopup(){ImGui::EndPopup();ImGui::PopStyleColor(3);ImGui::PopStyleVar(3);}
inline void BeginSliderStyle(float scale) {
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(0, 6.f * scale));
    ImGui::PushStyleVar(ImGuiStyleVar_GrabMinSize, 14.f * scale);
    for (ImGuiCol colour : { ImGuiCol_FrameBg, ImGuiCol_FrameBgHovered,
        ImGuiCol_FrameBgActive, ImGuiCol_SliderGrab, ImGuiCol_SliderGrabActive })
        ImGui::PushStyleColor(colour, ImVec4(0, 0, 0, 0));
}

inline void EndSliderStyle(float progress, float scale) {
    const bool hovered = ImGui::IsItemHovered(), active = ImGui::IsItemActive();
    const ImVec2 min = ImGui::GetItemRectMin(), max = ImGui::GetItemRectMax();
    ImGui::PopStyleColor(5);
    ImGui::PopStyleVar(2);
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const float left = min.x + 9.f * scale, right = max.x - 9.f * scale;
    const float y = (min.y + max.y) * .5f;
    progress = std::clamp(progress, 0.f, 1.f);
    const float x = left + (right - left) * progress;
    draw->AddRectFilled(ImVec2(left, y - 2.f * scale), ImVec2(right, y + 2.f * scale),
        ImGui::GetColorU32(IM_COL32(36, 55, 85, 255)), 2.f * scale);
    if (progress > 0.f)
        GradientRect(draw, ImVec2(left, y - 2.f * scale), ImVec2(x, y + 2.f * scale),
            2.f * scale, ImGui::GetColorU32(IM_COL32(52, 109, 255, 255)), ImGui::GetColorU32(IM_COL32(54, 187, 255, 255)));
    if (hovered || active)
        draw->AddCircleFilled(ImVec2(x, y), 10.f * scale, ImGui::GetColorU32(IM_COL32(67, 153, 255, 35)));
    draw->AddCircleFilled(ImVec2(x, y + scale), 6.f * scale, ImGui::GetColorU32(IM_COL32(0, 0, 0, 80)));
    draw->AddCircleFilled(ImVec2(x, y), 5.5f * scale, ImGui::GetColorU32(IM_COL32(242, 246, 255, 255)));
    draw->AddCircle(ImVec2(x, y), 5.5f * scale, ImGui::GetColorU32(IM_COL32(94, 166, 255, 255)), 0, scale);
}

inline bool SliderFloat(const char* id, float* value, float min, float max, float scale) {
    BeginSliderStyle(scale);
    const bool changed = ImGui::SliderFloat(id, value, min, max, "", ImGuiSliderFlags_NoInput);
    EndSliderStyle(max > min ? (*value - min) / (max - min) : 0.f, scale);
    return changed;
}

inline bool SliderInt(const char* id, int* value, int min, int max, float scale) {
    BeginSliderStyle(scale);
    const bool changed = ImGui::SliderInt(id, value, min, max, "", ImGuiSliderFlags_NoInput);
    EndSliderStyle(max > min ? float(*value - min) / float(max - min) : 0.f, scale);
    return changed;
}

inline void SliderValue(const char* text, ImVec2 right, float scale, ImU32 colour) {
    ImFont* font = ImGui::GetFont();
    const float size = 11.f * scale;
    const ImVec2 measured = font->CalcTextSizeA(size, 10000.f, 0.f, text);
    ImGui::GetWindowDrawList()->AddText(font, size, ImVec2(right.x - measured.x, right.y), ImGui::GetColorU32(colour), text);
}

}
