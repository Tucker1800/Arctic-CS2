//#include "glow.hpp"
//#include <d3dcompiler.h>
//#pragma comment(lib, "d3dcompiler.lib")
//#include <cmath>
//#include <cstring>
//
//namespace glow {
//namespace {
//
//constexpr UINT kMaxTargets = 128;
//
//// ---------------------------------------------------------------- shaders
//
//const char* kFullscreenVS = R"(
//struct VSOut { float4 pos : SV_POSITION; float2 uv : TEXCOORD0; };
//VSOut main(uint id : SV_VertexID) {
//    VSOut o;
//    o.uv  = float2((id << 1) & 2, id & 2);
//    o.pos = float4(o.uv * float2(2, -2) + float2(-1, 1), 0, 1);
//    return o;
//})";
//
//const char* kMaskVS = R"(
//cbuffer Frame : register(b0) { float2 screenSize; float2 pad0; };
//struct VSIn  { float3 pos : POSITION; };
//struct VSOut { float4 pos : SV_POSITION; float z01 : TEXCOORD0; };
//VSOut main(VSIn i) {
//    VSOut o;
//    o.pos = float4(i.pos.xy * float2(2.0 / screenSize.x, -2.0 / screenSize.y) + float2(-1, 1), 0, 1);
//    o.z01 = i.pos.z;
//    return o;
//})";
//
//const char* kMaskPS = R"(
//Texture2D<float> sceneDepth : register(t0);
//SamplerState linearSampler : register(s0);
//
//float4 main(float4 pos : SV_POSITION, float z01 : TEXCOORD0) : SV_Target {
//    float sceneZ = sceneDepth.Load(int3((int2)pos.xy, 0));
//    float bias   = 0.00020;                      // keeps the silhouette off its own surface
//    float vis    = step(z01, sceneZ + bias);     // 1 = body in front of the scene
//    return float4(vis, 1.0 - vis, 0.0, 1.0);     // R = visible, G = occluded
//})";
//
//const char* kBlurPS = R"(
//Texture2D<float4> maskTex : register(t0);
//SamplerState linearSampler : register(s0);
//
//cbuffer Blur : register(b0) { float2 direction; float radius; float pad0; };
//
//static const float w[5] = { 0.227027, 0.194594, 0.121621, 0.054054, 0.016216 };
//
//float4 main(float4 pos : SV_POSITION, float2 uv : TEXCOORD0) : SV_Target {
//    float2 texel = direction * radius;
//    float4 sum = maskTex.Sample(linearSampler, uv) * w[0];
//    [unroll] for (int k = 1; k < 5; ++k) {
//        sum += maskTex.Sample(linearSampler, uv + texel * k) * w[k];
//        sum += maskTex.Sample(linearSampler, uv - texel * k) * w[k];
//    }
//    return sum;
//})";
//
//const char* kCompositePS = R"(
//Texture2D<float4> maskTex : register(t0);
//Texture2D<float4> backdrop : register(t1);
//SamplerState linearSampler : register(s0);
//
//cbuffer Composite : register(b0) {
//    float4 visibleColour;
//    float4 occludedColour;
//    float  intensity;
//    float  sampleBackdrop;
//    float2 pad0;
//};
//
//float4 main(float4 pos : SV_POSITION, float2 uv : TEXCOORD0) : SV_Target {
//    float4 mask  = maskTex.Sample(linearSampler, uv);
//    float3 scene = backdrop.Sample(linearSampler, uv).rgb;
//
//    // Occluded channel: optionally bleed the backdrop through so covered parts pick up
//    // the local lighting instead of a flat colour.
//    float3 occ = lerp(occludedColour.rgb,
//                      saturate(scene * 2.4) * occludedColour.rgb * 1.9,
//                      sampleBackdrop);
//
//    float3 colour = visibleColour.rgb * mask.r + occ * mask.g;
//    float  alpha  = saturate((mask.r + mask.g) * intensity);
//    return float4(colour * alpha, alpha);
//})";
//
//// ---------------------------------------------------------------- state
//
//struct SavedState {
//    ComPtr<ID3D11RenderTargetView> rtv;
//    ComPtr<ID3D11DepthStencilView> dsv;
//    ComPtr<ID3D11VertexShader>     vs;
//    ComPtr<ID3D11PixelShader>      ps;
//    ComPtr<ID3D11InputLayout>      layout;
//    ComPtr<ID3D11Buffer>           vb;
//    ComPtr<ID3D11Buffer>           cb;
//    ComPtr<ID3D11ShaderResourceView> srv;
//    ComPtr<ID3D11SamplerState>     sampler;
//    ComPtr<ID3D11BlendState>       blend;
//    ComPtr<ID3D11RasterizerState>  raster;
//    ComPtr<ID3D11DepthStencilState> depth;
//    D3D11_PRIMITIVE_TOPOLOGY topology = D3D11_PRIMITIVE_TOPOLOGY_UNDEFINED;
//    D3D11_VIEWPORT viewport{};
//    UINT vbStride = 0, vbOffset = 0;
//    float blendFactor[4]{};
//    UINT stencilRef = 0;
//};
//
//struct Vertex { float x, y, z; };
//
//ComPtr<ID3D11Device>          m_dev;
//ComPtr<ID3D11DeviceContext>   m_ctx;
//ComPtr<IDXGISwapChain>        m_swap;
//ComPtr<ID3D11Texture2D>       m_backbuffer;
//ComPtr<ID3D11RenderTargetView> m_backRtv;
//
//ComPtr<ID3D11Texture2D>       m_mask, m_ping, m_pong, m_backdrop, m_depth;
//ComPtr<ID3D11RenderTargetView> m_maskRtv, m_pingRtv, m_pongRtv;
//ComPtr<ID3D11ShaderResourceView> m_pingSrv, m_pongSrv, m_backdropSrv, m_depthSrv;
//ComPtr<ID3D11DepthStencilView> m_pendingDsv;
//
//ComPtr<ID3D11VertexShader> m_fsVS, m_maskVS;
//ComPtr<ID3D11PixelShader>  m_maskPS, m_blurPS, m_compPS;
//ComPtr<ID3D11InputLayout>  m_maskLayout;
//ComPtr<ID3D11Buffer>       m_vb, m_frameCB, m_blurCB, m_compCB;
//ComPtr<ID3D11SamplerState> m_sampler;
//ComPtr<ID3D11BlendState>   m_additive;
//ComPtr<ID3D11RasterizerState> m_raster;
//ComPtr<ID3D11DepthStencilState> m_noDepth;
//
//std::vector<Target> m_targets;
//std::vector<Vertex> m_vertices;
//UINT m_w = 0, m_h = 0;
//bool m_ok = false, m_depthValid = false;
//float m_scale = 1.f;
//ImVec4 m_accent = ImVec4(0.55f, 0.86f, 1.f, 1.f);
//
//// ---------------------------------------------------------------- helpers
//
//ComPtr<ID3DBlob> compile(const char* src, const char* entry, const char* profile) {
//    ComPtr<ID3DBlob> blob, err;
//    if (FAILED(D3DCompile(src, std::strlen(src), nullptr, nullptr, nullptr,
//                          entry, profile, D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &blob, &err))) {
//        if (err) OutputDebugStringA(static_cast<const char*>(err->GetBufferPointer()));
//        return nullptr;
//    }
//    return blob;
//}
//
//template <typename T>
//bool make_shader(const char* src, const char* entry, const char* profile,
//                 ComPtr<ID3D11DeviceChild>* /*unused*/, ComPtr<T>* out) {
//    auto blob = compile(src, entry, profile);
//    return blob && SUCCEEDED(m_dev->CreateVertexShader(blob->GetBufferPointer(),
//                                                       blob->GetBufferSize(), nullptr,
//                                                       reinterpret_cast<ID3D11VertexShader**>(out->GetAddressOf())));
//}
//
//void release_sized() {
//    m_mask.Reset(); m_ping.Reset(); m_pong.Reset(); m_backdrop.Reset();
//    m_maskRtv.Reset(); m_pingRtv.Reset(); m_pongRtv.Reset();
//    m_pingSrv.Reset(); m_pongSrv.Reset(); m_backdropSrv.Reset();
//    m_w = m_h = 0;
//}
//
//bool make_sized(UINT w, UINT h) {
//    release_sized();
//    D3D11_TEXTURE2D_DESC td{};
//    td.Width = w; td.Height = h; td.MipLevels = 1; td.ArraySize = 1;
//    td.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
//    td.SampleDesc.Count = 1; td.Usage = D3D11_USAGE_DEFAULT;
//    td.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
//
//    auto make_pair = [&](ComPtr<ID3D11Texture2D>& tex, ComPtr<ID3D11RenderTargetView>& rtv,
//                         ComPtr<ID3D11ShaderResourceView>& srv) -> bool {
//        if (FAILED(m_dev->CreateTexture2D(&td, nullptr, &tex))) return false;
//        if (rtv && FAILED(m_dev->CreateRenderTargetView(tex.Get(), nullptr, &rtv))) return false;
//        if (srv && FAILED(m_dev->CreateShaderResourceView(tex.Get(), nullptr, &srv))) return false;
//        return true;
//    };
//
//    td.BindFlags = D3D11_BIND_RENDER_TARGET;
//    if (!make_pair(m_mask, m_maskRtv, {})) return false;
//
//    td.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
//    if (!make_pair(m_ping, m_pingRtv, m_pingSrv)) return false;
//    if (!make_pair(m_pong, m_pongRtv, m_pongSrv)) return false;
//
//    td.BindFlags = D3D11_BIND_SHADER_RESOURCE;
//    if (!make_pair(m_backdrop, {}, m_backdropSrv)) return false;
//
//    m_w = w; m_h = h;
//    return true;
//}
//
//void save(ID3D11DeviceContext* ctx, SavedState& s) {
//    ctx->OMGetRenderTargets(1, &s.rtv, &s.dsv);
//    ctx->VSGetShader(&s.vs, nullptr, nullptr);
//    ctx->PSGetShader(&s.ps, nullptr, nullptr);
//    ctx->IAGetInputLayout(&s.layout);
//    ctx->IAGetVertexBuffers(0, 1, &s.vb, &s.vbStride, &s.vbOffset);
//    ctx->VSGetConstantBuffers(0, 1, &s.cb);
//    ctx->PSGetShaderResources(0, 1, &s.srv);
//    ctx->PSGetSamplers(0, 1, &s.sampler);
//    ctx->OMGetBlendState(&s.blend, s.blendFactor, nullptr);
//    ctx->RSGetState(&s.raster);
//    ctx->OMGetDepthStencilState(&s.depth, &s.stencilRef);
//    ctx->IAGetPrimitiveTopology(&s.topology);
//    UINT count = 1;
//    ctx->RSGetViewports(&count, &s.viewport);
//}
//
//void restore(ID3D11DeviceContext* ctx, SavedState& s) {
//    ctx->OMSetRenderTargets(1, &s.rtv, s.dsv);
//    ctx->VSSetShader(s.vs.Get(), nullptr, 0);
//    ctx->PSSetShader(s.ps.Get(), nullptr, 0);
//    ctx->IASetInputLayout(s.layout.Get());
//    ctx->IASetVertexBuffers(0, 1, &s.vb, &s.vbStride, &s.vbOffset);
//    ctx->VSSetConstantBuffers(0, 1, &s.cb);
//    ctx->PSSetShaderResources(0, 1, &s.srv);
//    ctx->PSSetSamplers(0, 1, &s.sampler);
//    ctx->OMSetBlendState(s.blend.Get(), s.blendFactor, 0xFFFFFFFF);
//    ctx->RSSetState(s.raster.Get());
//    ctx->OMSetDepthStencilState(s.depth.Get(), s.stencilRef);
//    ctx->IASetPrimitiveTopology(s.topology);
//    ctx->RSSetViewports(1, &s.viewport);
//}
//
//void capture_depth(ID3D11DeviceContext* ctx) {
//    if (!m_pendingDsv) return;
//
//    ComPtr<ID3D11Resource> res;
//    m_pendingDsv->GetResource(&res);
//    ComPtr<ID3D11Texture2D> src;
//    res.As(&src);
//    if (!src) { m_pendingDsv.Reset(); return; }
//
//    D3D11_TEXTURE2D_DESC sd{};
//    src->GetDesc(&sd);
//
//    DXGI_FORMAT family = DXGI_FORMAT_UNKNOWN, srvFmt = DXGI_FORMAT_UNKNOWN;
//    switch (sd.Format) {
//    case DXGI_FORMAT_R32G8X24_TYPELESS:
//    case DXGI_FORMAT_D32_FLOAT_S8X24_UINT:
//        family = DXGI_FORMAT_R32G8X24_TYPELESS;
//        srvFmt = DXGI_FORMAT_R32_FLOAT_X8X24_TYPELESS;
//        break;
//    case DXGI_FORMAT_R32_TYPELESS:
//    case DXGI_FORMAT_D32_FLOAT:
//        family = DXGI_FORMAT_R32_TYPELESS;
//        srvFmt = DXGI_FORMAT_R32_FLOAT;
//        break;
//    default:
//        m_pendingDsv.Reset();
//        return;
//    }
//
//    if (!m_depth || m_depth->GetDesc(&sd) == S_OK) {
//        D3D11_TEXTURE2D_DESC have{};
//        if (m_depth) m_depth->GetDesc(&have);
//        if (!m_depth || have.Format != family || have.Width != sd.Width || have.Height != sd.Height) {
//            m_depth.Reset(); m_depthSrv.Reset();
//            D3D11_TEXTURE2D_DESC dd{};
//            dd.Width = sd.Width; dd.Height = sd.Height; dd.MipLevels = 1; dd.ArraySize = 1;
//            dd.Format = family; dd.SampleDesc.Count = 1; dd.Usage = D3D11_USAGE_DEFAULT;
//            dd.BindFlags = D3D11_BIND_SHADER_RESOURCE;
//            if (FAILED(m_dev->CreateTexture2D(&dd, nullptr, &m_depth))) return;
//
//            D3D11_SHADER_RESOURCE_VIEW_DESC sv{};
//            sv.Format = srvFmt; sv.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
//            sv.Texture2D.MipLevels = 1;
//            if (FAILED(m_dev->CreateShaderResourceView(m_depth.Get(), &sv, &m_depthSrv))) return;
//        }
//    }
//
//    if (sd.SampleDesc.Count > 1)
//        ctx->ResolveSubresource(m_depth.Get(), 0, src.Get(), 0, family);
//    else
//        ctx->CopyResource(m_depth.Get(), src.Get());
//
//    m_depthValid = true;
//    m_pendingDsv.Reset();
//}
//
//} // namespace
//
//// ---------------------------------------------------------------- api
//
//bool init(ID3D11Device* device, IDXGISwapChain* swapchain) {
//    if (m_ok) return true;
//    if (!device || !swapchain) return false;
//
//    m_dev = device;
//    m_swap = swapchain;
//    m_dev->GetImmediateContext(&m_ctx);
//
//    auto vs = compile(kFullscreenVS, "main", "vs_5_0");
//    auto mvs = compile(kMaskVS, "main", "vs_5_0");
//    auto mps = compile(kMaskPS, "main", "ps_5_0");
//    auto bps = compile(kBlurPS, "main", "ps_5_0");
//    auto cps = compile(kCompositePS, "main", "ps_5_0");
//    if (!vs || !mvs || !mps || !bps || !cps) return false;
//
//    if (FAILED(m_dev->CreateVertexShader(vs->GetBufferPointer(), vs->GetBufferSize(), nullptr, &m_fsVS))) return false;
//    if (FAILED(m_dev->CreateVertexShader(mvs->GetBufferPointer(), mvs->GetBufferSize(), nullptr, &m_maskVS))) return false;
//    if (FAILED(m_dev->CreatePixelShader(mps->GetBufferPointer(), mps->GetBufferSize(), nullptr, &m_maskPS))) return false;
//    if (FAILED(m_dev->CreatePixelShader(bps->GetBufferPointer(), bps->GetBufferSize(), nullptr, &m_blurPS))) return false;
//    if (FAILED(m_dev->CreatePixelShader(cps->GetBufferPointer(), cps->GetBufferSize(), nullptr, &m_compPS))) return false;
//
//    const D3D11_INPUT_ELEMENT_DESC elems[] = {
//        { "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0 }
//    };
//    if (FAILED(m_dev->CreateInputLayout(elems, 1, mvs->GetBufferPointer(), mvs->GetBufferSize(), &m_maskLayout)))
//        return false;
//
//    D3D11_BUFFER_DESC bd{};
//    bd.Usage = D3D11_USAGE_DYNAMIC;
//    bd.BindFlags = D3D11_BIND_VERTEX_BUFFER;
//    bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
//    bd.ByteWidth = sizeof(Vertex) * 6 * kMaxTargets;
//    if (FAILED(m_dev->CreateBuffer(&bd, nullptr, &m_vb))) return false;
//
//    bd.ByteWidth = 16; bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER; bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
//    if (FAILED(m_dev->CreateBuffer(&bd, nullptr, &m_frameCB))) return false;
//    bd.ByteWidth = 16;
//    if (FAILED(m_dev->CreateBuffer(&bd, nullptr, &m_blurCB))) return false;
//    bd.ByteWidth = 48;
//    if (FAILED(m_dev->CreateBuffer(&bd, nullptr, &m_compCB))) return false;
//
//    D3D11_SAMPLER_DESC sd{};
//    sd.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
//    sd.AddressU = sd.AddressV = sd.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
//    sd.ComparisonFunc = D3D11_COMPARISON_NEVER;
//    sd.MaxLOD = D3D11_FLOAT32_MAX;
//    if (FAILED(m_dev->CreateSamplerState(&sd, &m_sampler))) return false;
//
//    D3D11_BLEND_DESC bld{};
//    bld.RenderTarget[0].BlendEnable = TRUE;
//    bld.RenderTarget[0].SrcBlend = D3D11_BLEND_ONE;
//    bld.RenderTarget[0].DestBlend = D3D11_BLEND_ONE;
//    bld.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
//    bld.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
//    bld.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_ONE;
//    bld.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
//    bld.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
//    if (FAILED(m_dev->CreateBlendState(&bld, &m_additive))) return false;
//
//    D3D11_RASTERIZER_DESC rd{};
//    rd.FillMode = D3D11_FILL_SOLID;
//    rd.CullMode = D3D11_CULL_NONE;
//    rd.DepthClipEnable = TRUE;
//    if (FAILED(m_dev->CreateRasterizerState(&rd, &m_raster))) return false;
//
//    D3D11_DEPTH_STENCIL_DESC dsd{};
//    dsd.DepthEnable = FALSE;
//    dsd.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
//    dsd.StencilEnable = FALSE;
//    if (FAILED(m_dev->CreateDepthStencilState(&dsd, &m_noDepth))) return false;
//
//    D3D11_TEXTURE2D_DESC bb{};
//    ComPtr<ID3D11Texture2D> back;
//    if (FAILED(swapchain->GetBuffer(0, __uuidof(ID3D11Texture2D), &back))) return false;
//    back->GetDesc(&bb);
//    m_backbuffer = back;
//    if (FAILED(m_dev->CreateRenderTargetView(back.Get(), nullptr, &m_backRtv))) return false;
//    if (!make_sized(bb.Width, bb.Height)) return false;
//
//    m_ok = true;
//    return true;
//}
//
//void shutdown() {
//    release_sized();
//    m_depth.Reset(); m_depthSrv.Reset(); m_pendingDsv.Reset();
//    m_backRtv.Reset(); m_backbuffer.Reset();
//    m_fsVS.Reset(); m_maskVS.Reset(); m_maskPS.Reset(); m_blurPS.Reset(); m_compPS.Reset();
//    m_maskLayout.Reset(); m_vb.Reset(); m_frameCB.Reset(); m_blurCB.Reset(); m_compCB.Reset();
//    m_sampler.Reset(); m_additive.Reset(); m_raster.Reset(); m_noDepth.Reset();
//    m_dev.Reset(); m_ctx.Reset(); m_swap.Reset();
//    m_ok = m_depthValid = false;
//}
//
//void new_frame() {
//    m_targets.clear();
//    m_vertices.clear();
//    m_depthValid = false;
//}
//
//void on_depth_bound(ID3D11DeviceContext* /*ctx*/, ID3D11DepthStencilView* dsv) {
//    if (!m_ok || !dsv) return;
//
//    D3D11_DEPTH_STENCIL_VIEW_DESC dd{};
//    dsv->GetDesc(&dd);
//    if (dd.ViewDimension != D3D11_DSV_DIMENSION_TEXTURE2D) return;
//
//    ComPtr<ID3D11Resource> res;
//    dsv->GetResource(&res);
//    ComPtr<ID3D11Texture2D> tex;
//    res.As(&tex);
//    if (!tex) return;
//
//    D3D11_TEXTURE2D_DESC td{};
//    tex->GetDesc(&td);
//    if (td.Width < m_w || td.Height < m_h) return;
//
//    m_pendingDsv = dsv;
//}
//
//void submit(const Target& t) {
//    if (!m_ok || m_targets.size() >= kMaxTargets) return;
//    if (t.max.x - t.min.x < 1.f || t.max.y - t.min.y < 1.f) return;
//    if (t.max.x < 0.f || t.max.y < 0.f || t.min.x > (float)m_w || t.min.y > (float)m_h) return;
//    m_targets.push_back(t);
//}
//
//void set_accent(const ImVec4& colour) { m_accent = colour; }
//
//void draw(ID3D11DeviceContext* ctx, IDXGISwapChain* swapchain) {
//    if (!m_ok || !ctx) return;
//
//    // Resize / re-acquire backbuffer when the swapchain changed.
//    D3D11_TEXTURE2D_DESC bb{};
//    ComPtr<ID3D11Texture2D> back;
//    if (FAILED(swapchain->GetBuffer(0, __uuidof(ID3D11Texture2D), &back))) return;
//    back->GetDesc(&bb);
//    if (bb.Width != m_w || bb.Height != m_h || back.Get() != m_backbuffer.Get()) {
//        m_backbuffer = back;
//        m_backRtv.Reset();
//        if (FAILED(m_dev->CreateRenderTargetView(back.Get(), nullptr, &m_backRtv))) return;
//        if (!make_sized(bb.Width, bb.Height)) return;
//    }
//
//    if (studioGlow.enabled) capture_depth(ctx);
//    if (!studioGlow.enabled || !m_depthValid || m_targets.empty()) return;
//
//    const float scale = m_scale > 0.f ? m_scale : 1.f;
//    const float pad = std::ceil(studioGlow.thickness * scale);
//
//    m_vertices.reserve(m_targets.size() * 6);
//    for (const auto& t : m_targets) {
//        const float x0 = t.min.x - pad, x1 = t.max.x + pad;
//        const float y0 = t.min.y - pad, y1 = t.max.y + pad;
//        const float z = t.z01;
//        m_vertices.push_back({ x0, y0, z }); m_vertices.push_back({ x1, y0, z }); m_vertices.push_back({ x1, y1, z });
//        m_vertices.push_back({ x0, y0, z }); m_vertices.push_back({ x1, y1, z }); m_vertices.push_back({ x0, y1, z });
//    }
//
//    SavedState state;
//    save(ctx, state);
//
//    D3D11_MAPPED_SUBRESOURCE map{};
//    if (FAILED(ctx->Map(m_vb.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &map))) { restore(ctx, state); return; }
//    std::memcpy(map.pData, m_vertices.data(), m_vertices.size() * sizeof(Vertex));
//    ctx->Unmap(m_vb.Get(), 0);
//
//    const float frame[4] = { (float)m_w, (float)m_h, 0.f, 0.f };
//    ctx->UpdateSubresource(m_frameCB.Get(), 0, nullptr, frame, 0, 0);
//
//    // Backdrop for the occluded sample.
//    if (studioGlow.alternateSample)
//        ctx->CopyResource(m_backdrop.Get(), m_backbuffer.Get());
//
//    D3D11_VIEWPORT vp{ 0.f, 0.f, (float)m_w, (float)m_h, 0.f, 1.f };
//    ctx->RSSetViewports(1, &vp);
//    ctx->RSSetState(m_raster.Get());
//    ctx->OMSetDepthStencilState(m_noDepth.Get(), 0);
//    ctx->PSSetSamplers(0, 1, &m_sampler);
//
//    // ---- mask
//    ID3D11RenderTargetView* maskRtv = m_maskRtv.Get();
//    ctx->OMSetRenderTargets(1, &maskRtv, nullptr);
//    const float clear[4] = { 0.f, 0.f, 0.f, 0.f };
//    ctx->ClearRenderTargetView(maskRtv, clear);
//
//    ID3D11ShaderResourceView* depthSrv = m_depthSrv.Get();
//    ctx->PSSetShaderResources(0, 1, &depthSrv);
//    ctx->IASetInputLayout(m_maskLayout.Get());
//    ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
//    UINT stride = sizeof(Vertex), offset = 0;
//    ID3D11Buffer* vb = m_vb.Get();
//    ctx->IASetVertexBuffers(0, 1, &vb, &stride, &offset);
//    ctx->VSSetShader(m_maskVS.Get(), nullptr, 0);
//    ID3D11Buffer* frameCB = m_frameCB.Get();
//    ctx->VSSetConstantBuffers(0, 1, &frameCB);
//    ctx->PSSetShader(m_maskPS.Get(), nullptr, 0);
//    ctx->Draw((UINT)m_vertices.size(), 0);
//
//    // ---- separable blur, radius follows the thickness slider
//    ctx->IASetInputLayout(nullptr);
//    ctx->VSSetShader(m_fsVS.Get(), nullptr, 0);
//    ctx->PSSetShader(m_blurPS.Get(), nullptr, 0);
//    ID3D11Buffer* blurCB = m_blurCB.Get();
//    ctx->PSSetConstantBuffers(0, 1, &blurCB);
//
//    const float radius = std::max(1.f, studioGlow.thickness * scale * 0.5f);
//    ID3D11ShaderResourceView* srvs[1];
//
//    const float hdir[4] = { 1.f / (float)m_w, 0.f, radius, 0.f };
//    ctx->UpdateSubresource(m_blurCB.Get(), 0, nullptr, hdir, 0, 0);
//    srvs[0] = m_maskRtv ? nullptr : nullptr; // placeholder, set below
//    // horizontal: mask -> ping
//    {
//        ID3D11RenderTargetView* ping = m_pingRtv.Get();
//        ctx->OMSetRenderTargets(1, &ping, nullptr);
//        ctx->ClearRenderTargetView(ping, clear);
//        // mask has no SRV, so blur from a copy is not possible; mask RT doubles as SRV
//        ctx->PSSetShaderResources(0, 1, &m_maskSrvCached);
//        ctx->Draw(3, 0);
//    }
//
//    const float vdir[4] = { 0.f, 1.f / (float)m_h, radius, 0.f };
//    ctx->UpdateSubresource(m_blurCB.Get(), 0, nullptr, vdir, 0, 0);
//    {
//        ID3D11RenderTargetView* pong = m_pongRtv.Get();
//        ctx->OMSetRenderTargets(1, &pong, nullptr);
//        ctx->ClearRenderTargetView(pong, clear);
//        ID3D11ShaderResourceView* ping = m_pingSrv.Get();
//        ctx->PSSetShaderResources(0, 1, &ping);
//        ctx->Draw(3, 0);
//    }
//
//    // ---- composite over the frame
//    const ImVec4 vis = studioGlow.matchAccent ? m_accent : studioGlow.visible;
//    const ImVec4 occ = studioGlow.matchAccent ? m_accent : studioGlow.occluded;
//
//    auto toLinear = [](float c) { return std::pow(c, 2.2f); };
//    const float comp[12] = {
//        toLinear(vis.x), toLinear(vis.y), toLinear(vis.z), vis.w,
//        toLinear(occ.x), toLinear(occ.y), toLinear(occ.z), occ.w,
//        studioGlow.intensity, studioGlow.alternateSample ? 1.f : 0.f, 0.f, 0.f
//    };
//    ctx->UpdateSubresource(m_compCB.Get(), 0, nullptr, comp, 0, 0);
//
//    ID3D11RenderTargetView* target = m_backRtv.Get();
//    ctx->OMSetRenderTargets(1, &target, nullptr);
//    ctx->OMSetBlendState(m_additive.Get(), nullptr, 0xFFFFFFFF);
//    ctx->PSSetShader(m_compPS.Get(), nullptr, 0);
//    ID3D11Buffer* compCB = m_compCB.Get();
//    ctx->PSSetConstantBuffers(0, 1, &compCB);
//
//    ID3D11ShaderResourceView* pair[2] = { m_pongSrv.Get(),
//                                          studioGlow.alternateSample ? m_backdropSrv.Get() : m_pongSrv.Get() };
//    ctx->PSSetShaderResources(0, 2, pair);
//    ctx->Draw(3, 0);
//
//    ID3D11ShaderResourceView* nullSrvs[2] = { nullptr, nullptr };
//    ctx->PSSetShaderResources(0, 2, nullSrvs);
//    restore(ctx, state);
//}
//
//template <typename W2S>
//bool build_target(const float corners[8][3], W2S&& world_to_screen, Target& out) {
//    float minX = FLT_MAX, minY = FLT_MAX, maxX = -FLT_MAX, maxY = -FLT_MAX, zSum = 0.f;
//    int hits = 0;
//
//    for (int i = 0; i < 8; ++i) {
//        float sx, sy, z01;
//        if (!world_to_screen(corners[i], sx, sy, z01)) continue;
//        minX = std::min(minX, sx); minY = std::min(minY, sy);
//        maxX = std::max(maxX, sx); maxY = std::max(maxY, sy);
//        zSum += z01; ++hits;
//    }
//    if (hits < 2) return false;
//
//    out.min = ImVec2(minX, minY);
//    out.max = ImVec2(maxX, maxY);
//    out.z01 = zSum / (float)hits;
//    return true;
//}
//
//} // namespace glow