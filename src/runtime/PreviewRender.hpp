#pragma once
// Preview render target.
//
// Owns a colour+depth pair and a saved-state guard, so a preview pass can be
// nested inside the game's scene loop without leaking or double-releasing device
// state. The pass clears itself on entry; nothing clears at Present, because the
// scene for frame N is drawn before Present N and a clear there would wipe it.
#include <d3d11.h>
#include <wrl/client.h>
#include <imgui.h>
extern "C" void WINAPI ArcticDiagStr(const char* text);

namespace preview_render {
namespace detail {
inline Microsoft::WRL::ComPtr<ID3D11Texture2D> texture;
inline Microsoft::WRL::ComPtr<ID3D11Texture2D> depthTexture;
inline Microsoft::WRL::ComPtr<ID3D11RenderTargetView> target;
inline Microsoft::WRL::ComPtr<ID3D11DepthStencilView> depthView;
inline Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> view;
inline ID3D11Device* dev = nullptr;
inline ID3D11DeviceContext* ctx = nullptr;
inline ULONGLONG activeUntil = 0;
inline ULONGLONG passStart = 0;
inline ULONGLONG lastPassTick = 0;
inline bool inPass = false;
inline UINT width = 384, height = 640;

struct State {
    ID3D11RenderTargetView* rtv[D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT]{};
    ID3D11DepthStencilView* dsv = nullptr;
    UINT vpCount = D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE;
    D3D11_VIEWPORT vp[D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE]{};
    Microsoft::WRL::ComPtr<ID3D11BlendState> blend;
    FLOAT blendFactor[4]{};
    UINT sampleMask = 0;
    Microsoft::WRL::ComPtr<ID3D11DepthStencilState> ds;
    UINT stencilRef = 0;
    Microsoft::WRL::ComPtr<ID3D11RasterizerState> raster;
    D3D11_PRIMITIVE_TOPOLOGY topology = D3D11_PRIMITIVE_TOPOLOGY_UNDEFINED;

