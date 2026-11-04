#include "src/catalogue/Catalogue_Images.h"
#include <cassert>
#include <string>
#include <cstdio>
int calls=0;bool mask=false,trim=false;std::string source;
catalogue_images::Texture fake(const catalogue_images::TextureRequest& request,void*){
    ++calls;mask=request.alphaMask;trim=request.trimTransparent;source=request.source;
    catalogue_images::Texture result;result.id=ImTextureID(calls);result.width=128;result.height=64;return result;
}
int main(){
    using namespace catalogue_images;
    assert(GetESPPreview()==ImTextureID());SetAssetRoot("outputs/Arctic-UI-Base");SetTextureLoader(fake,nullptr);
    assert(GetESPPreview()!=ImTextureID());assert(!mask && !trim && source.find("esp-world-items.png")!=std::string::npos);
    assert(calls==1);GetESPPreview();assert(calls==1);
    GetESPPreviewMask();assert(calls==2 && mask && !trim);
    const char* url="https://example.invalid/unused-mock.png";Get(url);assert(!mask && trim && source==url);
    float w=0,h=0;assert(GetSize(url,&w,&h) && w==128 && h==64);Get(url);assert(calls==3);
    Shutdown();assert(GetESPPreview()==ImTextureID());std::puts("PASS: portable texture bridge cache, asset root, image size, mask and trim flags");
}
