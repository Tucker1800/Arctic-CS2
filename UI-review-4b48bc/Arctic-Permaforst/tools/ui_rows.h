#pragma once
#include "ui_metrics.h"
#include "../src/ui/MenuTheme.hpp"
#include <cstdio>
#include <cstdarg>
#include <cmath>
#include <algorithm>

namespace ui {

inline ImU32 LerpCol(ImU32 a, ImU32 b, float t) {
    ImVec4 x = ImGui::ColorConvertU32ToFloat4(a), y = ImGui::ColorConvertU32ToFloat4(b);
    return ImGui::ColorConvertFloat4ToU32({ x.x+(y.x-x.x)*t, x.y+(y.y-x.y)*t,
                                            x.z+(y.z-x.z)*t, x.w+(y.w-x.w)*t });
}

inline void Gap(float h) { ImGui::Dummy(ImVec2(0.f, std::max(0.f, h - ROW_GAP))); }

struct Row {
    explicit Row(const char* label) {
        ImGui::TableNextRow(0, ROW_H);
        ImGui::TableSetColumnIndex(0);
        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(COL_LABEL), "%s", label);
    }
    Row& Value(const char* fmt, ...) {
        char buf[64];
        va_list a; va_start(a, fmt); vsnprintf(buf, sizeof buf, fmt, a); va_end(a);
        ImGui::TableSetColumnIndex(1);
        float w = ImGui::CalcTextSize(buf).x;
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + VALUE_W - w - 8.f);
        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(COL_VALUE), "%s", buf);
        return *this;
    }
    void FillCell() { ImGui::TableSetColumnIndex(2); }
    void RightCell(float w) {
        ImGui::TableSetColumnIndex(2);
        ImGui::SetCursorPosX(ImGui::GetCursorPosX()
                             + ImGui::GetContentRegionAvail().x - w);
        ImGui::SetCursorPosY(ImGui::GetCursorPosY()
                             + (ROW_H - ImGui::GetFrameHeight()) * 0.5f);
    }
    void RightCellX(float w) {
        ImGui::TableSetColumnIndex(2);
        ImGui::SetCursorPosX(ImGui::GetCursorPosX()
                             + ImGui::GetContentRegionAvail().x - w);
    }
};

inline bool BeginRows(const char* id) {
    if (!ImGui::BeginTable(id, 3, ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_NoPadOuterX))
        return false;
    ImGui::TableSetupColumn("##l", ImGuiTableColumnFlags_WidthStretch);
    ImGui::TableSetupColumn("##v", ImGuiTableColumnFlags_WidthFixed, VALUE_W);
    ImGui::TableSetupColumn("##c", ImGuiTableColumnFlags_WidthFixed, CTRL_W);
    return true;
}
inline void EndRows() { ImGui::EndTable(); }

inline bool SliderFloat(const char* label, float* v, float lo, float hi, const char* fmt = "%.2f") {
    Row r(label);
    char buf[64]; snprintf(buf, sizeof buf, fmt, *v);
    r.Value("%s", buf);
    r.FillCell();

    ImGui::PushID(label);
    ImVec2 p = ImGui::GetCursorScreenPos();
    float w = ImGui::GetContentRegionAvail().x;
    ImGui::InvisibleButton("##hit", ImVec2(w, ROW_H));
    bool changed = false;
    if (ImGui::IsItemActive()) {
        float t = std::clamp((ImGui::GetIO().MousePos.x - p.x) / w, 0.f, 1.f);
        float nv = lo + t * (hi - lo);
        if (nv != *v) { *v = nv; changed = true; }
    }
    float t = std::clamp((*v - lo) / (hi - lo), 0.f, 1.f);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    float cy = p.y + ROW_H * 0.5f, half = TRACK_H * 0.5f;
    dl->AddRectFilled({ p.x, cy - half }, { p.x + w, cy + half }, COL_TRACK, half);
    dl->AddRectFilled({ p.x, cy - half }, { p.x + w * t, cy + half }, ImGui::GetColorU32(arctic_theme::Accent()), half);
    dl->AddCircleFilled({ p.x + w * t, cy }, THUMB_D * 0.5f, COL_KNOB);
    ImGui::PopID();
    return changed;
}

inline bool SliderInt(const char* label, int* v, int lo, int hi, const char* fmt = "%d") {
    float f = (float)*v;
    bool ch = SliderFloat(label, &f, (float)lo, (float)hi, fmt);
    int n = (int)std::lround(f);
    if (n != *v) { *v = n; return true; }
    return ch;
}

