#pragma once
#include "Mannequin.h"
#include <d3d11.h>
#include <d3dcompiler.h>
#include <wrl/client.h>
#include <cstring>
#include <stdexcept>
#include <string>

namespace form {
using Microsoft::WRL::ComPtr;
inline void check(HRESULT hr) {
    if (FAILED(hr))
        throw std::runtime_error("Direct3D error " + std::to_string(hr));
}

// A dedicated render pass in this standalone demo's own D3D11 context.
// Draw before binding the swap-chain target and rendering the ImGui draw data.
class StudioTexture {
    ComPtr<ID3D11VertexShader> vs;
    ComPtr<ID3D11PixelShader> ps;
    ComPtr<ID3D11InputLayout> layout;
    ComPtr<ID3D11Buffer> vb, ib;
    ComPtr<ID3D11RasterizerState> raster;
    ComPtr<ID3D11Texture2D> color, resolved;
    ComPtr<ID3D11RenderTargetView> target;
    ComPtr<ID3D11ShaderResourceView> image;
    ComPtr<ID3D11DepthStencilView> depth;
    UINT width = 0, height = 0, samples = 1;
    static constexpr DXGI_FORMAT rgba = DXGI_FORMAT_R8G8B8A8_UNORM;
    static constexpr DXGI_FORMAT zfmt = DXGI_FORMAT_D24_UNORM_S8_UINT;
    void init(ID3D11Device *d) {
        const char *code = R"(
            struct V { float3 pos:POSITION; float3 n:NORMAL; float3 c:COLOR; };
            struct P { float4 pos:SV_POSITION; float3 n:NORMAL; float3 c:COLOR; };
            P vertex(V v){ P p; p.pos=float4(v.pos,1); p.n=v.n; p.c=v.c; return p; }
            float4 pixel(P p):SV_TARGET {
                float3 n=normalize(p.n);
                float3 key=normalize(float3(-.65,.8,.67));
                float light=.40 + .68*saturate(dot(n,key)) + .14*saturate(n.y);
                float3 c=p.c*light;
                float rim=pow(1-saturate(n.z),3);
                c+=float3(.8,.88,1)*pow(saturate(dot(n,normalize(key+float3(0,0,1)))),35)*.19;
                c+=rim*lerp(float3(.27,.38,.53),float3(.88,.04,.27),saturate(n.x))*.75;
                if(p.c.r>.95 && p.c.g<.1)c=p.c;
                return float4(c,1);
            }
        )";
        auto compile = [&](const char *entry, const char *stage) {
            ComPtr<ID3DBlob> result, error;
            HRESULT hr = D3DCompile(code, strlen(code), nullptr, nullptr, nullptr, entry, stage, 0, 0,
                                    &result, &error);
            if (FAILED(hr) && error)
                throw std::runtime_error((const char *)error->GetBufferPointer());
            check(hr);
            return result;
        };
        auto v = compile("vertex", "vs_4_0"), p = compile("pixel", "ps_4_0");
        check(d->CreateVertexShader(v->GetBufferPointer(), v->GetBufferSize(), nullptr, &vs));
        check(d->CreatePixelShader(p->GetBufferPointer(), p->GetBufferSize(), nullptr, &ps));
        constexpr auto f = DXGI_FORMAT_R32G32B32_FLOAT;
        D3D11_INPUT_ELEMENT_DESC elements[] = {{"POSITION", 0, f, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0},
                                               {"NORMAL", 0, f, 0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0},
                                               {"COLOR", 0, f, 0, 24, D3D11_INPUT_PER_VERTEX_DATA, 0}};
        check(d->CreateInputLayout(elements, 3, v->GetBufferPointer(), v->GetBufferSize(), &layout));
        D3D11_RASTERIZER_DESC rs = {};
        rs.FillMode = D3D11_FILL_SOLID;
        rs.CullMode = D3D11_CULL_NONE;
        rs.DepthClipEnable = TRUE;
        rs.MultisampleEnable = TRUE;
        check(d->CreateRasterizerState(&rs, &raster));
        UINT a = 0, b = 0;
        if (SUCCEEDED(d->CheckMultisampleQualityLevels(rgba, 4, &a)) &&
            SUCCEEDED(d->CheckMultisampleQualityLevels(zfmt, 4, &b)) && a && b)
            samples = 4;
    }
    void resize(ID3D11Device *d, UINT w, UINT h) {
        if (w == width && h == height)
            return;
        depth.Reset();
        image.Reset();
        target.Reset();
        resolved.Reset();
        color.Reset();
        D3D11_TEXTURE2D_DESC td = {};
        td.Width = w;
        td.Height = h;
        td.MipLevels = td.ArraySize = 1;
        td.SampleDesc.Count = samples;
        td.Format = rgba;
        td.BindFlags = D3D11_BIND_RENDER_TARGET;
        check(d->CreateTexture2D(&td, nullptr, &color));
        check(d->CreateRenderTargetView(color.Get(), nullptr, &target));
        td.Format = zfmt;
        td.BindFlags = D3D11_BIND_DEPTH_STENCIL;
        ComPtr<ID3D11Texture2D> ds;
        check(d->CreateTexture2D(&td, nullptr, &ds));
        check(d->CreateDepthStencilView(ds.Get(), nullptr, &depth));
        td.SampleDesc.Count = 1;
        td.Format = rgba;
        td.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        check(d->CreateTexture2D(&td, nullptr, &resolved));
        check(d->CreateShaderResourceView(resolved.Get(), nullptr, &image));
        width = w;
        height = h;
    }
    static void upload(ID3D11Device *d, ID3D11DeviceContext *ctx, ComPtr<ID3D11Buffer> &buffer, UINT type,
                       const void *data, UINT bytes) {
        D3D11_BUFFER_DESC desc = {};
        if (buffer)
            buffer->GetDesc(&desc);
        if (desc.ByteWidth < bytes) {
            desc.ByteWidth = bytes;
            desc.BindFlags = type;
            desc.Usage = D3D11_USAGE_DYNAMIC;
            desc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
            check(d->CreateBuffer(&desc, nullptr, buffer.ReleaseAndGetAddressOf()));
        }
        D3D11_MAPPED_SUBRESOURCE map = {};
        check(ctx->Map(buffer.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &map));
        std::memcpy(map.pData, data, bytes);
        ctx->Unmap(buffer.Get(), 0);
    }
    Mannequin mesh;

