#pragma once
#include "imgui.h"
#include "src/menu/HudPlacement.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <deque>

namespace velocity_hud {
class History {
public:
    struct Sample { double time; float speed; };
    std::deque<Sample> samples;
    void Clear() { samples.clear(); }
    bool Add(double time, float x, float y) {
        if (!std::isfinite(time) || !std::isfinite(x) || !std::isfinite(y)) {
            Clear();
            return false;
        }
        const float speed = std::hypot(x, y);
        if (!std::isfinite(speed) || speed > 10000.f) {
            Clear();
            return false;
        }
        if (!samples.empty() && (time < samples.back().time || time - samples.back().time > .5))
            Clear();
        while (!samples.empty() && time - samples.front().time > 4.0) samples.pop_front();
        if (samples.empty() || time - samples.back().time >= 1.0 / 30.0) {
            samples.push_back({time, speed});
            while (samples.size() > 121) samples.pop_front();
        }
        return true;
    }

    // Coordinates are fractions of the available screen area after the shared
    // watermark inset: (1, 0) is top-right, and (0, 0) is top-left.
    // Dragging is enabled only while the main menu is open.
    bool Draw(bool counter, bool graph, ImU32 accent, ImU32 background,
              ImU32 border, ImU32 text, float& positionX, float& positionY,
              bool editable = false) const {
        if ((!counter && !graph) || (samples.empty() && !editable)) return false;
        const auto* viewport = ImGui::GetMainViewport();
        const ImVec2 size = viewport->Size;
        const float scale = std::min({1.f, size.x / 300.f, size.y / 180.f});
        if (scale <= 0.f) return false;
        const float width = 240.f * scale;
        const float height = (graph ? 108.f : 48.f) * scale;
        ImVec2 at;
        const bool moved = hud_placement::Place("##ArcticSpeedHudDrag", width, height, positionX, positionY,
            editable, positionX == 1.f && positionY == 0.f, at);
        const ImVec2 end(at.x + width, at.y + height);
        auto* draw = ImGui::GetForegroundDrawList();
        draw->AddRectFilled(at, end, background, 8.f * scale);
        draw->AddRect(at, end, border, 8.f * scale);
        char label[48];
        if (samples.empty())
            std::snprintf(label, sizeof(label), "Speed history");
        else if (counter)
            std::snprintf(label, sizeof(label), "Speed   %.0f u/s", samples.back().speed);
        else
            std::snprintf(label, sizeof(label), "Speed history");
        draw->AddText(ImGui::GetFont(), 13.f * scale,
                      {at.x + 12.f * scale, at.y + 12.f * scale}, text, label);
        if (!graph) return moved;
        const ImVec2 first(at.x + 12.f * scale, at.y + 40.f * scale);
        const ImVec2 last(end.x - 12.f * scale, end.y - 12.f * scale);
        float ceiling = 300.f;
        for (const auto& sample : samples) ceiling = std::max(ceiling, sample.speed);
        ceiling *= 1.1f;
        draw->PushClipRect(first, last, true);
        for (int i = 0; i < 3; ++i) {
            const float y = first.y + (last.y - first.y) * i * .5f;
            draw->AddLine({first.x, y}, {last.x, y}, border);
        }
        if (!samples.empty()) {
            const double now = samples.back().time;
            ImVec2 previous{};
            bool started = false;
            for (const auto& sample : samples) {
                const float age = static_cast<float>((now - sample.time) / 4.0);
                const ImVec2 point(last.x - age * (last.x - first.x),
                                   last.y - sample.speed / ceiling * (last.y - first.y));
                if (started) draw->AddLine(previous, point, accent, 1.5f * scale);
                previous = point;
                started = true;
            }
        }
        draw->PopClipRect();
        return moved;
    }
};
}
