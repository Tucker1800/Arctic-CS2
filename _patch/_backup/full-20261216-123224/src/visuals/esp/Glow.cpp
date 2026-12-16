extern "C" void ArcticRegisterHook(void* target, void* trampoline); // shim registry
extern "C" void ArcticRegisterHook(void* target, void* trampoline); // shim registry
#include <algorithm>
#include <thread>
#include <chrono>
#include <string>
#include "Glow.h"
#include <d3dcompiler.h>
#pragma comment(lib, "d3dcompiler.lib")
#include "third_party/minhook/include/MinHook.h"
#include <cmath>
#include <atomic>
#include <thread>
#include <vector>
#include <mutex>
#include <algorithm>
#include <cstring>

namespace glow {
namespace {

constexpr UINT kMaxTargets = 128;

const char* kFullscreenVS = R"(
struct VSOut { float4 pos : SV_POSITION; float2 uv : TEXCOORD0; };
VSOut main(uint id : SV_VertexID) {
    VSOut o;
    o.uv  = float2((id << 1) & 2, id & 2);
    o.pos = float4(o.uv * float2(2, -2) + float2(-1, 1), 0, 1);
    return o;
})";

const char* kMaskVS = R"(
cbuffer Frame : register(b0) { float2 screenSize; float tol; float2 depthScale; float pad0; };
struct VSIn  { float3 pos : POSITION; };
struct VSOut { float4 pos : SV_POSITION; float z01 : TEXCOORD0; };
VSOut main(VSIn i) {
    VSOut o;
    o.pos = float4(i.pos.xy * float2(2.0 / screenSize.x, -2.0 / screenSize.y) + float2(-1, 1), 0, 1);
    o.z01 = i.pos.z;
    return o;
})";

const char* kMaskPS = R"(
cbuffer Frame : register(b0) { float2 screenSize; float tol; float2 depthScale; float pad0; };
Texture2D<float> sceneDepth : register(t0);
SamplerState linearSampler : register(s0);

float4 main(float4 pos : SV_POSITION, float z01 : TEXCOORD0) : SV_Target {
    // solid silhouette: no depth read, so the mask is always the full box
    return float4(1.0, 0.0, 0.0, 1.0);
})";

const char* kBlurPS = R"(
Texture2D<float4> maskTex : register(t0);
SamplerState linearSampler : register(s0);

cbuffer Blur : register(b0) { float2 direction; float radius; float pad0; };

static const float w[5] = { 0.227027, 0.194594, 0.121621, 0.054054, 0.016216 };

float4 main(float4 pos : SV_POSITION, float2 uv : TEXCOORD0) : SV_Target {
    float2 texel = direction * radius;
    float4 sum = maskTex.Sample(linearSampler, uv) * w[0];
    [unroll] for (int k = 1; k < 5; ++k) {
        sum += maskTex.Sample(linearSampler, uv + texel * k) * w[k];
        sum += maskTex.Sample(linearSampler, uv - texel * k) * w[k];
    }
    return sum;
})";

const char* kCompositePS = R"(
Texture2D<float4> maskTex : register(t0);
Texture2D<float4> backdrop : register(t1);
SamplerState linearSampler : register(s0);

cbuffer Composite : register(b0) {
    float4 visibleColour;
    float4 occludedColour;
    float  intensity;
    float  sampleBackdrop;
    float2 pad0;
};

float4 main(float4 pos : SV_POSITION, float2 uv : TEXCOORD0) : SV_Target {
    float4 mask = maskTex.Sample(linearSampler, uv);
    return float4(mask.r, mask.g, 0.0, 1.0); // TEST
})";
struct SavedState {
    ComPtr<ID3D11RenderTargetView> rtv;
    ComPtr<ID3D11DepthStencilView> dsv;
    ComPtr<ID3D11VertexShader>     vs;
    ComPtr<ID3D11PixelShader>      ps;
    ComPtr<ID3D11InputLayout>      layout;
    ComPtr<ID3D11Buffer>           vb;
    ComPtr<ID3D11Buffer>           cb;
    ComPtr<ID3D11ShaderResourceView> srv;
    ComPtr<ID3D11SamplerState>     sampler;
    ComPtr<ID3D11BlendState>       blend;
    ComPtr<ID3D11RasterizerState>  raster;
    ComPtr<ID3D11DepthStencilState> depth;
    D3D11_PRIMITIVE_TOPOLOGY topology = D3D11_PRIMITIVE_TOPOLOGY_UNDEFINED;
    D3D11_VIEWPORT viewport{};
    UINT vbStride = 0, vbOffset = 0;
    float blendFactor[4]{};
    UINT stencilRef = 0;
};

struct Vertex { float x, y, z; };

ComPtr<ID3D11Device>          m_dev;
ComPtr<ID3D11DeviceContext>   m_ctx;
ComPtr<IDXGISwapChain>        m_swap;
ComPtr<ID3D11Texture2D>       m_backbuffer;
ComPtr<ID3D11RenderTargetView> m_backRtv;

ComPtr<ID3D11Texture2D>       m_mask, m_ping, m_pong, m_backdrop, m_depth;
ComPtr<ID3D11RenderTargetView> m_maskRtv, m_pingRtv, m_pongRtv;
ComPtr<ID3D11ShaderResourceView> m_maskSrv, m_pingSrv, m_pongSrv, m_backdropSrv, m_depthSrv;
ComPtr<ID3D11DepthStencilView> m_pendingDsv;
struct BindEntry { ID3D11DepthStencilView* p; unsigned count; };
BindEntry m_binds[8];
int m_bindTotal = 0;

