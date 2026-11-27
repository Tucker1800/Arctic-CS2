#include "Glow.h"
#include <d3dcompiler.h>
#pragma comment(lib, "d3dcompiler.lib")
#include <cmath>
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
cbuffer Frame : register(b0) { float2 screenSize; float2 pad0; };
struct VSIn  { float3 pos : POSITION; };
struct VSOut { float4 pos : SV_POSITION; float z01 : TEXCOORD0; };
VSOut main(VSIn i) {
    VSOut o;
    o.pos = float4(i.pos.xy * float2(2.0 / screenSize.x, -2.0 / screenSize.y) + float2(-1, 1), 0, 1);
    o.z01 = i.pos.z;
    return o;
})";

const char* kMaskPS = R"(
Texture2D<float> sceneDepth : register(t0);
SamplerState linearSampler : register(s0);

float4 main(float4 pos : SV_POSITION, float z01 : TEXCOORD0) : SV_Target {
    float sceneZ = sceneDepth.Load(int3((int2)pos.xy, 0));
    float bias   = 0.00020;
    float vis    = step(z01, sceneZ + bias);
    return float4(vis, 1.0 - vis, 0.0, 1.0);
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
    float4 mask  = maskTex.Sample(linearSampler, uv);
    float3 scene = backdrop.Sample(linearSampler, uv).rgb;
    float3 occ = lerp(occludedColour.rgb,
                      saturate(scene * 2.4) * occludedColour.rgb * 1.9,
                      sampleBackdrop);
    float3 colour = visibleColour.rgb * mask.r + occ * mask.g;
    float  alpha  = saturate((mask.r + mask.g) * intensity);
    return float4(colour * alpha, alpha);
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