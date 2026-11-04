#pragma once
struct ID3D11Device;
namespace catalogue_images {
// Call after the host creates its D3D11 device, on the rendering thread.
bool InitializeDX11(ID3D11Device* device,const char* assetRoot=".");
// Call after the last UI render and before releasing the D3D11 device.
void ShutdownDX11();
}
