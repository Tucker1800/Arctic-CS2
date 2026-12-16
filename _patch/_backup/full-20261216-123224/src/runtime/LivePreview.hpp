#pragma once
// Live ESP preview capture.
//
// Copies the back-buffer region around the previewed player into a shader
// resource and shows it in the panel, so what is displayed is the game's own
// render with whatever materials (chams) are live. The texture is allocated once
// at a fixed size and only the used corner is copied into, because the menu draws
// with last frame's handle: recreating mid-frame would free an SRV still
// referenced by the current draw data.
#include <d3d11.h>
#include <dxgi.h>
#include <wrl/client.h>
#include <imgui.h>
#include <algorithm>

extern "C" void WINAPI ArcticDiagStr(const char* text);

namespace live_preview {
namespace detail {
inline Microsoft::WRL::ComPtr<ID3D11Texture2D> texture;
inline Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> view;
inline int rectX = 0, rectY = 0, rectW = 0, rectH = 0;
inline int usedW = 0, usedH = 0;
inline ULONGLONG activeUntil = 0;
constexpr int kTexWidth = 384, kTexHeight = 768;
} // namespace detail

inline void SetRect(float x, float y, float w, float h) {
    if (!(w >= 8.f) || !(h >= 16.f))
        return;
    detail::rectX = int(x);
    detail::rectY = int(y);
    detail::rectW = int(w);
    detail::rectH = int(h);
}
inline void SetActive(bool on) { detail::activeUntil = on ? GetTickCount64() + 2000u : 0u; }
inline bool Ready() { return detail::view && detail::usedW > 0 && detail::usedH > 0; }
inline ImTextureID Texture() { return reinterpret_cast<ImTextureID>(detail::view.Get()); }
inline int UsedW() { return detail::usedW; }
inline int UsedH() { return detail::usedH; }
inline float UsedU() { return detail::usedW > 0 ? float(detail::usedW) / detail::kTexWidth : 1.f; }
inline float UsedV() { return detail::usedH > 0 ? float(detail::usedH) / detail::kTexHeight : 1.f; }
inline float Aspect() { return detail::usedH > 0 ? float(detail::usedW) / float(detail::usedH) : 0.5f; }

inline bool Ensure(ID3D11Device* device, DXGI_FORMAT format) {
    if (detail::texture && detail::view)
        return true;
    D3D11_TEXTURE2D_DESC out{};
    out.Width = detail::kTexWidth;
    out.Height = detail::kTexHeight;
    out.MipLevels = 1;
    out.ArraySize = 1;
    out.Format = format;
    out.SampleDesc.Count = 1;
    out.Usage = D3D11_USAGE_DEFAULT;
    out.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    if (FAILED(device->CreateTexture2D(&out, nullptr, detail::texture.GetAddressOf())))
        return false;
    D3D11_SHADER_RESOURCE_VIEW_DESC srv{};
    srv.Format = format;
    srv.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
    srv.Texture2D.MipLevels = 1;
    return SUCCEEDED(device->CreateShaderResourceView(detail::texture.Get(), &srv, detail::view.GetAddressOf()));
}

inline void Capture(ID3D11Device* device, ID3D11DeviceContext* context, IDXGISwapChain* chain) {
    if (GetTickCount64() > detail::activeUntil || !device || !context || !chain) {
        static unsigned a = 0;
        if ((++a % 120) == 0) ArcticDiagStr("live: skip inactive");
        return;
    }
    if (detail::rectW <= 0 || detail::rectH <= 0) {
        static unsigned b = 0;
        if ((++b % 120) == 0) ArcticDiagStr("live: skip rect");
        return;
    }
    Microsoft::WRL::ComPtr<ID3D11Texture2D> back;
    if (FAILED(chain->GetBuffer(0, IID_PPV_ARGS(back.GetAddressOf()))) || !back) {
        ArcticDiagStr("live: getbuffer fail");
        return;
    }
    D3D11_TEXTURE2D_DESC desc{};
    back->GetDesc(&desc);
    if (!Ensure(device, desc.Format)) {
        ArcticDiagStr("live: ensure fail");
        return;
    }
    const int x = std::clamp(detail::rectX, 0, int(desc.Width) - 1);
    const int y = std::clamp(detail::rectY, 0, int(desc.Height) - 1);
    const int w = std::min({detail::rectW, int(desc.Width) - x, detail::kTexWidth});
    const int h = std::min({detail::rectH, int(desc.Height) - y, detail::kTexHeight});
    if (w < 8 || h < 16)
        return;
    const D3D11_BOX box{UINT(x), UINT(y), 0u, UINT(x + w), UINT(y + h), 1u};
    context->CopySubresourceRegion(detail::texture.Get(), 0, 0, 0, 0, back.Get(), 0, &box);
    detail::usedW = w;
    detail::usedH = h;
    static unsigned c = 0;
    if ((++c % 120) == 0) {
        char line[96];
        std::snprintf(line, sizeof line, "live: ok w=%d h=%d", w, h);
        ArcticDiagStr(line);
    }
}
} // namespace live_preview
