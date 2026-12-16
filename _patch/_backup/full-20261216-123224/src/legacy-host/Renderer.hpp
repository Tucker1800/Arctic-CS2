#pragma once
#include <windows.h>
#include <d3d11.h>
#include <dxgi1_2.h>
#include <string>
namespace Renderer {
extern ID3D11Device* gDevice;
extern ID3D11DeviceContext* gContext;
extern IDXGISwapChain1* gSwapChain;
extern ID3D11RenderTargetView* gRenderTarget;
bool InitializeD3D(HWND);
void ShutdownD3D();
bool CreateRenderTarget();
void ReleaseRenderTarget();
bool SaveMenuScreenshot(std::wstring&);
}