ComPtr<ID3D11VertexShader> m_fsVS, m_maskVS;
ComPtr<ID3D11PixelShader>  m_maskPS, m_blurPS, m_compPS;
ComPtr<ID3D11InputLayout>  m_maskLayout;
ComPtr<ID3D11Buffer>       m_vb, m_frameCB, m_blurCB, m_compCB;
ComPtr<ID3D11SamplerState> m_sampler;
ComPtr<ID3D11BlendState>   m_additive;
ComPtr<ID3D11RasterizerState> m_raster;
ComPtr<ID3D11DepthStencilState> m_noDepth;

std::vector<Target> m_targets;
std::vector<Vertex> m_vertices;
UINT m_w = 0, m_h = 0;
float m_depthScaleX = 1.f, m_depthScaleY = 1.f;
DXGI_FORMAT m_backFormat = DXGI_FORMAT_UNKNOWN;
bool m_ok = false, m_depthValid = false, m_backdropOk = false;
float m_scale = 1.f;
ImVec4 m_accent = ImVec4(0.55f, 0.86f, 1.f, 1.f);

ComPtr<ID3DBlob> compile(const char* src, const char* entry, const char* profile) {
    ComPtr<ID3DBlob> blob, err;
    if (FAILED(D3DCompile(src, std::strlen(src), nullptr, nullptr, nullptr,
                          entry, profile, D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &blob, &err))) {
        if (err) OutputDebugStringA(static_cast<const char*>(err->GetBufferPointer()));
        return nullptr;
    }
    return blob;
}