  public:
    std::array<V, 3> pins{}; // normalized coordinates in the display image
    ID3D11ShaderResourceView *render(ID3D11Device *d, ID3D11DeviceContext *ctx, UINT w, UINT h,
                                     const View &view, Motion motion, float time) {
        if (!vs)
            init(d);
        resize(d, w, h);
        mesh.build(motion, time);
        float aspect = float(w) / h;
        V origin = view.camera({});
        for (auto &v : mesh.vertices) {
            v.pos = view.clip(v.pos, aspect);
            v.normal = view.camera(v.normal) - origin;
        }
        for (size_t i = 0; i < pins.size(); i++) {
            auto p = view.clip(mesh.anchors[i], aspect);
            pins[i] = {.5f + .5f * p.x, .5f - .5f * p.y, p.z};
        }
        upload(d, ctx, vb, D3D11_BIND_VERTEX_BUFFER, mesh.vertices.data(),
               UINT(mesh.vertices.size() * sizeof(Vertex)));
        upload(d, ctx, ib, D3D11_BIND_INDEX_BUFFER, mesh.indices.data(),
               UINT(mesh.indices.size() * sizeof(unsigned)));
        const float clear[] = {0, 0, 0, 0};
        ctx->ClearRenderTargetView(target.Get(), clear);
        ctx->ClearDepthStencilView(depth.Get(), D3D11_CLEAR_DEPTH, 1, 0);
        ctx->OMSetRenderTargets(1, target.GetAddressOf(), depth.Get());
        ctx->OMSetDepthStencilState(nullptr, 0);
        ctx->OMSetBlendState(nullptr, nullptr, ~0u);
        ctx->RSSetState(raster.Get());
        D3D11_VIEWPORT viewport = {0, 0, float(w), float(h), 0, 1};
        ctx->RSSetViewports(1, &viewport);
        UINT stride = sizeof(Vertex), offset = 0;
        ctx->IASetInputLayout(layout.Get());
        ctx->IASetVertexBuffers(0, 1, vb.GetAddressOf(), &stride, &offset);
        ctx->IASetIndexBuffer(ib.Get(), DXGI_FORMAT_R32_UINT, 0);
        ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        ctx->VSSetShader(vs.Get(), nullptr, 0);
        ctx->PSSetShader(ps.Get(), nullptr, 0);
        ctx->DrawIndexed(UINT(mesh.indices.size()), 0, 0);
        ctx->OMSetRenderTargets(0, nullptr, nullptr);
        if (samples > 1)
            ctx->ResolveSubresource(resolved.Get(), 0, color.Get(), 0, rgba);
        else
            ctx->CopyResource(resolved.Get(), color.Get());
        return image.Get();
    }
};
} // namespace form
