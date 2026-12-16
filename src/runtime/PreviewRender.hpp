#pragma once
// Preview render target.
//
// The scene loop is not re-runnable: calling it twice walks already-consumed
// scene state and faults. So the loop is called once with this target bound,
// and the frame is copied back to the backbuffer afterwards, which leaves the
// game's own view untouched. The target therefore matches the backbuffer in
// size and format. A scoped guard restores device state on every exit path.
#include <d3d11.h>
#include <dxgi.h>
#include <mutex>
#include <wrl/client.h>
#include <imgui.h>
extern "C" void WINAPI ArcticDiagStr(const char* text);

namespace preview_render {
namespace detail {
inline Microsoft::WRL::ComPtr<ID3D11Texture2D> texture;
inline Microsoft::WRL::ComPtr<ID3D11RenderTargetView> target;
inline Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> view;
// Kept one frame: the draw list still references the SRV from the frame that
// was just submitted when a resize replaces it.
inline Microsoft::WRL::ComPtr<ID3D11Texture2D> retiredTexture;
inline Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> retiredView;
inline ID3D11Device* dev = nullptr;
inline ID3D11DeviceContext* ctx = nullptr;
inline IDXGISwapChain* chain = nullptr;
inline ULONGLONG activeUntil = 0;
inline ULONGLONG passStart = 0;
inline ULONGLONG lastPassTick = 0;
inline ULONGLONG passTick = 0;
inline ULONGLONG copiedTick = 0;
inline bool inPass = false;
inline UINT width = 0, height = 0;
inline DXGI_FORMAT format = DXGI_FORMAT_B8G8R8A8_UNORM;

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
// The loop runs on more than one worker thread; the pass is exclusive.
inline std::mutex passMutex;
// Test switches. kPass=false disables the pass entirely; kCopy=false keeps the
// frame in the target instead of handing it back to the backbuffer.
inline bool kPass = false;
inline bool kCopy = false;
} // namespace detail

inline void SetActive(bool on) { detail::activeUntil = on ? GetTickCount64() + 1500u : 0u; }
inline bool Active() { return GetTickCount64() < detail::activeUntil; }
inline bool InPass() { return detail::inPass; }
inline bool Enabled() { return detail::kPass; }
inline bool Ready() {
    return detail::view && detail::target && detail::lastPassTick &&
        GetTickCount64() - detail::lastPassTick < 1000u;
}
inline ImTextureID Texture() { return reinterpret_cast<ImTextureID>(detail::view.Get()); }
inline float Aspect() {
    return detail::height ? float(detail::width) / float(detail::height) : 0.5f;
}

inline void Release() {
    detail::texture.Reset(); detail::target.Reset(); detail::view.Reset();
    detail::retiredTexture.Reset(); detail::retiredView.Reset();
    detail::inPass = false; detail::passStart = 0; detail::lastPassTick = 0;
    detail::dev = nullptr; detail::ctx = nullptr; detail::chain = nullptr;
    detail::width = detail::height = 0;
}

inline bool Ensure(ID3D11Device* device) {
    if (!device) return false;
    detail::dev = device;

    UINT w = detail::width, h = detail::height;
    DXGI_FORMAT fmt = detail::format;
    if (detail::chain) {
        Microsoft::WRL::ComPtr<ID3D11Texture2D> back;
        if (SUCCEEDED(detail::chain->GetBuffer(0, IID_PPV_ARGS(back.GetAddressOf()))) && back) {
            D3D11_TEXTURE2D_DESC bd{};
            back->GetDesc(&bd);
            w = bd.Width; h = bd.Height; fmt = bd.Format;
        }
    }
    if (detail::texture && detail::target && detail::view && w == detail::width && h == detail::height)
        return true;
    if (detail::inPass || w < 8 || h < 8) return detail::target != nullptr;

    detail::retiredTexture = detail::texture;
    detail::retiredView = detail::view;
    detail::texture.Reset(); detail::target.Reset(); detail::view.Reset();

    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = w;
    desc.Height = h;
    desc.MipLevels = 1;
    desc.ArraySize = 1;
    desc.Format = fmt;
    desc.SampleDesc.Count = 1;
    desc.Usage = D3D11_USAGE_DEFAULT;
    desc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
    if (FAILED(device->CreateTexture2D(&desc, nullptr, detail::texture.GetAddressOf()))) return false;
    if (FAILED(device->CreateRenderTargetView(detail::texture.Get(), nullptr, detail::target.GetAddressOf()))) return false;
    if (FAILED(device->CreateShaderResourceView(detail::texture.Get(), nullptr, detail::view.GetAddressOf()))) return false;
    detail::width = w; detail::height = h; detail::format = fmt;
    detail::lastPassTick = 0;
    return true;
}

inline void Render(ID3D11Device* device, ID3D11DeviceContext* context, IDXGISwapChain* swapChain) {
    if (!Active() || !device || !context) return;
    detail::ctx = context;
    detail::chain = swapChain;
    detail::retiredTexture.Reset();
    detail::retiredView.Reset();
    { static unsigned r=0; if((++r%120)==0){ char tb[48]; wsprintfA(tb,"render thread %u",GetCurrentThreadId()); ArcticDiagStr(tb); } }
    Ensure(device);
    // The frame is finished here, so the copy cannot race a worker thread.
    if (detail::kCopy && detail::passTick && detail::passTick != detail::copiedTick &&
        detail::texture && swapChain) {
        detail::copiedTick = detail::passTick;
        Microsoft::WRL::ComPtr<ID3D11Texture2D> back;
        if (SUCCEEDED(swapChain->GetBuffer(0, IID_PPV_ARGS(back.GetAddressOf()))) && back) {
            D3D11_TEXTURE2D_DESC bd{};
            back->GetDesc(&bd);
            if (bd.Width == detail::width && bd.Height == detail::height && bd.Format == detail::format) {
                context->OMSetRenderTargets(0, nullptr, nullptr);
                context->CopyResource(back.Get(), detail::texture.Get());
            }
        }
    }
}

inline bool BeginPass() {
    if (!detail::kPass) return false;
    // Only one thread may own the pass: save/restore is not re-entrant.
    if (!detail::passMutex.try_lock()) return false;
    if (detail::inPass) {
        if (GetTickCount64() - detail::passStart < 500) return false;
        detail::saved.Restore(detail::ctx);
        detail::inPass = false;
    }
    if (!detail::dev || !detail::ctx || !detail::target) { detail::passMutex.unlock(); return false; }
    detail::saved.Save(detail::ctx);
    ID3D11RenderTargetView* out = detail::target.Get();
    detail::ctx->OMSetRenderTargets(1, &out, detail::saved.dsv);
    const float clear[4] = {0.08f, 0.09f, 0.11f, 1.f};
    detail::ctx->ClearRenderTargetView(out, clear);
    detail::inPass = true;
    detail::passStart = GetTickCount64();
    return true;
}

inline void EndPass() {
    if (!detail::inPass || !detail::ctx) return;
    detail::inPass = false;
    detail::passStart = 0;
    detail::lastPassTick = GetTickCount64();
    detail::passTick = detail::lastPassTick;
    detail::saved.Restore(detail::ctx);
    detail::passMutex.unlock();
}

struct Pass {
    bool ok;
    explicit Pass(bool want = true) : ok(want && BeginPass()) {}
    ~Pass() { if (ok) EndPass(); }
    explicit operator bool() const { return ok; }
};
} // namespace preview_render