inline bool Toggle(const char* label, bool* v) {
    Row r(label);
    r.RightCell(TOGGLE_W);
    ImGui::PushID(label);
    ImVec2 p = ImGui::GetCursorScreenPos();
    ImGui::InvisibleButton("##t", ImVec2(TOGGLE_W, TOGGLE_H));
    if (ImGui::IsItemClicked()) *v = !*v;
    float* a = ImGui::GetStateStorage()->GetFloatRef(ImGui::GetID("##anim"), *v ? 1.f : 0.f);
    *a += ((*v ? 1.f : 0.f) - *a) * std::min(1.f, ImGui::GetIO().DeltaTime * 18.f);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    float rad = TOGGLE_H * 0.5f;
    dl->AddRectFilled(p, { p.x + TOGGLE_W, p.y + TOGGLE_H },
                      LerpCol(COL_TRACK, ImGui::GetColorU32(arctic_theme::Accent()), *a), rad);
    float kx = p.x + 2.f + TOGGLE_KNOB * 0.5f + *a * (TOGGLE_W - TOGGLE_KNOB - 4.f);
    dl->AddCircleFilled({ kx, p.y + rad }, TOGGLE_KNOB * 0.5f, COL_KNOB);
    ImGui::PopID();
    return ImGui::IsItemDeactivatedAfterEdit();
}

inline bool Combo(const char* label, int* cur, const char* const* items, int n) {
    Row r(label);
    r.RightCell(CTRL_W);
    ImGui::SetNextItemWidth(CTRL_W);
    ImGui::PushID(label);
    bool ch = ImGui::Combo("##c", cur, items, n);
    ImGui::PopID();
    return ch;
}

inline bool ParseHex(const char* s, ImVec4* out) {
    unsigned r, g, b, a = 255;
#ifdef _MSC_VER
    const int channels = sscanf_s(s, "#%02x%02x%02x%02x", &r, &g, &b, &a);
#else
    const int channels = std::sscanf(s, "#%02x%02x%02x%02x", &r, &g, &b, &a);
#endif
    if (channels < 3) return false;
    *out = ImVec4(r / 255.f, g / 255.f, b / 255.f, a / 255.f);
    return true;
}

inline bool ColorRow(const char* label, ImVec4* col,
                     const ImVec4& def = ImVec4(1.f, 1.f, 1.f, 1.f),
                     ImGuiColorEditFlags flags = 0) {
    Row r(label);
    char hex[16];
    snprintf(hex, sizeof hex, "#%02X%02X%02X",
             (int)(col->x * 255.f + 0.5f), (int)(col->y * 255.f + 0.5f),
             (int)(col->z * 255.f + 0.5f));
    r.Value("%s", hex);

    const float group = DOTS_W + DOT_GAP + SWATCH_W;
    const float row_top = ImGui::GetCursorPosY();
    r.RightCellX(group);
    ImGui::PushID(label);

    ImGui::SetCursorPosY(row_top + (ROW_H - SWATCH_H) * 0.5f);
    if (ImGui::Button("...", ImVec2(DOTS_W, SWATCH_H))) ImGui::OpenPopup("##menu");

    ImGui::SameLine(0, DOT_GAP);
    ImGui::SetCursorPosY(row_top + (ROW_H - SWATCH_H) * 0.5f);
    if (ImGui::ColorButton("##sw", *col, flags | ImGuiColorEditFlags_NoTooltip,
                           ImVec2(SWATCH_W, SWATCH_H)))
        ImGui::OpenPopup("##pick");

    bool changed = false;
    if (ImGui::BeginPopup("##pick")) {
        if (ImGui::ColorPicker4("##p", &col->x,
                flags | ImGuiColorEditFlags_AlphaBar | ImGuiColorEditFlags_NoSidePreview))
            changed = true;
        ImGui::EndPopup();
    }
    if (ImGui::BeginPopup("##menu")) {
        if (ImGui::MenuItem("Copy hex")) ImGui::SetClipboardText(hex);
        static char buf[16];
        ImGui::SetNextItemWidth(96.f);
        if (ImGui::InputText("Hex", buf, sizeof buf, ImGuiInputTextFlags_EnterReturnsTrue)
            && ParseHex(buf, col))
            changed = true;
        if (ImGui::MenuItem("Reset")) { *col = def; changed = true; }
        ImGui::EndPopup();
    }
    ImGui::PopID();
    return changed;
}

inline void SectionHeader(const char* text) {
    Gap(GROUP_GAP);
    ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(COL_HEADER), "%s", text);
    Gap(12.f);
}

inline void BeginCard(const char* id, const char* title) {
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImGui::ColorConvertU32ToFloat4(COL_CARD));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(CARD_PAD, CARD_PAD));
    ImGui::BeginChild(id, ImVec2(0, 0), ImGuiChildFlags_Borders);
    ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(COL_HEADER), "%s", title);
    Gap(12.f);
}
inline void EndCard() { ImGui::EndChild(); ImGui::PopStyleVar(); ImGui::PopStyleColor(); }

} // namespace ui
