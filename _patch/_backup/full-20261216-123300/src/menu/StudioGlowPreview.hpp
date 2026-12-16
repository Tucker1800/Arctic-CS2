#pragma once

#include "imgui.h"

// <glow:auto>
namespace studio_glow_preview {
// Menu character artwork only; no runtime targets or graphics hooks.
struct Options {
    bool enabled = false;
    bool alternateSample = false;
    bool matchAccent = false;
    ImVec4 visible = {1.f, .12f, .46f, 1.f};
    ImVec4 occluded = {.82f, 0.f, .328f, 1.f};
    float intensity = .65f;
    float thickness = 3.f;
    float distance = 40.f;
};

// Reserved extension point for the menu artwork. No resources are owned.
void DrawAdditionalPreview(const Options& options, ImVec4 accent, ImVec2 min, ImVec2 max) noexcept;
}
// </glow:auto>
