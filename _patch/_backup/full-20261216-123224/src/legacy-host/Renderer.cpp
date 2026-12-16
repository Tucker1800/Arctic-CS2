// External window-tracking UI overlay. No CS2 SDK, process handles,
// memory reads, hooks, injected code, or Windows service interaction.
// Works best with CS2 set to borderless/windowed mode.
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <d3d11.h>
#include <dxgi1_2.h>
#include <dcomp.h>
#include <algorithm>
#include <cmath>
#include <cwctype>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <string>
#include <vector>
#include <wincodec.h>
#include <wrl/client.h>

#include "imgui.h"
#include "imgui_impl_win32.h"
#include "imgui_impl_dx11.h"
#include "src/menu/CArcticMenu.hpp"

#include "src/legacy-host/Renderer.hpp"
namespace Renderer {
ID3D11Device* gDevice = nullptr;
ID3D11DeviceContext* gContext = nullptr;
IDXGISwapChain1* gSwapChain = nullptr;
IDCompositionDevice* gCompositionDevice = nullptr;
IDCompositionTarget* gCompositionTarget = nullptr;
IDCompositionVisual* gCompositionVisual = nullptr;
ID3D11RenderTargetView* gRenderTarget = nullptr;
void ReleaseRenderTarget() {
    if (gRenderTarget) { gRenderTarget->Release(); gRenderTarget = nullptr; }
}

bool CreateRenderTarget() {
    if (!gSwapChain) return false;
    ID3D11Texture2D* backBuffer = nullptr;
    if (FAILED(gSwapChain->GetBuffer(0, IID_PPV_ARGS(&backBuffer)))) return false;
    const HRESULT hr = gDevice->CreateRenderTargetView(backBuffer, nullptr, &gRenderTarget);
    backBuffer->Release();
    return SUCCEEDED(hr);
}

void ShutdownD3D() {
    ReleaseRenderTarget();
    if (gContext) gContext->ClearState();
    if (gCompositionVisual) {
        gCompositionVisual->SetContent(nullptr);
        gCompositionVisual->Release();
        gCompositionVisual = nullptr;
    }
    if (gCompositionTarget) { gCompositionTarget->Release(); gCompositionTarget = nullptr; }
    if (gCompositionDevice) {
        gCompositionDevice->Commit();
        gCompositionDevice->Release();
        gCompositionDevice = nullptr;
    }
    if (gSwapChain) { gSwapChain->Release(); gSwapChain = nullptr; }
    if (gContext) { gContext->Release(); gContext = nullptr; }
    if (gDevice) { gDevice->Release(); gDevice = nullptr; }
}

// Real per-pixel-alpha composition: avoids the dark fringe from LWA_COLORKEY.
// CS2 is NOT accessed; this simply renders this app's own transparent window.
bool InitializeD3D(HWND overlay) {
    const D3D_FEATURE_LEVEL levels[] = {D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_0};
    D3D_FEATURE_LEVEL chosen{};
    if (FAILED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE,
        nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, levels,
        ARRAYSIZE(levels), D3D11_SDK_VERSION, &gDevice, &chosen, &gContext)))
        return false;

    using Microsoft::WRL::ComPtr;
    ComPtr<IDXGIDevice> dxgiDevice;
    ComPtr<IDXGIAdapter> adapter;
    ComPtr<IDXGIFactory2> factory;
    if (FAILED(gDevice->QueryInterface(IID_PPV_ARGS(dxgiDevice.GetAddressOf()))) ||
        FAILED(dxgiDevice->GetAdapter(adapter.GetAddressOf())) ||
        FAILED(adapter->GetParent(IID_PPV_ARGS(factory.GetAddressOf()))))
        return false;

    // Limit frames queued by this device so the compositor is less likely to
    // display an old overlay frame. Keep the default if DXGI cannot set it.
    ComPtr<IDXGIDevice1> latencyDevice;
    if (SUCCEEDED(dxgiDevice.As(&latencyDevice)))
        latencyDevice->SetMaximumFrameLatency(1);

    RECT client{};
    if (!GetClientRect(overlay, &client)) return false;
    const LONG width = client.right - client.left;
    const LONG height = client.bottom - client.top;
    if (width <= 0 || height <= 0) return false;

    DXGI_SWAP_CHAIN_DESC1 desc{};
    desc.Width = static_cast<UINT>(width);
    desc.Height = static_cast<UINT>(height);
    desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    desc.BufferCount = 2;
    desc.SampleDesc.Count = 1;
    desc.Scaling = DXGI_SCALING_STRETCH;
    desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
    desc.AlphaMode = DXGI_ALPHA_MODE_PREMULTIPLIED;
    if (FAILED(factory->CreateSwapChainForComposition(gDevice, &desc, nullptr, &gSwapChain)))
        return false;

    if (FAILED(DCompositionCreateDevice(dxgiDevice.Get(),
        IID_PPV_ARGS(&gCompositionDevice))) ||
        FAILED(gCompositionDevice->CreateTargetForHwnd(overlay, TRUE, &gCompositionTarget)) ||
        FAILED(gCompositionDevice->CreateVisual(&gCompositionVisual)) ||
        FAILED(gCompositionVisual->SetContent(gSwapChain)) ||
        FAILED(gCompositionTarget->SetRoot(gCompositionVisual)) ||
        FAILED(gCompositionDevice->Commit()))
        return false;

    return CreateRenderTarget();
}

