#pragma once
#include <d3d11.h>
#include <wrl/client.h>
#include <cstdint>
#include <cfloat>
#include <algorithm>
#include <vector>
#include "imgui.h"
#include "src/menu/StudioGlowPreview.hpp"

using Microsoft::WRL::ComPtr;

namespace glow {
namespace engine {
    bool ready();
    void setOffsets(int glow, int colour, int glowing, int type, int time, int range, int rangeMin);
    void apply(void* pawn, const ImVec4& colour, float alpha);
    void applyFromSettings(void* pawn);
    void clear(void* pawn);
    void begin();
    void commit();
    void flush();
    void stopTicker();
    void queue(void* pawn, const ImVec4& colour, float alpha);
    void tick();
}

// The menu widget's option block doubles as the runtime style, so the sliders
// drive the renderer directly instead of a parallel copy.
using GlowStyle = studio_glow_preview::Options;
inline GlowStyle studioGlow;

// One screen-space silhouette source. z01 = clip z / w of the sampled body point.
struct Target {
    ImVec2 min, max;
    float zTop = 0.f, zBottom = 0.f;
};

bool init(ID3D11Device* device, IDXGISwapChain* swapchain);
void shutdown();

// Call once per frame before submitting anything.
void new_frame();

// Call from the OMSetRenderTargets hook whenever a DSV gets bound.
void on_depth_bound(ID3D11DeviceContext* ctx, ID3D11DepthStencilView* dsv);

// Call from the entity loop; ignores off-screen / degenerate boxes.
void submit(const Target& target);

// Call with the backbuffer bound, before the ImGui draw data.
void draw(ID3D11DeviceContext* ctx, IDXGISwapChain* swapchain);

// Menu accent, so "Match menu colour" tracks the theme without a global include.
void set_accent(const ImVec4& colour);

bool ready();
bool wants_depth();

// Builds a Target from a projected AABB. world_to_screen returns false behind the camera.
template <typename W2S>
bool build_target(const float corners[8][3], W2S&& world_to_screen, Target& out) {
    float minX = FLT_MAX, minY = FLT_MAX, maxX = -FLT_MAX, maxY = -FLT_MAX, zSum = 0.f;
    int hits = 0;
    for (int i = 0; i < 8; ++i) {
        float sx, sy, sz;
        if (!world_to_screen(corners[i], sx, sy, sz)) continue;
        minX = std::min(minX, sx); minY = std::min(minY, sy);
        maxX = std::max(maxX, sx); maxY = std::max(maxY, sy);
        zSum += sz; ++hits;
    }
    if (hits < 2) return false;
    out.min = ImVec2(minX, minY);
    out.max = ImVec2(maxX, maxY);
    out.zTop = out.zBottom = zSum / static_cast<float>(hits);
    return true;
}
} // namespace glow

namespace glow { namespace engine {
int installHook();
    void diag(const char* text);
    void queueFromSettings(void* pawn, float distance);
void removeHook();
} }