int gFrame = 0;
void stage(const char* s) {
    if (gFrame >= 3) return;
    wchar_t p[MAX_PATH]{};
    if (!GetTempPathW(MAX_PATH, p)) return;
    const std::wstring path = std::wstring(p) + L"glow-stage.log";
    HANDLE f = CreateFileW(path.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ, nullptr,
        OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return;
    DWORD w = 0;
    WriteFile(f, s, static_cast<DWORD>(std::strlen(s)), &w, nullptr);
    WriteFile(f, "\r\n", 2, &w, nullptr);
    CloseHandle(f);
}

void stagen(const char* tag, unsigned v) {
    char b[64];
    _snprintf_s(b, sizeof b, _TRUNCATE, "%s %u", tag, v);
    stage(b);
}

void dstage(const char* s) {
    static int n = 0;
    if (n > 5000) return;
    ++n;
    wchar_t p[MAX_PATH]{};
    if (!GetTempPathW(MAX_PATH, p)) return;
    const std::wstring path = std::wstring(p) + L"glow-stage.log";
    HANDLE f = CreateFileW(path.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ, nullptr,
        OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return;
    DWORD w = 0;
    WriteFile(f, s, static_cast<DWORD>(std::strlen(s)), &w, nullptr);
    WriteFile(f, "\r\n", 2, &w, nullptr);
    CloseHandle(f);
}

void dstagen(const char* tag, unsigned v) {
    char b[64];
    _snprintf_s(b, sizeof b, _TRUNCATE, "%s %u", tag, v);
    dstage(b);
}

void release_sized() {
    m_mask.Reset(); m_ping.Reset(); m_pong.Reset(); m_backdrop.Reset();
    m_maskRtv.Reset(); m_pingRtv.Reset(); m_pongRtv.Reset();
    m_maskSrv.Reset(); m_pingSrv.Reset(); m_pongSrv.Reset(); m_backdropSrv.Reset();
    m_w = m_h = 0;
    m_backdropOk = false;
}

bool make_rt(UINT w, UINT h, ComPtr<ID3D11Texture2D>& tex, ComPtr<ID3D11RenderTargetView>& rtv,
             ComPtr<ID3D11ShaderResourceView>& srv) {
    D3D11_TEXTURE2D_DESC td{};
    td.Width = w; td.Height = h; td.MipLevels = 1; td.ArraySize = 1;
    td.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    td.SampleDesc.Count = 1; td.Usage = D3D11_USAGE_DEFAULT;
    td.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
    if (FAILED(m_dev->CreateTexture2D(&td, nullptr, &tex))) return false;
    if (FAILED(m_dev->CreateRenderTargetView(tex.Get(), nullptr, &rtv))) return false;
    if (FAILED(m_dev->CreateShaderResourceView(tex.Get(), nullptr, &srv))) return false;
    return true;
}

bool make_sized(UINT w, UINT h, DXGI_FORMAT backFormat) {
    release_sized();
    if (!make_rt(w, h, m_mask, m_maskRtv, m_maskSrv)) return false;
    if (!make_rt(w, h, m_ping, m_pingRtv, m_pingSrv)) return false;
    if (!make_rt(w, h, m_pong, m_pongRtv, m_pongSrv)) return false;
    D3D11_TEXTURE2D_DESC bd{};
    bd.Width = w; bd.Height = h; bd.MipLevels = 1; bd.ArraySize = 1;
    bd.Format = backFormat;
    bd.SampleDesc.Count = 1; bd.Usage = D3D11_USAGE_DEFAULT;
    bd.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    if (SUCCEEDED(m_dev->CreateTexture2D(&bd, nullptr, &m_backdrop)) &&
        SUCCEEDED(m_dev->CreateShaderResourceView(m_backdrop.Get(), nullptr, &m_backdropSrv)))
        m_backdropOk = true;
    m_w = w; m_h = h;
    m_scale = std::max(1.f, static_cast<float>(h) / 1080.f);
    return true;
}
void save(ID3D11DeviceContext* ctx, SavedState& s) {
    ctx->OMGetRenderTargets(1, s.rtv.GetAddressOf(), s.dsv.GetAddressOf());
    ctx->VSGetShader(&s.vs, nullptr, nullptr);
    ctx->PSGetShader(&s.ps, nullptr, nullptr);
    ctx->IAGetInputLayout(&s.layout);
    ctx->IAGetVertexBuffers(0, 1, &s.vb, &s.vbStride, &s.vbOffset);
    ctx->VSGetConstantBuffers(0, 1, &s.cb);
    ctx->PSGetShaderResources(0, 1, &s.srv);
    ctx->PSGetSamplers(0, 1, &s.sampler);
    ctx->OMGetBlendState(&s.blend, s.blendFactor, nullptr);
    ctx->RSGetState(&s.raster);
    ctx->OMGetDepthStencilState(&s.depth, &s.stencilRef);
    ctx->IAGetPrimitiveTopology(&s.topology);
    UINT count = 1;
    ctx->RSGetViewports(&count, &s.viewport);
}

void restore(ID3D11DeviceContext* ctx, SavedState& s) {
    if (s.rtv) ctx->OMSetRenderTargets(1, s.rtv.GetAddressOf(), s.dsv.Get());
    ctx->VSSetShader(s.vs.Get(), nullptr, 0);
    ctx->PSSetShader(s.ps.Get(), nullptr, 0);
    ctx->IASetInputLayout(s.layout.Get());
    ctx->IASetVertexBuffers(0, 1, &s.vb, &s.vbStride, &s.vbOffset);
    ctx->VSSetConstantBuffers(0, 1, &s.cb);
    ctx->PSSetShaderResources(0, 1, &s.srv);
    ctx->PSSetSamplers(0, 1, &s.sampler);
    ctx->OMSetBlendState(s.blend.Get(), s.blendFactor, 0xFFFFFFFF);
    ctx->RSSetState(s.raster.Get());
    ctx->OMSetDepthStencilState(s.depth.Get(), s.stencilRef);
    ctx->IASetPrimitiveTopology(s.topology);
    ctx->RSSetViewports(1, &s.viewport);
}
void capture_depth(ID3D11DeviceContext* ctx) {
    if (!m_pendingDsv && m_bindTotal) {
        unsigned best = 0;
        for (int i = 0; i < m_bindTotal; ++i)
            if (m_binds[i].count > best) { best = m_binds[i].count; m_pendingDsv = m_binds[i].p; }
        dstagen("c-pick", best);
    }
    m_bindTotal = 0;
    if (!m_pendingDsv) return;
    ComPtr<ID3D11Resource> res;
    m_pendingDsv->GetResource(&res);
    ComPtr<ID3D11Texture2D> src;
    res.As(&src);
    m_pendingDsv.Reset();
    m_bindTotal = 0;

    D3D11_TEXTURE2D_DESC sd{};
    src->GetDesc(&sd);
    m_depthScaleX = sd.Width / (float)m_w;
    m_depthScaleY = sd.Height / (float)m_h;
    m_depthScaleY = sd.Height / (float)m_h;
    dstagen("c-fmt", sd.Format);
    dstagen("c-size", sd.Width);

    DXGI_FORMAT family = DXGI_FORMAT_UNKNOWN, srvFmt = DXGI_FORMAT_UNKNOWN;
    switch (sd.Format) {
    case DXGI_FORMAT_R32G8X24_TYPELESS:
    case DXGI_FORMAT_D32_FLOAT_S8X24_UINT:
        family = DXGI_FORMAT_R32G8X24_TYPELESS;
        srvFmt = DXGI_FORMAT_R32_FLOAT_X8X24_TYPELESS;
        break;
    case DXGI_FORMAT_R32_TYPELESS:
    case DXGI_FORMAT_D32_FLOAT:
        family = DXGI_FORMAT_R32_TYPELESS;
        srvFmt = DXGI_FORMAT_R32_FLOAT;
        break;
    case DXGI_FORMAT_R24G8_TYPELESS:
    case DXGI_FORMAT_D24_UNORM_S8_UINT:
        family = DXGI_FORMAT_R24G8_TYPELESS;
        srvFmt = DXGI_FORMAT_R24_UNORM_X8_TYPELESS;
        break;
    case DXGI_FORMAT_R16_TYPELESS:
    case DXGI_FORMAT_D16_UNORM:
        family = DXGI_FORMAT_R16_TYPELESS;
        srvFmt = DXGI_FORMAT_R16_UNORM;
        break;
    default:
        dstage("c-badfmt");
        return;
    }

    D3D11_TEXTURE2D_DESC have{};
    if (m_depth) m_depth->GetDesc(&have);
    if (!m_depth || have.Format != family || have.Width != sd.Width || have.Height != sd.Height) {
        m_depth.Reset(); m_depthSrv.Reset();
        D3D11_TEXTURE2D_DESC dd{};
        dd.Width = sd.Width; dd.Height = sd.Height; dd.MipLevels = 1; dd.ArraySize = 1;
        dd.Format = family; dd.SampleDesc.Count = 1; dd.Usage = D3D11_USAGE_DEFAULT;
        dd.BindFlags = D3D11_BIND_SHADER_RESOURCE;
if (FAILED(m_dev->CreateTexture2D(&dd, nullptr, &m_depth))) { dstage("c-create"); return; }
        D3D11_SHADER_RESOURCE_VIEW_DESC sv{};
        sv.Format = srvFmt; sv.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
        sv.Texture2D.MipLevels = 1;
        if (FAILED(m_dev->CreateShaderResourceView(m_depth.Get(), &sv, &m_depthSrv))) {
            m_depth.Reset();
            return;
        }
    }

    if (sd.SampleDesc.Count > 1)
        ctx->ResolveSubresource(m_depth.Get(), 0, src.Get(), 0, family);
    else
        ctx->CopyResource(m_depth.Get(), src.Get());
dstage("c-ok");
    m_depthValid = true;
}

} // namespace

bool ready() { return m_ok; }
bool wants_depth() { return m_ok && studioGlow.enabled; }
bool init(ID3D11Device* device, IDXGISwapChain* swapchain) {
    if (m_ok) return true;
    if (!device || !swapchain) return false;

    m_dev = device;
    m_swap = swapchain;
    m_dev->GetImmediateContext(&m_ctx);

    auto vs = compile(kFullscreenVS, "main", "vs_5_0");
    auto mvs = compile(kMaskVS, "main", "vs_5_0");
    auto mps = compile(kMaskPS, "main", "ps_5_0");
    auto bps = compile(kBlurPS, "main", "ps_5_0");
    auto cps = compile(kCompositePS, "main", "ps_5_0");
    if (!vs || !mvs || !mps || !bps || !cps) return false;

    if (FAILED(m_dev->CreateVertexShader(vs->GetBufferPointer(), vs->GetBufferSize(), nullptr, &m_fsVS))) return false;
    if (FAILED(m_dev->CreateVertexShader(mvs->GetBufferPointer(), mvs->GetBufferSize(), nullptr, &m_maskVS))) return false;
    if (FAILED(m_dev->CreatePixelShader(mps->GetBufferPointer(), mps->GetBufferSize(), nullptr, &m_maskPS))) return false;
    if (FAILED(m_dev->CreatePixelShader(bps->GetBufferPointer(), bps->GetBufferSize(), nullptr, &m_blurPS))) return false;
    if (FAILED(m_dev->CreatePixelShader(cps->GetBufferPointer(), cps->GetBufferSize(), nullptr, &m_compPS))) return false;

    const D3D11_INPUT_ELEMENT_DESC elems[] = {
        { "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0 }
    };
    if (FAILED(m_dev->CreateInputLayout(elems, 1, mvs->GetBufferPointer(), mvs->GetBufferSize(), &m_maskLayout)))
        return false;

    D3D11_BUFFER_DESC bd{};
    bd.Usage = D3D11_USAGE_DYNAMIC;
    bd.BindFlags = D3D11_BIND_VERTEX_BUFFER;
    bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    bd.ByteWidth = sizeof(Vertex) * 6 * kMaxTargets;
    if (FAILED(m_dev->CreateBuffer(&bd, nullptr, &m_vb))) return false;

    bd.Usage = D3D11_USAGE_DEFAULT;
    bd.CPUAccessFlags = 0;
    bd.Usage = D3D11_USAGE_DEFAULT;
    bd.CPUAccessFlags = 0;
    bd.ByteWidth = 32; bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    if (FAILED(m_dev->CreateBuffer(&bd, nullptr, &m_frameCB))) return false;
    bd.ByteWidth = 16;
    if (FAILED(m_dev->CreateBuffer(&bd, nullptr, &m_blurCB))) return false;
    bd.ByteWidth = 48;
    if (FAILED(m_dev->CreateBuffer(&bd, nullptr, &m_compCB))) return false;

    D3D11_SAMPLER_DESC sd{};
    sd.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    sd.AddressU = sd.AddressV = sd.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    sd.ComparisonFunc = D3D11_COMPARISON_NEVER;
    sd.MaxLOD = D3D11_FLOAT32_MAX;
    if (FAILED(m_dev->CreateSamplerState(&sd, &m_sampler))) return false;

    D3D11_BLEND_DESC bld{};
    bld.RenderTarget[0].BlendEnable = TRUE;
    bld.RenderTarget[0].SrcBlend = D3D11_BLEND_ONE;
    bld.RenderTarget[0].DestBlend = D3D11_BLEND_ONE;
    bld.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
    bld.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
    bld.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_ONE;
    bld.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
    bld.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
    if (FAILED(m_dev->CreateBlendState(&bld, &m_additive))) return false;

    D3D11_RASTERIZER_DESC rd{};
    rd.FillMode = D3D11_FILL_SOLID;
    rd.CullMode = D3D11_CULL_NONE;
    rd.DepthClipEnable = TRUE;
    if (FAILED(m_dev->CreateRasterizerState(&rd, &m_raster))) return false;

    D3D11_DEPTH_STENCIL_DESC dsd{};
    dsd.DepthEnable = FALSE;
    dsd.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
    dsd.StencilEnable = FALSE;
    if (FAILED(m_dev->CreateDepthStencilState(&dsd, &m_noDepth))) return false;

    D3D11_TEXTURE2D_DESC bb{};
    ComPtr<ID3D11Texture2D> back;
    if (FAILED(swapchain->GetBuffer(0, __uuidof(ID3D11Texture2D), &back))) return false;
    back->GetDesc(&bb);
    m_backbuffer = back;
    m_backFormat = bb.Format;
    if (FAILED(m_dev->CreateRenderTargetView(back.Get(), nullptr, &m_backRtv))) return false;
    if (!make_sized(bb.Width, bb.Height, bb.Format)) return false;

    m_ok = true;
    return true;
}
void shutdown() {
    release_sized();
    m_depth.Reset(); m_depthSrv.Reset(); m_pendingDsv.Reset();
    m_backRtv.Reset(); m_backbuffer.Reset();
    m_fsVS.Reset(); m_maskVS.Reset(); m_maskPS.Reset(); m_blurPS.Reset(); m_compPS.Reset();
    m_maskLayout.Reset(); m_vb.Reset(); m_frameCB.Reset(); m_blurCB.Reset(); m_compCB.Reset();
    m_sampler.Reset(); m_additive.Reset(); m_raster.Reset(); m_noDepth.Reset();
    m_targets.clear(); m_vertices.clear();
    m_dev.Reset(); m_ctx.Reset(); m_swap.Reset();
    m_ok = m_depthValid = m_backdropOk = false;
}

void new_frame() {
    m_pendingDsv.Reset();
    m_bindTotal = 0;
    if (!studioGlow.enabled) gFrame = 0;
    else ++gFrame;
    m_targets.clear();
    m_vertices.clear();
    m_depthValid = false;
}

void on_depth_bound(ID3D11DeviceContext* /*ctx*/, ID3D11DepthStencilView* dsv) {
    engine::tick();
    if (!wants_depth() || !dsv) return;

    for (int i = 0; i < m_bindTotal; ++i)
        if (m_binds[i].p == dsv) { ++m_binds[i].count; return; }

    D3D11_DEPTH_STENCIL_VIEW_DESC dd{};
    dsv->GetDesc(&dd);
    if (dd.ViewDimension != D3D11_DSV_DIMENSION_TEXTURE2D) return;

    ComPtr<ID3D11Resource> res;
    dsv->GetResource(&res);
    ComPtr<ID3D11Texture2D> tex;
    res.As(&tex);
    if (!tex) return;

    D3D11_TEXTURE2D_DESC td{};
    tex->GetDesc(&td);
    if (td.Width < m_w || td.Height < m_h) return;

    if (m_bindTotal >= 8) return;
    m_binds[m_bindTotal].p = dsv;
    m_binds[m_bindTotal].count = 1;
    ++m_bindTotal;
}

void submit(const Target& t) {
    stage("submit");
    if (!m_ok || m_targets.size() >= kMaxTargets) { stage("rej-ready"); return; }
    if (t.max.x - t.min.x < 1.f || t.max.y - t.min.y < 1.f) { stage("rej-size"); return; }
    if (t.max.x < 0.f || t.max.y < 0.f || t.min.x > (float)m_w || t.min.y > (float)m_h) { stage("rej-screen"); return; }
    stage("submit");
    if (!m_ok || m_targets.size() >= kMaxTargets) { stage("rej-ready"); return; }
    if (t.max.x - t.min.x < 1.f || t.max.y - t.min.y < 1.f) { stage("rej-size"); return; }
    if (t.max.x < 0.f || t.max.y < 0.f || t.min.x > (float)m_w || t.min.y > (float)m_h) { stage("rej-screen"); return; }
    if (!m_ok || m_targets.size() >= kMaxTargets) return;
    if (t.max.x - t.min.x < 1.f || t.max.y - t.min.y < 1.f) return;
    if (t.max.x < 0.f || t.max.y < 0.f || t.min.x > (float)m_w || t.min.y > (float)m_h) return;
    m_targets.push_back(t);
}

void set_accent(const ImVec4& colour) { m_accent = colour; }
void draw(ID3D11DeviceContext* ctx, IDXGISwapChain* swapchain) {
    if (!m_ok || !ctx || !swapchain || !studioGlow.enabled) return;
    stage("enter");

    D3D11_TEXTURE2D_DESC bb{};
    ComPtr<ID3D11Texture2D> back;
    if (FAILED(swapchain->GetBuffer(0, __uuidof(ID3D11Texture2D), &back))) return;
    back->GetDesc(&bb);
    if (bb.Width != m_w || bb.Height != m_h || back.Get() != m_backbuffer.Get() ||
        bb.Format != m_backFormat) {
        m_backbuffer = back;
        m_backFormat = bb.Format;
        m_backRtv.Reset();
        if (FAILED(m_dev->CreateRenderTargetView(back.Get(), nullptr, &m_backRtv))) return;
        if (!make_sized(bb.Width, bb.Height, bb.Format)) return;
    }

    capture_depth(ctx);
    stage("captured");
    if (m_targets.empty()) return;
    stagen("targets", static_cast<unsigned>(m_targets.size()));
    stagen("dim", m_w);

    const bool depthSplit = m_depthValid && m_depthSrv;
    if (!depthSplit) return;
    const float pad = std::ceil(studioGlow.thickness * m_scale);

    float tol = 0.0008f;
    for (const auto& t : m_targets) tol = std::max(tol, std::fabs(t.zTop - t.zBottom) * 0.45f);
    tol = std::min(tol, 0.02f);

    m_vertices.reserve(m_targets.size() * 6);
    for (const auto& t : m_targets) {
        const float x0 = t.min.x - pad, x1 = t.max.x + pad;
        const float y0 = t.min.y - pad, y1 = t.max.y + pad;
        const float zt = t.zTop, zb = t.zBottom;
        m_vertices.push_back({ x0, y0, zt }); m_vertices.push_back({ x1, y0, zt }); m_vertices.push_back({ x1, y1, zb });
        m_vertices.push_back({ x0, y0, zt }); m_vertices.push_back({ x1, y1, zb }); m_vertices.push_back({ x0, y1, zb });
    }

    stage("verts");
    SavedState state;
    save(ctx, state);

    stage("saved");

    D3D11_MAPPED_SUBRESOURCE map{};
    if (FAILED(ctx->Map(m_vb.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &map))) { restore(ctx, state); return; }
    std::memcpy(map.pData, m_vertices.data(), m_vertices.size() * sizeof(Vertex));
    ctx->Unmap(m_vb.Get(), 0);
    stage("mapped");

    const float frame[8] = { (float)m_w, (float)m_h, tol, m_depthScaleX, m_depthScaleY, 0.f, 0.f, 0.f };
    ctx->UpdateSubresource(m_frameCB.Get(), 0, nullptr, frame, 0, 0);

    const bool useBackdrop = studioGlow.alternateSample && m_backdropOk;
    if (useBackdrop) ctx->CopyResource(m_backdrop.Get(), m_backbuffer.Get());

    D3D11_VIEWPORT vp{ 0.f, 0.f, (float)m_w, (float)m_h, 0.f, 1.f };
    ctx->RSSetViewports(1, &vp);
    ctx->RSSetState(m_raster.Get());
    ctx->OMSetDepthStencilState(m_noDepth.Get(), 0);
    ctx->OMSetBlendState(m_additive.Get(), nullptr, 0xFFFFFFFF);
    ctx->PSSetSamplers(0, 1, &m_sampler);

    const float clear[4] = { 0.f, 0.f, 0.f, 0.f };

    {
        ID3D11RenderTargetView* maskRtv = m_maskRtv.Get();
        ctx->OMSetRenderTargets(1, &maskRtv, nullptr);
        ctx->ClearRenderTargetView(maskRtv, clear);
        ID3D11ShaderResourceView* depthSrv = depthSplit ? m_depthSrv.Get() : nullptr;
        ctx->PSSetShaderResources(0, 1, &depthSrv);
        ctx->IASetInputLayout(m_maskLayout.Get());
        ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        UINT stride = sizeof(Vertex), offset = 0;
        ID3D11Buffer* vb = m_vb.Get();
        ctx->IASetVertexBuffers(0, 1, &vb, &stride, &offset);
        ctx->VSSetShader(m_maskVS.Get(), nullptr, 0);
        ID3D11Buffer* frameCB = m_frameCB.Get();
        ctx->VSSetConstantBuffers(0, 1, &frameCB);
        ctx->PSSetShader(m_maskPS.Get(), nullptr, 0);
        ctx->Draw((UINT)m_vertices.size(), 0);
    stage("mask");
    }
    ctx->IASetInputLayout(nullptr);
    ctx->VSSetShader(m_fsVS.Get(), nullptr, 0);
    ctx->PSSetShader(m_blurPS.Get(), nullptr, 0);
    ID3D11Buffer* blurCB = m_blurCB.Get();
    ctx->PSSetConstantBuffers(0, 1, &blurCB);

    const float radius = std::max(1.f, studioGlow.thickness * m_scale * 0.5f);

    {
        const float hdir[4] = { 1.f / (float)m_w, 0.f, radius, 0.f };
        ctx->UpdateSubresource(m_blurCB.Get(), 0, nullptr, hdir, 0, 0);
        ID3D11RenderTargetView* ping = m_pingRtv.Get();
        ctx->OMSetRenderTargets(1, &ping, nullptr);
        ctx->ClearRenderTargetView(ping, clear);
        ID3D11ShaderResourceView* mask = m_maskSrv.Get();
        ctx->PSSetShaderResources(0, 1, &mask);
        ctx->Draw(3, 0);
    }

    {
        const float vdir[4] = { 0.f, 1.f / (float)m_h, radius, 0.f };
        ctx->UpdateSubresource(m_blurCB.Get(), 0, nullptr, vdir, 0, 0);
        ID3D11RenderTargetView* pong = m_pongRtv.Get();
        ctx->OMSetRenderTargets(1, &pong, nullptr);
        ctx->ClearRenderTargetView(pong, clear);
        ID3D11ShaderResourceView* ping = m_pingSrv.Get();
        ctx->PSSetShaderResources(0, 1, &ping);
        ctx->Draw(3, 0);
    }
    stage("blur");
    const ImVec4 vis = studioGlow.matchAccent ? m_accent : studioGlow.visible;
    const ImVec4 occ = studioGlow.matchAccent ? m_accent : studioGlow.occluded;

    auto toLinear = [](float c) { return std::pow(c, 2.2f); };
    const float comp[12] = {
        toLinear(vis.x), toLinear(vis.y), toLinear(vis.z), vis.w,
        toLinear(occ.x), toLinear(occ.y), toLinear(occ.z), occ.w,
        std::clamp(studioGlow.intensity, 0.f, 1.f), useBackdrop ? 1.f : 0.f, 0.f, 0.f
    };
    ctx->UpdateSubresource(m_compCB.Get(), 0, nullptr, comp, 0, 0);

    ID3D11RenderTargetView* target = m_backRtv.Get();
    ctx->OMSetRenderTargets(1, &target, nullptr);
    ctx->OMSetBlendState(m_additive.Get(), nullptr, 0xFFFFFFFF);
    ctx->PSSetShader(m_compPS.Get(), nullptr, 0);
    ID3D11Buffer* compCB = m_compCB.Get();
    ctx->PSSetConstantBuffers(0, 1, &compCB);

    ID3D11ShaderResourceView* pair[2] = { m_pongSrv.Get(),
                                          useBackdrop ? m_backdropSrv.Get() : m_pongSrv.Get() };
    ctx->PSSetShaderResources(0, 2, pair);
    ctx->Draw(3, 0);

    ID3D11ShaderResourceView* nullSrvs[2] = { nullptr, nullptr };
    ctx->PSSetShaderResources(0, 2, nullSrvs);
    stage("composite");
    restore(ctx, state);
    stage("restored");
}




namespace engine {
void diag(const char* text);
namespace {
    int g_offGlow = 3560, g_offColour = 64, g_offGlowing = 81;
    int g_offType = 48, g_offTime = 72, g_offRange = 56, g_offRangeMin = 60;
    template <class T> T* field(void* b, int p, int o) { return reinterpret_cast<T*>(static_cast<uint8_t*>(b) + p + o); }
}
bool ready() { return g_offGlow > 0 && g_offColour >= 0 && g_offGlowing >= 0; }
void setOffsets(int g, int c, int gl, int t, int ti, int r, int rm) {
    g_offGlow = g; g_offColour = c; g_offGlowing = gl;
    g_offType = t; g_offTime = ti; g_offRange = r; g_offRangeMin = rm;
}
using EnableGlowFn = void(__fastcall*)(void*);
EnableGlowFn g_enableGlow = nullptr;
void scanEnableGlow() {
    if (g_enableGlow) return;
    HMODULE mod = GetModuleHandleA("client.dll");
    if (!mod) return;
    auto* base = reinterpret_cast<uint8_t*>(mod);
    auto* nt = reinterpret_cast<IMAGE_NT_HEADERS*>(base + reinterpret_cast<IMAGE_DOS_HEADER*>(base)->e_lfanew);
    const size_t size = nt->OptionalHeader.SizeOfImage;
    const uint8_t pat[] = { 0x80, 0x79, 0x51, 0x00, 0x75, 0x11, 0xC6, 0x41, 0x51, 0x01 };
    for (size_t i = 0; i + sizeof(pat) < size; ++i) {
        if (base[i] != pat[0] || memcmp(base + i, pat, sizeof(pat)) != 0) continue;
        size_t s = i;
        g_enableGlow = reinterpret_cast<EnableGlowFn>(base + i);

        return;
    }
}
void apply(void* pawn, const ImVec4& c, float alpha) {
    if (!ready() || !pawn) return;
    if (g_enableGlow) g_enableGlow(field<uint8_t>(pawn, g_offGlow, 0));
    auto ch = [](float v) { return static_cast<uint32_t>(std::clamp(v, 0.f, 1.f) * 255.f + 0.5f); };
    const uint32_t packed = ch(c.x) | (ch(c.y) << 8) | (ch(c.z) << 16) | (ch(alpha) << 24);
    *field<uint32_t>(pawn, g_offGlow, g_offColour) = packed;
    if (g_offType  >= 0) *field<int32_t>(pawn, g_offGlow, g_offType)  = 3;
    if (g_offTime  >= 0) *field<float>  (pawn, g_offGlow, g_offTime)  = 1e6f;
    // *field<float>(pawn, g_offGlow, 76) = 1e6f;  // m_flGlowStartTime
    if (g_offRange >= 0) *field<int32_t>(pawn, g_offGlow, g_offRange) = 0;
    if (g_offRangeMin >= 0) *field<int32_t>(pawn, g_offGlow, g_offRangeMin) = 0;
    *field<int32_t>(pawn, g_offGlow, 52) = -1;
    *field<bool>(pawn, g_offGlow, 80) = true;
    if (g_enableGlow) g_enableGlow(field<uint8_t>(pawn, g_offGlow, 0)); else *field<bool>(pawn, g_offGlow, g_offGlowing) = true;
}
void applyFromSettings(void* pawn) {
    if (!pawn || !studioGlow.enabled) return;
    const ImVec4& c = studioGlow.matchAccent ? m_accent : studioGlow.visible;
    const float a = std::clamp(studioGlow.visible.w * studioGlow.intensity, 0.f, 1.f);
    apply(pawn, c, a);
}
void clear(void* pawn) { if (!ready() || !pawn) return; *field<bool>(pawn, g_offGlow, g_offGlowing) = false; }
namespace {
    struct QEntry { void* pawn; ImVec4 colour; float alpha; };
    std::vector<QEntry> g_queue;
    std::vector<QEntry> g_stage;
    std::mutex g_queueMutex;
}
std::thread g_thread;
std::atomic<bool> g_started{ false };
void tick();
void tickGuarded();
void start() {
    if (g_started.exchange(true)) return;
    scanEnableGlow();
    g_thread = std::thread([] {
        while (g_started.load()) {
            tickGuarded();
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    });
}
void stopTicker() { g_started.store(false); if (g_thread.joinable()) g_thread.join(); }
void begin() { std::lock_guard<std::mutex> lk(g_queueMutex); g_stage.clear(); }
void commit() { std::lock_guard<std::mutex> lk(g_queueMutex); g_queue.swap(g_stage); }
void flush() { std::lock_guard<std::mutex> lk(g_queueMutex); g_stage.clear(); g_queue.clear(); }
void queue(void* pawn, const ImVec4& c, float a) { if (!pawn) return; start(); std::lock_guard<std::mutex> lk(g_queueMutex); g_stage.push_back(QEntry{ pawn, c, a }); }
void queueFromSettings(void* pawn, float distance) {
    if (!pawn || !studioGlow.enabled) return;
    const ImVec4& c = studioGlow.matchAccent ? m_accent : studioGlow.visible;
    const float reach = std::clamp(studioGlow.distance, 1.f, 150.f);
    const float t = 1.f - std::clamp(distance / reach, 0.f, 1.f);
    const float a = std::clamp(studioGlow.visible.w * studioGlow.intensity * t * t, 0.f, 1.f);
    if (a <= 0.002f) return;
    queue(pawn, c, a);
}
void tick() {
    std::vector<QEntry> local;
    { std::lock_guard<std::mutex> lk(g_queueMutex); local = g_queue; }
    for (const auto& e : local) apply(e.pawn, e.colour, e.alpha);
}
__declspec(noinline) void tickInner() { tick(); }
void tickGuarded() {
    __try { tickInner(); }
    __except (EXCEPTION_EXECUTE_HANDLER) { static int n=0; if(++n<=3) diag("tick: fault\n"); }
}

using DrawGlowFn = __int64(__fastcall*)(__int64);
DrawGlowFn g_origDrawGlow = nullptr;
void* g_drawGlowAddr = nullptr;

__int64 __fastcall onDrawGlow(__int64 a1) {
    static unsigned calls = 0;
    ++calls;
    const __int64 ret = g_origDrawGlow(a1);
    tickGuarded();
    if (calls <= 3 || (calls % 120) == 0) { char b[64]; wsprintfA(b, "drawglow %u\n", calls); diag(b); }
    return ret;
}

extern "C" void WINAPI ArcticLogText(const char* text);
void diag(const char*) {} // File diagnostics disabled.
int installHook() {
    if (g_drawGlowAddr) return 1;
    HMODULE client = GetModuleHandleW(L"client.dll");
    if (!client) return 2;
    auto* base = reinterpret_cast<uint8_t*>(client);
    auto* nt = reinterpret_cast<IMAGE_NT_HEADERS*>(base + reinterpret_cast<IMAGE_DOS_HEADER*>(base)->e_lfanew);
    const size_t size = nt->OptionalHeader.SizeOfImage;
    const uint8_t sig[] = { 0x80, 0x79, 0x51, 0x00, 0x75, 0x11, 0xC6, 0x41, 0x51, 0x01 };
    char buf[128];
    int hits = 0;
    void* entry = nullptr;
    for (size_t i = 0; i + sizeof(sig) + 8 < size; ++i) {
        if (memcmp(base + i, sig, sizeof(sig)) != 0) continue;
        ++hits;
        size_t j = i;
        // Hook the guard itself: the preceding CC/90 run is alignment padding, so an entry there is never executed.
        if (hits <= 8) { wsprintfA(buf, "glow: guard %X entry %X hit %d\n", (unsigned)i, (unsigned)j, hits); diag(buf); }
        if (!entry) entry = base + j;
    }
    wsprintfA(buf, "glow: total %d\n", hits);
    diag(buf);
    if (!entry) return 3;
    g_drawGlowAddr = entry;
    const MH_STATUS st = MH_CreateHook(g_drawGlowAddr, reinterpret_cast<void*>(onDrawGlow), reinterpret_cast<void**>(&g_origDrawGlow));
    ArcticRegisterHook(g_drawGlowAddr, reinterpret_cast<void*>(g_origDrawGlow));
    ArcticRegisterHook(g_drawGlowAddr, reinterpret_cast<void*>(g_origDrawGlow));
    wsprintfA(buf, "glow: create %d\n", (int)st);
    diag(buf);
    if (st != MH_OK) { g_drawGlowAddr = nullptr; return 4; }
    { const MH_STATUS en = MH_EnableHook(g_drawGlowAddr); char eb[64]; wsprintfA(eb, "glow: enable %d\n", (int)en); diag(eb); }
    return 0;
}

void removeHook() {
    if (!g_drawGlowAddr) { diag("rm: none\n"); return; }
    const MH_STATUS d = MH_DisableHook(g_drawGlowAddr);
    const MH_STATUS r = MH_RemoveHook(g_drawGlowAddr);
    if (r == MH_OK) g_drawGlowAddr = nullptr;
}

} // namespace engine
} // namespace glow