// Save the UI's own DirectX 11 backbuffer to PNG. This works independently of
// Steam screenshots, CS2, the desktop capture API, and the Windows compositor.
// The premultiplied BGRA frame is composited onto a slate PNG background.
bool SaveMenuScreenshot(std::wstring& savedPath) {
    if (!gSwapChain || !gDevice || !gContext) return false;
    using Microsoft::WRL::ComPtr;
    ComPtr<ID3D11Texture2D> backBuffer;
    if (FAILED(gSwapChain->GetBuffer(0, IID_PPV_ARGS(backBuffer.GetAddressOf()))))
        return false;
    D3D11_TEXTURE2D_DESC desc{};
    backBuffer->GetDesc(&desc);
    if (!desc.Width || !desc.Height || desc.SampleDesc.Count != 1 ||
        desc.Format != DXGI_FORMAT_B8G8R8A8_UNORM) return false;
    desc.Usage = D3D11_USAGE_STAGING;
    desc.BindFlags = 0;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    desc.MiscFlags = 0;
    ComPtr<ID3D11Texture2D> staging;
    if (FAILED(gDevice->CreateTexture2D(&desc, nullptr, staging.GetAddressOf())))
        return false;
    // Unbind the render target after ImGui finishes drawing this frame.
    gContext->OMSetRenderTargets(0, nullptr, nullptr);
    gContext->CopyResource(staging.Get(), backBuffer.Get());
    D3D11_MAPPED_SUBRESOURCE mapped{};
    if (FAILED(gContext->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &mapped)))
        return false;
    // Crop exactly to the panel bounds, without the old 20px border.
    ArcticMenuBounds bounds{};
    int left = 0, top = 0;
    UINT width = desc.Width, height = desc.Height;
    if (GetArcticMenuBounds(bounds)) {
        left = std::clamp(static_cast<int>(bounds.x), 0, static_cast<int>(desc.Width));
        top = std::clamp(static_cast<int>(bounds.y), 0, static_cast<int>(desc.Height));
        const int right = std::clamp(static_cast<int>(std::ceil(bounds.x + bounds.width)),
            left, static_cast<int>(desc.Width));
        const int bottom = std::clamp(static_cast<int>(std::ceil(bounds.y + bounds.height)),
            top, static_cast<int>(desc.Height));
        width = static_cast<UINT>(right - left);
        height = static_cast<UINT>(bottom - top);
    }
    if (!width || !height) {
        gContext->Unmap(staging.Get(), 0);
        return false;
    }
    const size_t stride = static_cast<size_t>(width) * 3;
    std::vector<BYTE> pixels(stride * height);
    for (UINT y = 0; y < height; ++y) {
        const auto* src = static_cast<const BYTE*>(mapped.pData) +
            static_cast<size_t>(y + top) * mapped.RowPitch + static_cast<size_t>(left) * 4;
        BYTE* dst = pixels.data() + static_cast<size_t>(y) * stride;
        for (UINT x = 0; x < width; ++x) {
            // DirectComposition uses premultiplied BGRA. Reconstruct the captured
            // menu over a slate background rather than adding black pixels.
            const BYTE b = src[x * 4], g = src[x * 4 + 1];
            const BYTE r = src[x * 4 + 2], a = src[x * 4 + 3];
            const int inverse = 255 - static_cast<int>(a);
            dst[x * 3] = static_cast<BYTE>(std::min(255, int(b) + 27 * inverse / 255));
            dst[x * 3 + 1] = static_cast<BYTE>(std::min(255, int(g) + 16 * inverse / 255));
            dst[x * 3 + 2] = static_cast<BYTE>(std::min(255, int(r) + 12 * inverse / 255));
        }
    }
    gContext->Unmap(staging.Get(), 0);

    wchar_t exe[MAX_PATH]{};
    HMODULE thisModule=nullptr;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
        reinterpret_cast<LPCWSTR>(&SaveMenuScreenshot), &thisModule) ||
        !GetModuleFileNameW(thisModule, exe, MAX_PATH)) return false;
    const std::filesystem::path directory =
        std::filesystem::path(exe).parent_path() / L"Screenshots";
    std::error_code ec;
    std::filesystem::create_directories(directory, ec);
    if (ec) return false;
    SYSTEMTIME now{};
    GetLocalTime(&now);
    wchar_t name[100]{};
    swprintf_s(name, L"Arctic-%04u%02u%02u-%02u%02u%02u-%03u.png",
        now.wYear, now.wMonth, now.wDay, now.wHour, now.wMinute,
        now.wSecond, now.wMilliseconds);
    const std::filesystem::path file = directory / name;
    const HRESULT init = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    if (FAILED(init) && init != RPC_E_CHANGED_MODE) return false;
    bool success = false;
    do {
        ComPtr<IWICImagingFactory> factory;
        ComPtr<IWICStream> stream;
        ComPtr<IWICBitmapEncoder> encoder;
        ComPtr<IWICBitmapFrameEncode> frame;
        if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr,
            CLSCTX_INPROC_SERVER, IID_PPV_ARGS(factory.GetAddressOf())))) break;
        if (FAILED(factory->CreateStream(stream.GetAddressOf()))) break;
        if (FAILED(stream->InitializeFromFilename(file.c_str(), GENERIC_WRITE))) break;
        if (FAILED(factory->CreateEncoder(GUID_ContainerFormatPng, nullptr,
            encoder.GetAddressOf()))) break;
        if (FAILED(encoder->Initialize(stream.Get(), WICBitmapEncoderNoCache))) break;
        if (FAILED(encoder->CreateNewFrame(frame.GetAddressOf(), nullptr))) break;
        if (FAILED(frame->Initialize(nullptr))) break;
        if (FAILED(frame->SetSize(width, height))) break;
        WICPixelFormatGUID format = GUID_WICPixelFormat24bppBGR;
        if (FAILED(frame->SetPixelFormat(&format)) ||
            !IsEqualGUID(format, GUID_WICPixelFormat24bppBGR)) break;
        if (FAILED(frame->WritePixels(height, static_cast<UINT>(stride),
            static_cast<UINT>(pixels.size()), pixels.data()))) break;
        if (FAILED(frame->Commit()) || FAILED(encoder->Commit())) break;
        savedPath = file.wstring();
        success = true;
    } while (false);
    if (SUCCEEDED(init)) CoUninitialize();
    if (!success) std::filesystem::remove(file, ec);
    return success;
}

}
