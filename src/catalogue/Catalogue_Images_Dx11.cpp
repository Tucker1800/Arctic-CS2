#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "src/catalogue/Catalogue_Images.h"
#include "src/catalogue/CharacterMaterialMaps.hpp"
#include "src/catalogue/Catalogue_Images_Dx11.h"
#include <windows.h>
#include <d3d11.h>
#include <wincodec.h>
#include <wrl/client.h>
#include <algorithm>
#include <vector>
#include <string>
#include <limits>
#include "src/catalogue/Catalogue_Downloads.h"
#pragma comment(lib,"d3d11.lib")
#pragma comment(lib,"windowscodecs.lib")
#pragma comment(lib,"ole32.lib")
namespace {
using Microsoft::WRL::ComPtr;
ComPtr<ID3D11Device> device;
ComPtr<IWICImagingFactory> factory;
std::vector<ComPtr<ID3D11ShaderResourceView>> views;
bool ownsCOM=false;
catalogue_downloads::Cache downloadCache;
std::wstring wide(const char* path){
    const int n=MultiByteToWideChar(CP_UTF8,0,path,-1,nullptr,0);
    if(n<=0)return std::wstring();
    std::wstring result(n,L'\0');MultiByteToWideChar(CP_UTF8,0,path,-1,&result[0],n);result.resize(n-1);return result;
}
catalogue_images::Texture LoadWIC(const catalogue_images::TextureRequest& request,void*){
    catalogue_images::Texture result;
    if(!device || !factory)return result;
    const std::string source=request.source;
    const std::wstring path=source.rfind("https://",0)==0
        ? downloadCache.resolve(source) : wide(request.source);
    if(path.empty())return result;
    // Missing HTTPS thumbnails queue in the background and appear on later frames.
    if(GetFileAttributesW(path.c_str())==INVALID_FILE_ATTRIBUTES)return result;
    ComPtr<IWICBitmapDecoder> decoder;
    if(FAILED(factory->CreateDecoderFromFilename(path.c_str(),nullptr,GENERIC_READ,WICDecodeMetadataCacheOnLoad,&decoder)))return result;
    ComPtr<IWICBitmapFrameDecode> frame;if(FAILED(decoder->GetFrame(0,&frame)))return result;
    UINT width=0,height=0;if(FAILED(frame->GetSize(&width,&height)) || !width || !height || width>4096 || height>4096)return result;
    ComPtr<IWICFormatConverter> converter;if(FAILED(factory->CreateFormatConverter(&converter)))return result;
    if(FAILED(converter->Initialize(frame.Get(),GUID_WICPixelFormat32bppRGBA,WICBitmapDitherTypeNone,nullptr,0,WICBitmapPaletteTypeCustom)))return result;
    std::vector<unsigned char> rgba(size_t(width)*height*4);
    if(FAILED(converter->CopyPixels(nullptr,width*4,static_cast<UINT>(rgba.size()),rgba.data())))return result;
    if(request.trimTransparent){
        UINT left=width,top=height,right=0,bottom=0;
        for(UINT y=0;y<height;y++)for(UINT x=0;x<width;x++)if(rgba[(size_t(y)*width+x)*4+3]>12){left=std::min(left,x);top=std::min(top,y);right=std::max(right,x);bottom=std::max(bottom,y);}
        if(left<=right && top<=bottom){
            UINT cw=right-left+1,ch=bottom-top+1;std::vector<unsigned char> cropped(size_t(cw)*ch*4);
            for(UINT y=0;y<ch;y++)std::copy_n(rgba.data()+(size_t(y+top)*width+left)*4,size_t(cw)*4,cropped.data()+size_t(y)*cw*4);
            rgba.swap(cropped);width=cw;height=ch;
        }
    }
    if(request.alphaMask)for(size_t i=0;i<size_t(width)*height;i++)rgba[i*4]=rgba[i*4+1]=rgba[i*4+2]=255;
    catalogue_images::BuildCharacterMap(rgba, width, height, request.characterMap);
    D3D11_TEXTURE2D_DESC desc={};desc.Width=width;desc.Height=height;desc.MipLevels=1;desc.ArraySize=1;
    desc.Format=DXGI_FORMAT_R8G8B8A8_UNORM;desc.SampleDesc.Count=1;desc.Usage=D3D11_USAGE_IMMUTABLE;desc.BindFlags=D3D11_BIND_SHADER_RESOURCE;
    D3D11_SUBRESOURCE_DATA data={};data.pSysMem=rgba.data();data.SysMemPitch=width*4;
    ComPtr<ID3D11Texture2D> texture;if(FAILED(device->CreateTexture2D(&desc,&data,&texture)))return result;
    ComPtr<ID3D11ShaderResourceView> view;if(FAILED(device->CreateShaderResourceView(texture.Get(),nullptr,&view)))return result;
    result.id=(ImTextureID)(intptr_t)view.Get();result.width=float(width);result.height=float(height);views.push_back(view);return result;
}
}
namespace catalogue_images {
bool InitializeDX11(ID3D11Device* hostDevice,const char* assetRoot){
    if(!hostDevice)return false;
    ShutdownDX11();
    const HRESULT hr=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
    if(FAILED(hr) && hr!=RPC_E_CHANGED_MODE)return false;ownsCOM=SUCCEEDED(hr);
    device=hostDevice;
    if(FAILED(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(factory.GetAddressOf())))){ShutdownDX11();return false;}
    downloadCache.start();SetAssetRoot(assetRoot);SetTextureLoader(LoadWIC,nullptr);return true;
}
void ShutdownDX11(){downloadCache.stop();Shutdown();views.clear();factory.Reset();device.Reset();if(ownsCOM){CoUninitialize();ownsCOM=false;}}
}
#endif
