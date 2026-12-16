#include "src/catalogue/Catalogue_Images.h"
#include <map>
#include <string>
#include <fstream>
#include <cstdio>
#include <cstdlib>
#include <cstdint>
#include <filesystem>
namespace {
catalogue_images::TextureLoader loader = nullptr;
void* loaderData = nullptr;
std::string root = ".";
std::map<std::string,catalogue_images::Texture> textures;
bool profileAvatarAttempted = false;
bool profileNameAttempted = false;
std::string profileDisplayName;
std::filesystem::file_time_type profileAvatarWriteTime{};
std::string join(const char* path) { return root+"/"+path; }
std::string cachedFile(const char* url) {
    uint64_t hash=14695981039346656037ull;
    for(const unsigned char* p=reinterpret_cast<const unsigned char*>(url);*p;++p) hash=(hash^*p)*1099511628211ull;
    char name[32];std::snprintf(name,sizeof(name),"%016llx.image",static_cast<unsigned long long>(hash));
    return join("assets/catalogue-cache/")+name;
}
ImTextureID load(const std::string& key,const std::string& source,bool mask,bool trim, catalogue_images::CharacterMap map = catalogue_images::CharacterMap::Colour) {
    const auto it=textures.find(key);
    if(it!=textures.end()) return it->second.id;
    if(!loader) return ImTextureID();
    const catalogue_images::TextureRequest request={source.c_str(),mask,trim,map};
    const auto texture=loader(request,loaderData);
    if(texture.id!=ImTextureID() && texture.width>0 && texture.height>0) textures[key]=texture;
    return texture.id;
}
}
namespace catalogue_images {
void SetTextureLoader(TextureLoader callback,void* userData) {textures.clear();profileAvatarAttempted=false;loader=callback;loaderData=userData;}
void SetAssetRoot(const char* directory) {
    root=directory && *directory?directory:".";textures.clear();profileAvatarAttempted=false;
    profileNameAttempted=false;profileDisplayName.clear();
    const std::string folder=join("catalogue");
#ifdef _WIN32
    _putenv_s("CS2_CATALOGUE_DIR",folder.c_str());
#else
    setenv("CS2_CATALOGUE_DIR",folder.c_str(),1);
#endif
}
ImTextureID Get(const char* url) {
    if(!url || !*url) return ImTextureID();
    std::string source=cachedFile(url);
    std::ifstream probe(source,std::ios::binary);
    static int logged=0;
    if(!probe) source=url;
    return load(url,source,false,true);
}
bool GetSize(const char* url,float* width,float* height) {
    if(width)*width=1;if(height)*height=1;
    const auto it=textures.find(url?url:"");if(it==textures.end())return false;
    if(width)*width=it->second.width;if(height)*height=it->second.height;return true;
}
ImTextureID GetLocalPreview(){return load("studio",join("assets/esp-courtyard.png"),false,false);}
ImTextureID GetESPPreview(){return load("world-items",join("assets/esp-world-items.png"),false,false);}
ImTextureID GetESPPreviewMask(){return load("character-mask",join("assets/esp-tactical-scene.png"),true,false);}
// The Visuals preview is deliberately independent from the World scene.
// WIC trims transparent borders so the uploaded character fills the card.
ImTextureID GetVisualsCharacter(){return load("visuals-character",join("assets/esp-character-cutout-v4.png"),false,true);}
ImTextureID GetVisualsCharacterMask(){return load("visuals-character-mask",join("assets/esp-character-cutout-v4.png"),true,true);}

ImTextureID GetVisualsCharacterMap(CharacterMap map) {
    const char* key = map == CharacterMap::Diffuse ? "visuals-character-diffuse" :
                      map == CharacterMap::Specular ? "visuals-character-specular" : "visuals-character-rim";
    if (map == CharacterMap::Colour) return GetVisualsCharacter();
    return load(key, join("assets/esp-character-cutout-v4.png"), false, true, map);
}

// Each angle is independently loaded and cached by the existing WIC/DX11 loader.
// Every PNG should share a fixed transparent canvas and character alignment.
static std::string rotationPath(int frame) {
    char filename[96];
    std::snprintf(filename,sizeof(filename),"assets/character-turntable/character_%02d.png",frame);
    return join(filename);
}
bool HasVisualsRotationFrames() {
    for(int i=0;i<36;++i) {
        std::error_code ec;
        if(!std::filesystem::is_regular_file(rotationPath(i),ec))return false;
    }
    return true;
}
ImTextureID GetVisualsRotationFrame(int frame) {
    if(frame<0 || frame>=36)return ImTextureID{};
    char key[48];std::snprintf(key,sizeof(key),"character-rotation-%02d",frame);
    return load(key,rotationPath(frame),false,false);
}
ImTextureID GetVisualsRotationMask(int frame) {
    if(frame<0 || frame>=36)return ImTextureID{};
    char key[48];std::snprintf(key,sizeof(key),"character-rotation-mask-%02d",frame);
    return load(key,rotationPath(frame),true,false);
}

ImTextureID GetMenuHeader() {
    return load("header-navy",join("assets/menu/arctic_navy_header_background.png"),false,false);
}

bool RefreshProfileAvatar() {
    constexpr const char* key = "local-profile-avatar";
    if (!loader) return false;
    profileAvatarAttempted = true;
    const auto path = join("assets/profile-avatar.png");
    std::error_code ec;
    if (!std::filesystem::is_regular_file(path, ec) || ec) return false;
    const auto modified = std::filesystem::last_write_time(path, ec);
    if (ec) return false;
    const auto found = textures.find(key);
    if (found != textures.end() && modified == profileAvatarWriteTime) return true;
    const TextureRequest request{path.c_str(), false, false};
    const auto texture = loader(request, loaderData);
    if (texture.id == ImTextureID{} || texture.width <= 0.f || texture.height <= 0.f) return false;
    textures[key] = texture;
    profileAvatarWriteTime = modified;
    return true;
}

ImTextureID GetProfileAvatar() {
    constexpr const char* key = "local-profile-avatar";
    if (!profileAvatarAttempted && loader) RefreshProfileAvatar();
    const auto found = textures.find(key);
    return found == textures.end() ? ImTextureID{} : found->second.id;
}

const std::string& GetProfileDisplayName() {
    if (!profileNameAttempted) {
        profileNameAttempted = true;
        std::ifstream in(join("assets/profile-name.txt"),std::ios::binary);
        char buffer[513]{};
        in.read(buffer,512);
        profileDisplayName.assign(buffer,static_cast<size_t>(in.gcount()));
        const auto lineEnd = profileDisplayName.find_first_of("\r\n");
        if (lineEnd != std::string::npos) profileDisplayName.resize(lineEnd);
        if (profileDisplayName.compare(0,3,"\xEF\xBB\xBF")==0) profileDisplayName.erase(0,3);
        // Keep the public display name on one line; strip ASCII control bytes.
        for (char& ch : profileDisplayName)
            if (static_cast<unsigned char>(ch)<32 || ch==127) ch=' ';
        if (profileDisplayName.find_first_not_of(' ')==std::string::npos) profileDisplayName.clear();
    }
    return profileDisplayName;
}
void Shutdown(){textures.clear();profileAvatarAttempted=false;profileNameAttempted=false;profileDisplayName.clear();loader=nullptr;loaderData=nullptr;}
}
