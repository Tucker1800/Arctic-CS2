#include "EmbeddedAssets.hpp"
#include "Catalogue_Data.h"
#include "Catalogue_Images.h"
#include "Catalogue_Images_Dx11.h"
#include <d3d11.h>
#include <wrl/client.h>
#include <cassert>
#include <cstdio>
#include <set>

int main() {
    // This executable links the same resource payload as the DLL and runs from
    // a directory containing no external assets or catalogue files.
    _putenv_s("CS2_CATALOGUE_DIR", "missing-catalogue");
    cs2_catalogue::Data data;
    if(!data.Load()) {std::printf("Catalogue load failed: %s\n",data.status.c_str()); return 1;}
    assert(!data.weapons.empty() && !data.skins.empty());
    assert(embedded_assets::Find("Fonts/Ubuntu-Regular.ttf"));
    assert(embedded_assets::Find("Fonts/Ubuntu-Bold.ttf"));
    assert(!embedded_assets::Find("assets/not-present.png"));
    Microsoft::WRL::ComPtr<ID3D11Device> device;
    assert(SUCCEEDED(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,0,
        nullptr,0,D3D11_SDK_VERSION,&device,nullptr,nullptr)));
    assert(catalogue_images::InitializeDX11(device.Get(),"missing-root"));
    assert(catalogue_images::GetESPPreview());
    assert(catalogue_images::GetESPPreviewMask());
    assert(catalogue_images::GetLocalPreview());
    assert(catalogue_images::GetMenuHeader());
    std::set<std::string> urls;
    for(const auto& weapon:data.weapons) if(!weapon.image.empty()) urls.insert(weapon.image);
    for(const auto& skin:data.skins) if(!skin.image.empty()) urls.insert(skin.image);
    for(const auto& url:urls) {
        if(!catalogue_images::Get(url.c_str())) {
            std::printf("FAIL: missing thumbnail %s\n",url.c_str()); return 1;
        }
        float width=0,height=0;
        assert(catalogue_images::GetSize(url.c_str(),&width,&height));
        assert(width<=256 && height<=256);
    }
    assert(!catalogue_images::Get("https://example.invalid/uncached.png"));
    catalogue_images::ShutdownDX11();
    assert(catalogue_images::InitializeDX11(device.Get(),"another-missing-root"));
    assert(catalogue_images::GetESPPreview());
    catalogue_images::ShutdownDX11();
    std::printf("PASS: embedded catalogue, fonts, previews, %zu thumbnails and texture recovery without asset folders\n",urls.size());
}
