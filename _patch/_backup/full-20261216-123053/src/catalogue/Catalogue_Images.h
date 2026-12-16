#pragma once
#include "imgui.h"
#include <string>
namespace catalogue_images {
struct Texture {
    ImTextureID id = ImTextureID();
    float width = 0, height = 0;
};
enum class CharacterMap { Colour, Diffuse, Specular, Rim };
struct TextureRequest {
    const char* source; // Local UTF-8 path, or HTTPS URL for a custom loader.
    bool alphaMask;    // Keep alpha, replace RGB with white for Chams tinting.
    bool trimTransparent; // Crop catalogue margins; preserve character canvas.
    CharacterMap characterMap = CharacterMap::Colour;
};
typedef Texture (*TextureLoader)(const TextureRequest&, void* userData);
// The host owns returned textures and must keep them alive through rendering.
void SetTextureLoader(TextureLoader loader, void* userData);
// Call before the first Render. Also sets CS2_CATALOGUE_DIR for this process.
void SetAssetRoot(const char* directory);
ImTextureID Get(const char* httpsUrl);
bool GetSize(const char* httpsUrl, float* width, float* height);
ImTextureID GetLocalPreview();
ImTextureID GetESPPreview();
ImTextureID GetESPPreviewMask();
ImTextureID GetVisualsCharacter();
ImTextureID GetVisualsCharacterMask();
ImTextureID GetVisualsCharacterMap(CharacterMap map);
// True only when all 36 fixed-canvas PNG frames exist on disk.
bool HasVisualsRotationFrames();
ImTextureID GetVisualsRotationFrame(int frame);
ImTextureID GetVisualsRotationMask(int frame);
ImTextureID GetMenuHeader();
ImTextureID GetProfileAvatar(); // Optional local, user-supplied profile-avatar.png.
const std::string& GetProfileDisplayName(); // Optional local public Steam persona name.
bool RefreshProfileAvatar(); // Reload only a changed local image; preserve old image on failure.
void Shutdown();
}
