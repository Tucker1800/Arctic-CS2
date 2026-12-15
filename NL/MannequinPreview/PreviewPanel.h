#pragma once
#include "StudioTexture.h"
#include "imgui.h"
#include <cstdio>
#include <cfloat>

namespace form {
constexpr ImU32 pink = IM_COL32(255, 20, 106, 255);
constexpr ImU32 line = IM_COL32(53, 55, 64, 255);
constexpr ImU32 pale = IM_COL32(240, 242, 248, 255);
constexpr ImU32 dim = IM_COL32(156, 161, 176, 255);
inline ImVec2 plus(ImVec2 a, float x, float y) {
    return {a.x + x, a.y + y};
}
struct Label {
    char text[36];
    float x, y; // normalized position, independent of the camera
    float size = 16;
    bool visible = true;
    float rgb[3] = {1, .078f, .415f};
    ImU32 color() const { return ImGui::ColorConvertFloat4ToU32({rgb[0], rgb[1], rgb[2], 1}); }
};
struct State {
    View view;
    Motion motion = Breathe;
    float time = 0;
    bool spinning = false;
    Label labels[3] = {{"Visor", .764f, .21f}, {"Shell", .205f, .375f}, {"Joint", .78f, .73f}};
    int selected = 0;
    int drag = -2; // -2 none, -1 camera, 0..2 label
    ImVec2 grab{};
};
struct Box {
    ImVec2 lo, hi, center, size;
    bool contains(ImVec2 p) const { return p.x >= lo.x && p.x <= hi.x && p.y >= lo.y && p.y <= hi.y; }
};
class PreviewPanel {
    StudioTexture studio;
    Box boxes[3]{};
    ImFont *bold = nullptr;
    ImVec2 origin{}, area{};
    static float bound(float v, float lo, float hi) { return std::clamp(v, lo, std::max(lo, hi)); }
    static const char *caption(const Label &l) { return l.text[0] ? l.text : "Label"; }
    void measure() {
        for (int i = 0; i < 3; i++) {
            Label &l = state.labels[i];
            ImVec2 sz = bold->CalcTextSizeA(l.size, FLT_MAX, 0, caption(l));
            float w = std::min(sz.x + 31, area.x - 12), h = sz.y + 16;
            float x = std::round(bound(l.x * area.x, w * .5f + 6, area.x - w * .5f - 6));
            float y = std::round(bound(l.y * area.y, h * .5f + 6, area.y - h * .5f - 6));
            auto center = plus(origin, x, y);
            boxes[i] = {plus(center, -w * .5f, -h * .5f), plus(center, w * .5f, h * .5f), center, sz};
        }
    }
    int hit(ImVec2 p) const {
        int k = state.selected;
        if (state.labels[k].visible && boxes[k].contains(p))
            return k;
        for (int i = 2; i >= 0; i--)
            if (state.labels[i].visible && boxes[i].contains(p))
                return i;
        return -1;
    }
    void edit() {
        Label &l = state.labels[state.selected];
        ImGui::PushID(state.selected);
        ImGui::SetNextItemWidth(-1);
        ImGui::InputTextWithHint("##caption", "Label", l.text, sizeof(l.text));
        ImGui::SetNextItemWidth(-1);
        ImGui::SliderFloat("##size", &l.size, 12, 28, "Text size   %.0f px",
                           ImGuiSliderFlags_AlwaysClamp);
        ImGui::ColorEdit3("Accent", l.rgb, ImGuiColorEditFlags_NoInputs);
        ImGui::SameLine();
        if (ImGui::Button("Restore"))
            l = State{}.labels[state.selected];
        ImGui::PopID();
    }
    int interact() {
        auto &io = ImGui::GetIO();
        bool over = ImGui::IsItemHovered();
        int hot = over ? hit(io.MousePos) : -2;
        if (over) {
            ImGui::SetItemKeyOwner(ImGuiKey_MouseWheelY);
            if (ImGui::IsMouseClicked(0)) {
                state.drag = hot;
                if (hot >= 0) {
                    state.selected = hot;
                    state.grab = {io.MousePos.x - boxes[hot].center.x,
                                  io.MousePos.y - boxes[hot].center.y};
                } else
                    state.spinning = false;
            }
            if (ImGui::IsMouseClicked(1) && hot >= 0) {
                state.selected = hot;
                ImGui::OpenPopup("Label options");
            }
            if (io.MouseWheel != 0) {
                if (hot >= 0) {
                    Label &l = state.labels[hot];
                    state.selected = hot;
                    l.size = bound(l.size + io.MouseWheel, 12, 28);
                } else
                    state.view.zoom = bound(state.view.zoom + .065f * io.MouseWheel, .62f, 1.8f);
            }
            if (hot >= 0)
                ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        }
        if (!ImGui::IsMouseDown(0))
            state.drag = -2;
        if (state.drag != -2 && ImGui::IsItemActive() && ImGui::IsMouseDragging(0, 1)) {
            if (state.drag >= 0) {
                Label &l = state.labels[state.drag];
                auto &b = boxes[state.drag];
                float w = (b.hi.x - b.lo.x) * .5f + 6, h = (b.hi.y - b.lo.y) * .5f + 6;
                l.x = bound(io.MousePos.x - origin.x - state.grab.x, w, area.x - w) / area.x;
                l.y = bound(io.MousePos.y - origin.y - state.grab.y, h, area.y - h) / area.y;
            } else {
                state.view.yaw = std::remainder(state.view.yaw + .012f * io.MouseDelta.x, 2 * pi);
                state.view.pitch = bound(state.view.pitch + .006f * io.MouseDelta.y, -.50f, .50f);
            }
            ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeAll);
        }
        return hot;
    }
    void tag(ImDrawList *dl, int i, int hot) {
        auto &l = state.labels[i];
        if (!l.visible)
            return;
        auto &b = boxes[i];
        auto p = studio.pins[i];
        auto pin = plus(origin, p.x * area.x, p.y * area.y);
        bool active = state.selected == i || hot == i;
        auto c = l.color();
        ImVec2 edge = {std::clamp(pin.x, b.lo.x, b.hi.x), std::clamp(pin.y, b.lo.y, b.hi.y)};
        dl->AddLine(pin, edge, IM_COL32(8, 9, 14, 160), 3);
        dl->AddLine(pin, edge, active ? c : IM_COL32(160, 167, 181, 205), 1.3f);
        dl->AddCircleFilled(pin, 5.6f, IM_COL32(19, 20, 27, 245));
        dl->AddCircleFilled(pin, 3.2f, c);
        dl->AddRectFilled(plus(b.lo, 0, 3), plus(b.hi, 0, 3), IM_COL32(0, 0, 0, 55), 8);
        dl->AddRectFilled(b.lo, b.hi, IM_COL32(26, 28, 36, 251), 8);
        dl->AddRect(b.lo, b.hi, active ? c : IM_COL32(70, 73, 84, 255), 8);
        dl->AddRectFilled(plus(b.lo, 10, 9), {b.lo.x + 13, b.hi.y - 9}, c, 2);
        dl->PushClipRect(b.lo, b.hi, true);
        dl->AddText(bold, l.size, {b.lo.x + 19, b.center.y - b.size.y / 2}, pale, caption(l));
        dl->PopClipRect();
    }
    void drawScene(ID3D11Device *device, ID3D11DeviceContext *ctx) {
        origin = ImGui::GetCursorScreenPos();
        ImGui::InvisibleButton("##stage", area);
        measure();
        int hot = interact();
        measure();
        auto &view = state.view;
        float dt = std::min(.06f, ImGui::GetIO().DeltaTime);
        state.time += dt;
        if (state.spinning)
            view.yaw = std::remainder(view.yaw + .6f * dt, 2 * pi);
        auto srv = studio.render(device, ctx, UINT(area.x), UINT(area.y), view, state.motion, state.time);
        ImDrawList *dl = ImGui::GetWindowDrawList();
        ImVec2 end = plus(origin, area.x, area.y);
        dl->AddRectFilled(origin, end, IM_COL32(21, 22, 29, 255), 14);
        dl->PushClipRect(origin, end, true);
        float mid = area.x * .5f;
        for (int i = -int(mid / 28); i <= int(mid / 28); i++)
            for (float j = 26; j < area.y - 10; j += 28)
                dl->AddCircleFilled(plus(origin, mid + i * 28.f, j), 1, IM_COL32(53, 55, 65, 152), 6);
        V floor = view.clip({0, 0, 0}, area.x / area.y);
        ImVec2 foot = plus(origin, mid, area.y * (.5f - .5f * floor.y));
        float r = .208f * area.y * view.zoom;
        dl->AddEllipseFilled(foot, {r, r * .158f}, IM_COL32(28, 30, 40, 255));
        dl->AddEllipse(foot, {r, r * .158f}, IM_COL32(61, 63, 76, 255));
        dl->AddEllipse(foot, {r * .87f, r * .137f}, IM_COL32(47, 49, 59, 255));
        for (int i = 1; i <= 9; i++) {
            float a = 1 - i * .062f;
            dl->AddEllipseFilled(foot, {a * r * .66f, a * r * .094f}, IM_COL32(0, 0, 0, 43));
        }
        dl->AddImage((ImTextureID)(uintptr_t)srv, origin, end);
        for (int i = 0; i < 3; i++)
            if (i != state.selected)
                tag(dl, i, hot);
        tag(dl, state.selected, hot);
        dl->PopClipRect();
        dl->AddRect(origin, end, line, 14);
        ImGui::SetNextWindowSize({266, 0}, ImGuiCond_Always);
        if (ImGui::BeginPopup("Label options")) {
            ImGui::TextUnformatted("Label options");
            ImGui::Separator();
            edit();
            ImGui::EndPopup();
        }
    }
    void heading(const char *title) {
        ImGui::PushFont(bold, 17);
        ImGui::TextUnformatted(title);
        ImGui::PopFont();
    }
    void inspector() {
        heading("Motion");
        const char *items[] = {"Still", "Breathe", "Stride"};
        float w = (ImGui::GetContentRegionAvail().x - 2 * ImGui::GetStyle().ItemSpacing.x) / 3;
        for (int i = 0; i < 3; i++) {
            if (i)
                ImGui::SameLine();
            bool sel = i == state.motion;
            if (sel)
                ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32(193, 16, 83, 255));
            if (ImGui::Button(items[i], {w, 32}))
                state.motion = Motion(i);
            if (sel)
                ImGui::PopStyleColor();
        }
        ImGui::Checkbox("Auto rotate", &state.spinning);
        ImGui::SetNextItemWidth(-1);
        ImGui::SliderFloat("##zoom", &state.view.zoom, .62f, 1.80f, "Zoom   %.2fx",
                           ImGuiSliderFlags_AlwaysClamp);
        if (ImGui::Button("Front view", {-1, 0})) {
            state.view = View{};
            state.view.yaw = 0;
            state.spinning = false;
        }
        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();
        heading("Labels");
        for (int i = 0; i < 3; i++) {
            ImGui::PushID(i);
            auto &l = state.labels[i];
            ImGui::Checkbox("##visible", &l.visible);
            ImGui::SameLine();
            if (ImGui::Selectable(caption(l), state.selected == i, 0, {0, 25}))
                state.selected = i;
            ImGui::PopID();
        }
        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();
        heading("Selected label");
        edit();
        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();
        ImGui::TextDisabled("Drag a label to reposition it.");
        ImGui::TextDisabled("Right-click to edit. Scroll to resize.");
    }

  public:
    State state;
    ImVec2 labelCenter(int index) const { return boxes[index].center; }
    // The viewport alone takes its bounds from the caller, without creating a window.
    // Keep the panel alive across frames and use one instance per displayed image.
    void viewport(ID3D11Device *device, ID3D11DeviceContext *ctx, ImVec2 bounds,
                  ImFont *semibold = nullptr) {
        if (bounds.x < 64 || bounds.y < 64)
            return;
        area = {std::floor(bounds.x), std::floor(bounds.y)};
        bold = semibold ? semibold : ImGui::GetFont();
        ImGui::PushID(this);
        drawScene(device, ctx);
        ImGui::PopID();
    }
    void draw(ID3D11Device *device, ID3D11DeviceContext *ctx, ImFont *semibold) {
        bold = semibold ? semibold : ImGui::GetFont();
        auto size = ImGui::GetIO().DisplaySize;
        ImGui::SetNextWindowPos({0, 0});
        ImGui::SetNextWindowSize(size);
        ImGui::Begin("Form studio", nullptr,
                     ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                         ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoScrollWithMouse);
        auto d = ImGui::GetWindowDrawList();
        auto pos = ImGui::GetCursorScreenPos();
        for (int i = 0; i < 3; i++)
            d->AddLine(plus(pos, 2 + i * 7.f, 24), plus(pos, 10 + i * 7.f, 6), pink, 4);
        ImGui::SetCursorPos({pos.x + 39, pos.y + 1});
        ImGui::PushFont(bold, 21);
        ImGui::TextUnformatted("Mannequin preview");
        ImGui::PopFont();
        ImGui::SameLine(size.x - 120);
        if (ImGui::Button("Reset all", {98, 32}))
            state = State{};
        ImGui::SetCursorPos({22, 72});
        viewport(device, ctx, {std::max(160.f, size.x - 363), std::max(200.f, size.y - 137)}, bold);
        ImGui::SetCursorPos({22, size.y - 49});
        ImGui::TextDisabled("Drag the scene to rotate    /    Scroll to zoom");
        ImGui::SetCursorPos({size.x - 324, 72});
        ImGui::PushStyleColor(ImGuiCol_ChildBg, IM_COL32(25, 26, 33, 255));
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(8, size.y < 735 ? 5.f : 9.f));
        if (ImGui::BeginChild("Controls", {302, std::max(160.f, size.y - 94)}, ImGuiChildFlags_Borders))
            inspector();
        ImGui::EndChild();
        ImGui::PopStyleVar();
        ImGui::PopStyleColor();
        ImGui::End();
    }
};
} // namespace form
