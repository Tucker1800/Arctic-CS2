#include <windows.h>
#include <d3d11.h>
#include <dxgi.h>
#include <wincodec.h>
#include <wrl/client.h>
#include <filesystem>
#include <algorithm>
#include <cmath>
#include <string>
#include <vector>
#include "CArcticMenu.hpp"
bool SaveInternalScreenshot(IDXGISwapChain* gSwapChain, ID3D11Device* gDevice, ID3D11DeviceContext* gContext, std::wstring& savedPath) {
    if (!gSwapChain || !gDevice || !gContext) return false;
    using Microsoft::WRL::ComPtr;
    ComPtr<ID3D11Texture2D> backBuffer;
    if (FAILED(gSwapChain->GetBuffer(0, IID_PPV_ARGS(backBuffer.GetAddressOf()))))
        return false;
    D3D11_TEXTURE2D_DESC desc{};
    backBuffer->GetDesc(&desc);
    if (!desc.Width || !desc.Height || desc.SampleDesc.Count != 1 ||
        (desc.Format != DXGI_FORMAT_B8G8R8A8_UNORM && desc.Format != DXGI_FORMAT_R8G8B8A8_UNORM && desc.Format != DXGI_FORMAT_B8G8R8A8_UNORM_SRGB && desc.Format != DXGI_FORMAT_R8G8B8A8_UNORM_SRGB)) return false;
    desc.Usage = D3D11_USAGE_STAGING;
    desc.BindFlags = 0;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    desc.MiscFlags = 0;
    ComPtr<ID3D11Texture2D> staging;
    if (FAILED(gDevice->CreateTexture2D(&desc, nullptr, staging.GetAddressOf())))
        return false;
    // The caller restores host outputs before capture.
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
            const bool bgra = desc.Format==DXGI_FORMAT_B8G8R8A8_UNORM || desc.Format==DXGI_FORMAT_B8G8R8A8_UNORM_SRGB;
            dst[x*3]=src[x*4+(bgra?0:2)]; dst[x*3+1]=src[x*4+1]; dst[x*3+2]=src[x*4+(bgra?2:0)];
        }
    }
    gContext->Unmap(staging.Get(), 0);

    wchar_t exe[MAX_PATH]{};
    HMODULE thisModule=nullptr;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
        reinterpret_cast<LPCWSTR>(&SaveInternalScreenshot), &thisModule) ||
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