    void Save(ID3D11DeviceContext* c) {
        c->OMGetRenderTargets(D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT, rtv, &dsv);
        c->RSGetViewports(&vpCount, vp);
        c->OMGetBlendState(blend.GetAddressOf(), blendFactor, &sampleMask);
        c->OMGetDepthStencilState(ds.GetAddressOf(), &stencilRef);
        c->RSGetState(raster.GetAddressOf());
        c->IAGetPrimitiveTopology(&topology);
    }
    void Restore(ID3D11DeviceContext* c) {
        c->OMSetRenderTargets(D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT, rtv, dsv);
        if (vpCount) c->RSSetViewports(vpCount, vp);
        c->OMSetBlendState(blend.Get(), blendFactor, sampleMask);
        c->OMSetDepthStencilState(ds.Get(), stencilRef);
        c->RSSetState(raster.Get());
        if (topology != D3D11_PRIMITIVE_TOPOLOGY_UNDEFINED) c->IASetPrimitiveTopology(topology);
        for (auto*& item : rtv) if (item) { item->Release(); item = nullptr; }
        if (dsv) { dsv->Release(); dsv = nullptr; }
        blend.Reset(); ds.Reset(); raster.Reset();
    }
};
inline State saved;
} // namespace detail

inline void SetActive(bool on) { detail::activeUntil = on ? GetTickCount64() + 1500u : 0u; }
inline bool Active() { return GetTickCount64() < detail::activeUntil; }
inline bool InPass() { return detail::inPass; }
inline bool Ready() { return detail::view && detail::target && detail::depthView && detail::lastPassTick && GetTickCount64() - detail::lastPassTick < 1000u; }
inline ImTextureID Texture() { return reinterpret_cast<ImTextureID>(detail::view.Get()); }
inline float Aspect() { return float(detail::width) / float(detail::height); }

// Panel calls this with the pixel size of its card, before drawing. Clamped so a
// maximised window cannot allocate an absurd target.
inline void SetSize(float w, float h) {
    const UINT nw = UINT(w < 8.f ? 8.f : (w > 1024.f ? 1024.f : w));
    const UINT nh = UINT(h < 8.f ? 8.f : (h > 1024.f ? 1024.f : h));
    if (nw == detail::width && nh == detail::height) return;
    detail::width = nw; detail::height = nh;
    detail::lastPassTick = 0;
    detail::texture.Reset(); detail::target.Reset(); detail::view.Reset();
    detail::depthTexture.Reset(); detail::depthView.Reset();
}

inline void Release() {
    detail::texture.Reset(); detail::target.Reset(); detail::view.Reset();
    detail::depthTexture.Reset(); detail::depthView.Reset();
    detail::inPass = false; detail::passStart = 0; detail::lastPassTick = 0; detail::dev = nullptr; detail::ctx = nullptr;
}

inline bool Ensure(ID3D11Device* device) {
    if (!device) return false;
    detail::dev = device;
    if (detail::texture && detail::target && detail::view && detail::depthView) return true;

    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = detail::width;
    desc.Height = detail::height;
    desc.MipLevels = 1;
    desc.ArraySize = 1;
    desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.Usage = D3D11_USAGE_DEFAULT;
    desc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
    if (FAILED(device->CreateTexture2D(&desc, nullptr, detail::texture.GetAddressOf()))) return false;
    if (FAILED(device->CreateRenderTargetView(detail::texture.Get(), nullptr, detail::target.GetAddressOf()))) return false;
    if (FAILED(device->CreateShaderResourceView(detail::texture.Get(), nullptr, detail::view.GetAddressOf()))) return false;

    D3D11_TEXTURE2D_DESC dd{};
    dd.Width = detail::width;
    dd.Height = detail::height;
    dd.MipLevels = 1;
    dd.ArraySize = 1;
    dd.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
    dd.SampleDesc.Count = 1;
    dd.Usage = D3D11_USAGE_DEFAULT;
    dd.BindFlags = D3D11_BIND_DEPTH_STENCIL;
    if (FAILED(device->CreateTexture2D(&dd, nullptr, detail::depthTexture.GetAddressOf()))) return false;
    return SUCCEEDED(device->CreateDepthStencilView(detail::depthTexture.Get(), nullptr, detail::depthView.GetAddressOf()));
}

// Called from Present before the ImGui draw data is submitted. Creates targets
// only; clearing belongs to the pass.
inline void Render(ID3D11Device* device, ID3D11DeviceContext* context) {
    if (!Active() || !device || !context) return;
    detail::ctx = context;
    { static unsigned r=0; if((++r%120)==0){ char tb[48]; wsprintfA(tb,"render thread %u",GetCurrentThreadId()); ArcticDiagStr(tb); } }
    Ensure(device);
}

inline bool BeginPass() {
    if (detail::inPass && GetTickCount64() - detail::passStart < 500) return false;
    if (!detail::dev || !detail::ctx || !detail::target) return false;
    if (!Ensure(detail::dev)) return false;

    detail::saved.Save(detail::ctx);
    ID3D11RenderTargetView* out = detail::target.Get();
    detail::ctx->OMSetRenderTargets(1, &out, detail::depthView.Get());
    const D3D11_VIEWPORT vp{0.f, 0.f, float(detail::width), float(detail::height), 0.f, 1.f};
    detail::ctx->RSSetViewports(1, &vp);
    const float clear[4] = {0.08f, 0.09f, 0.11f, 1.f};
    detail::ctx->ClearRenderTargetView(out, clear);
    detail::ctx->ClearDepthStencilView(detail::depthView.Get(), D3D11_CLEAR_DEPTH | D3D11_CLEAR_STENCIL, 1.f, 0);
    detail::inPass = true;
    detail::passStart = GetTickCount64();
    return true;
}

inline void EndPass() {
    if (!detail::inPass || !detail::ctx) return;
    detail::saved.Restore(detail::ctx);
    detail::lastPassTick = GetTickCount64();
    detail::inPass = false;
    detail::passStart = 0;
}

// Scoped pass. Nothing can return out of the loop without closing it.
struct Pass {
    bool ok;
    explicit Pass(bool want = true) : ok(want && BeginPass()) {}
    ~Pass() { if (ok) EndPass(); }
    explicit operator bool() const { return ok; }
};
} // namespace preview_render
