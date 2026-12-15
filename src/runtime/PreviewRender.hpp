#pragma once
// Preview render target.
//
// A private offscreen target for the model preview. The panel samples it; the
// preview pass draws a single pawn into it with its own camera, so the image does
// not depend on anything being on screen. Step one is a flat clear, which proves
// the target reaches the panel before any scene work exists.
#include <d3d11.h>
#include <wrl/client.h>
#include <imgui.h>

namespace preview_render {
namespace detail {
inline Microsoft::WRL::ComPtr<ID3D11Texture2D> texture;
inline Microsoft::WRL::ComPtr<ID3D11RenderTargetView> target;
inline Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> view;
inline ULONGLONG activeUntil = 0;
inline bool passRan = false;
inline ID3D11Device* dev = nullptr;
inline ID3D11DeviceContext* ctx = nullptr;
inline ID3D11RenderTargetView* savedTargets[D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT]{};
inline ID3D11DepthStencilView* savedDepth = nullptr;
inline D3D11_VIEWPORT savedViewport{};
inline UINT savedViewportCount = 1;
constexpr UINT kWidth = 384, kHeight = 640;
} // namespace detail

inline void SetActive(bool on) { detail::activeUntil = on ? GetTickCount64() + 1500u : 0u; }
inline bool Active() { return GetTickCount64() < detail::activeUntil; }
inline bool Ready() { return detail::view && detail::target; }
inline ImTextureID Texture() { return reinterpret_cast<ImTextureID>(detail::view.Get()); }
inline float Aspect() { return float(detail::kWidth) / float(detail::kHeight); }
inline ID3D11ShaderResourceView* Srv() { return detail::view.Get(); }

inline bool Ensure(ID3D11Device* device) {
    if (detail::texture && detail::target && detail::view)
        return true;
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = detail::kWidth;
    desc.Height = detail::kHeight;
    desc.MipLevels = 1;
    desc.ArraySize = 1;
    desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.Usage = D3D11_USAGE_DEFAULT;
    desc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
    if (FAILED(device->CreateTexture2D(&desc, nullptr, detail::texture.GetAddressOf())))
        return false;
    if (FAILED(device->CreateRenderTargetView(detail::texture.Get(), nullptr, detail::target.GetAddressOf())))
        return false;
    return SUCCEEDED(device->CreateShaderResourceView(detail::texture.Get(), nullptr, detail::view.GetAddressOf()));
}

// Called on the render thread before the overlay is drawn.
inline void Render(ID3D11Device* device, ID3D11DeviceContext* context) {
    if (!Active() || !device || !context)
        return;
    if (!Ensure(device))
        return;
    detail::dev = device;
    detail::ctx = context;
    if (detail::passRan) { detail::passRan = false; return; }
    const float clear[4] = {0.08f, 0.09f, 0.11f, 1.f};
    context->ClearRenderTargetView(detail::target.Get(), clear);
}
// Bind the target for a preview pass. Returns false if there is nothing to draw
// into, so the caller can skip the second traversal entirely.
inline bool BeginPass() {
    if (!detail::dev || !detail::ctx || !detail::target)
        return false;
    detail::ctx->OMGetRenderTargets(D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT, detail::savedTargets, &detail::savedDepth);
    detail::savedViewportCount = 1;
    detail::ctx->RSGetViewports(&detail::savedViewportCount, &detail::savedViewport);
    ID3D11RenderTargetView* out = detail::target.Get();
    detail::ctx->OMSetRenderTargets(1, &out, nullptr);
    const D3D11_VIEWPORT vp{0.f, 0.f, float(detail::kWidth), float(detail::kHeight), 0.f, 1.f};
    detail::ctx->RSSetViewports(1, &vp);
    const float clear[4] = {0.08f, 0.09f, 0.11f, 1.f};
    detail::ctx->ClearRenderTargetView(out, clear);
    detail::passRan = true;
    return true;
}

inline void EndPass() {
    if (!detail::ctx)
        return;
    detail::ctx->OMSetRenderTargets(D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT, detail::savedTargets, detail::savedDepth);
    if (detail::savedViewportCount)
        detail::ctx->RSSetViewports(1, &detail::savedViewport);
    for (auto*& item : detail::savedTargets)
        if (item) { item->Release(); item = nullptr; }
    if (detail::savedDepth) { detail::savedDepth->Release(); detail::savedDepth = nullptr; }
}
} // namespace preview_render