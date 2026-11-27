//#pragma once
//#include <d3d11.h>
//#include <wrl/client.h>
//#include <cstdint>
//#include <vector>
//#include "imgui.h"
//
//using Microsoft::WRL::ComPtr;
//
//// Mirrors the preview widgets 1:1.
//struct GlowStyle {
//    bool enabled = false;
//    bool matchAccent = true;
//    bool alternateSample = true;
//    ImVec4 visible = ImVec4(0.55f, 0.86f, 1.00f, 1.00f);
//    ImVec4 occluded = ImVec4(0.30f, 0.50f, 1.00f, 1.00f);
//    float intensity = 0.80f;
//    float thickness = 4.00f; // px
//};
//inline GlowStyle studioGlow;
//
//namespace glow {
//
//// One screen-space silhouette source. z01 = clip z / w of the sampled body point.
//struct Target {
//    ImVec2 min, max;
//    float z01;
//};
//
//bool init(ID3D11Device* device, IDXGISwapChain* swapchain);
//void shutdown();
//
//// Call once per frame before submitting anything.
//void new_frame();
//
//// Call from the OMSetRenderTargets hook whenever a full-size DSV gets bound.
//void on_depth_bound(ID3D11DeviceContext* ctx, ID3D11DepthStencilView* dsv);
//
//// Call from your entity loop; ignores off-screen / degenerate boxes.
//void submit(const Target& target);
//
//// Call at the top of the Present hook, before the real Present.
//void draw(ID3D11DeviceContext* ctx, IDXGISwapChain* swapchain);
//
//// Menu accent, so "Match menu colour" tracks the theme without a global include.
//void set_accent(const ImVec4& colour);
//
//// Convenience: builds a Target from a projected AABB (or any 8 corner points).
//// world_to_screen must return false when behind the camera.
//template <typename W2S> bool build_target(const float corners[8][3], W2S&& world_to_screen, Target& out);
//} // namespace glow