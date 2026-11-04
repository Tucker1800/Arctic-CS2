#pragma once
#include <string>
// NOSENSE/Spectral.win material presets, adapted under the supplied MIT licence.
// See Licenses/NOSENSE-MIT.txt. Native creation remains in our existing adapter.
namespace chams_presets {
inline constexpr int Count=12;
inline constexpr char electric[] = R"#(<!-- kv3 encoding:text:version{e21c7f3c-8a33-41c5-9977-a76d3a32aa0d}
            format:generic:version{7412167c-06e9-4698-aff2-e63eb59037e7} -->
            {
                shader = "csgo_complex.vfx"

                F_SELF_ILLUM = 1
                F_RENDER_BACKFACES = 1
                F_TRANSLUCENT = 1

                g_vColorTint = [0.0, 0.0, 0.0]
                g_flModelTintAmount = 1.0
                g_flOpacityScale = 0.8

                g_flSelfIllumBrightness = 3.0
                g_flSelfIllumScale = 1.5
                g_vSelfIllumTint = [0.4, 0.7, 1.0]
                g_flSelfIllumAlbedoFactor = 0.3
                g_vSelfIllumScrollSpeed = [0.15, 0.1]

                g_vTexCoordScrollSpeed = [0.03, 0.02]
                g_vTexCoordScale = [2.0, 2.0]

                g_bFogEnabled = 0

                g_tColor = resource:"materials/dev/primary_white_color_tga_21186c76.vtex"
                g_tNormal = resource:"materials/default/default_normal_tga_7652cb.vtex"
                g_tSelfIllumMask = resource:"materials/particle/electrical/electrical_cracks.vtex"
                g_tAmbientOcclusion = resource:"materials/default/default_mask_tga_fde710a5.vtex"
                g_tTintMask = resource:"materials/default/default_mask_tga_fde710a5.vtex"
            })#";
inline constexpr char liquid[] = R"#(<!-- kv3 encoding:text:version{e21c7f3c-8a33-41c5-9977-a76d3a32aa0d}
            format:generic:version{7412167c-06e9-4698-aff2-e63eb59037e7} -->
            {
                shader = "csgo_complex.vfx"

                F_SELF_ILLUM = 1
                F_RENDER_BACKFACES = 1
                F_TRANSLUCENT = 1

                g_vColorTint = [0.0, 0.0, 0.0]
                g_flModelTintAmount = 1.0
                g_flOpacityScale = 0.8

                g_flSelfIllumBrightness = 3.0
                g_flSelfIllumScale = 1.5
                g_vSelfIllumTint = [0.4, 0.7, 1.0]
                g_flSelfIllumAlbedoFactor = 0.3
                g_vSelfIllumScrollSpeed = [0.05, 0.03]

                g_vTexCoordScrollSpeed = [0.01, 0.005]

                g_bFogEnabled = 0

                g_tColor = resource:"materials/dev/primary_white_color_tga_21186c76.vtex"
                g_tNormal = resource:"materials/default/default_normal_tga_7652cb.vtex"
                g_tSelfIllumMask = resource:"materials/dev/water_waves.vtex"
                g_tAmbientOcclusion = resource:"materials/default/default_mask_tga_fde710a5.vtex"
                g_tTintMask = resource:"materials/default/default_mask_tga_fde710a5.vtex"
            })#";
inline constexpr char liquid_ignorez[] = R"#(<!-- kv3 encoding:text:version{e21c7f3c-8a33-41c5-9977-a76d3a32aa0d}
            format:generic:version{7412167c-06e9-4698-aff2-e63eb59037e7} -->
            {
                shader = "csgo_complex.vfx"

                F_SELF_ILLUM = 1
                F_RENDER_BACKFACES = 1
                F_TRANSLUCENT = 1
                F_DISABLE_Z_BUFFERING = 1

                g_vColorTint = [1.0, 1.0, 1.0]
                g_flModelTintAmount = 1.0
                g_flOpacityScale = 0.8

                g_flSelfIllumBrightness = 3.0
                g_flSelfIllumScale = 1.5
                g_vSelfIllumTint = [0.4, 0.7, 1.0]
                g_flSelfIllumAlbedoFactor = 0.3
                g_vSelfIllumScrollSpeed = [0.05, 0.03]

                g_vTexCoordScrollSpeed = [0.01, 0.005]

                g_bFogEnabled = 0

                g_tColor = resource:"materials/dev/primary_white_color_tga_21186c76.vtex"
                g_tNormal = resource:"materials/default/default_normal_tga_7652cb.vtex"
                g_tSelfIllumMask = resource:"materials/dev/water_waves.vtex"
                g_tAmbientOcclusion = resource:"materials/default/default_mask_tga_fde710a5.vtex"
                g_tTintMask = resource:"materials/default/default_mask_tga_fde710a5.vtex"
            })#";
inline constexpr char metallic[] = R"#(<!-- kv3 encoding:text:version{e21c7f3c-8a33-41c5-9977-a76d3a32aa0d}
            format:generic:version{7412167c-06e9-4698-aff2-e63eb59037e7} -->
            {
                shader = "csgo_character.vfx"

                F_IRIDESCENCE = 1
                F_CLOTH_SHADING = 1
                F_RENDER_BACKFACES = 1
                F_DISABLE_Z_PREPASS = 1
                F_TRANSLUCENT = 1
                F_ADDITIVE_BLEND = 1

                g_vColorTint = [1.0, 1.0, 1.0]
                g_flModelTintAmount = 1.0
                g_flOpacityScale = 1.0

                g_vTexCoordScrollSpeed = [0.05, 0.02]
                g_vTexCoordScale = [1.2, 1.2]

                g_flIridescentStrength = 2.0
                g_flIridescentFresnelStrength = 15.0
                g_flIridescentHueShift = 0.5

                g_flSheenScale = 10.0
                g_flSheenTintColor = [1.0, 1.0, 1.0]

                g_fContrast = 0.5
                g_fBrightness = 1.5
                g_fSaturation = 1.5

                g_flAmbientOcclusionMasking = 0.0
                g_bFogEnabled = 0

                g_tColor = resource:"materials/dev/primary_white_color_tga_21186c76.vtex"
                g_tNormal = resource:"materials/dev/water_waves.vtex"
                g_tMetalness = resource:"materials/dev/water_waves.vtex"
                g_tAmbientOcclusion = resource:"materials/default/default_mask_tga_fde710a5.vtex"
                g_tIridescentThickness_Mask = resource:"materials/dev/primary_white_color_tga_21186c76.vtex"
            })#";
inline constexpr char matte[] = R"#(<!-- kv3 encoding:text:version{e21c7f3c-8a33-41c5-9977-a76d3a32aa0d}
            format:generic:version{7412167c-06e9-4698-aff2-e63eb59037e7} -->
            {
                shader = "generic.vfx"

                g_vColorTint = [1.0, 1.0, 1.0, 1.0]

                g_tColor = resource:"materials/dev/primary_white_color_tga_21186c76.vtex"
                g_tNormal = resource:"materials/default/default_normal_tga_7652cb.vtex"
            })#";
inline constexpr char matte_ignorez[] = R"#(<!-- kv3 encoding:text:version{e21c7f3c-8a33-41c5-9977-a76d3a32aa0d}
            format:generic:version{7412167c-06e9-4698-aff2-e63eb59037e7} -->
            {
                shader = "generic.vfx"

                g_vColorTint = [1.0, 1.0, 1.0, 1.0]

                g_tColor = resource:"materials/dev/primary_white_color_tga_21186c76.vtex"
                g_tNormal = resource:"materials/default/default_normal_tga_7652cb.vtex"
            })#";
inline constexpr char flat[] = R"#(<!-- kv3 encoding:text:version{e21c7f3c-8a33-41c5-9977-a76d3a32aa0d}
            format:generic:version{7412167c-06e9-4698-aff2-e63eb59037e7} -->
            {
                shader = "csgo_unlitgeneric.vfx"

                F_RENDER_BACKFACES = 0
                F_DISABLE_Z_BUFFERING = 0
                F_PAINT_VERTEX_COLORS = 1
                F_TRANSLUCENT = 1
                F_BLEND_MODE = 1

                g_vColorTint = [1.0, 1.0, 1.0, 1.0]

                g_tColor = resource:"materials/dev/primary_white_color_tga_21186c76.vtex"
                g_tNormal = resource:"materials/default/default_normal_tga_7652cb.vtex"
            })#";
inline constexpr char flat_ignorez[] = R"#(<!-- kv3 encoding:text:version{e21c7f3c-8a33-41c5-9977-a76d3a32aa0d}
            format:generic:version{7412167c-06e9-4698-aff2-e63eb59037e7} -->
            {
                shader = "csgo_unlitgeneric.vfx"

                F_RENDER_BACKFACES = 0
                F_DISABLE_Z_BUFFERING = 1
                F_DISABLE_Z_WRITE = 1
                F_PAINT_VERTEX_COLORS = 1
                F_TRANSLUCENT = 1
                F_BLEND_MODE = 1

                g_vColorTint = [1.0, 1.0, 1.0, 1.0]

                g_tColor = resource:"materials/dev/primary_white_color_tga_21186c76.vtex"
                g_tNormal = resource:"materials/default/default_normal_tga_7652cb.vtex"
            })#";
inline constexpr char bloom[] = R"#(<!-- kv3 encoding:text:version{e21c7f3c-8a33-41c5-9977-a76d3a32aa0d}
            format:generic:version{7412167c-06e9-4698-aff2-e63eb59037e7} -->
            {
                shader = "solidcolor.vfx"

                F_DISABLE_Z_WRITE = 0

                g_vColorTint = [8.0, 8.0, 8.0]
            })#";
inline constexpr char bloom_ignorez[] = R"#(<!-- kv3 encoding:text:version{e21c7f3c-8a33-41c5-9977-a76d3a32aa0d}
            format:generic:version{7412167c-06e9-4698-aff2-e63eb59037e7} -->
            {
                shader = "solidcolor.vfx"

                F_IGNOREZ = 1
                F_DISABLE_Z_WRITE = 1

                g_vColorTint = [5.0, 5.0, 5.0]
            })#";
inline constexpr char outlines[] = R"#(<!-- kv3 encoding:text:version{e21c7f3c-8a33-41c5-9977-a76d3a32aa0d}
            format:generic:version{7412167c-06e9-4698-aff2-e63eb59037e7} -->
            {
                shader = "csgo_effects.vfx"

                F_ADDITIVE_BLEND = 1
                F_BLEND_MODE = 1
                F_TRANSLUCENT = 1

                g_vColorTint = [1.0, 1.0, 1.0, 0.0]
                g_flOpacityScale = 0.45
                g_flFresnelExponent = 0.75
                g_flFresnelFalloff = 1.0
                g_flFresnelMax = 0.0
                g_flFresnelMin = 1.0
                g_flColorBoost = 2.25
                g_flToolsVisCubemapReflectionRoughness = 1.0
                g_flBeginMixingRoughness = 1.0

                g_tColor = resource:"materials/default/default_mask_tga_fde710a5.vtex"
                g_tMask1 = resource:"materials/default/default_mask_tga_fde710a5.vtex"
                g_tMask2 = resource:"materials/default/default_mask_tga_fde710a5.vtex"
                g_tMask3 = resource:"materials/default/default_mask_tga_fde710a5.vtex"
                g_tSceneDepth = resource:"materials/default/default_mask_tga_fde710a5.vtex"
            })#";
inline constexpr char outlines_ignorez[] = R"#(<!-- kv3 encoding:text:version{e21c7f3c-8a33-41c5-9977-a76d3a32aa0d}
            format:generic:version{7412167c-06e9-4698-aff2-e63eb59037e7} -->
            {
                shader = "csgo_effects.vfx"

                F_ADDITIVE_BLEND = 1
                F_BLEND_MODE = 1
                F_TRANSLUCENT = 1
                F_DISABLE_Z_BUFFERING = 1
                F_DISABLE_Z_WRITE = 1

                g_vColorTint = [1.0, 1.0, 1.0, 0.0]
                g_flOpacityScale = 0.45
                g_flFresnelExponent = 0.75
                g_flFresnelFalloff = 1.0
                g_flFresnelMax = 0.0
                g_flFresnelMin = 1.0
                g_flColorBoost = 2.25
                g_flToolsVisCubemapReflectionRoughness = 1.0
                g_flBeginMixingRoughness = 1.0

                g_tColor = resource:"materials/default/default_mask_tga_fde710a5.vtex"
                g_tMask1 = resource:"materials/default/default_mask_tga_fde710a5.vtex"
                g_tMask2 = resource:"materials/default/default_mask_tga_fde710a5.vtex"
                g_tMask3 = resource:"materials/default/default_mask_tga_fde710a5.vtex"
                g_tSceneDepth = resource:"materials/default/default_mask_tga_fde710a5.vtex"
            })#";
inline constexpr char glow[] = R"#(<!-- kv3 encoding:text:version{e21c7f3c-8a33-41c5-9977-a76d3a32aa0d}
            format:generic:version{7412167c-06e9-4698-aff2-e63eb59037e7} -->
            {
                shader = "csgo_effects.vfx"

                F_ADDITIVE_BLEND = 1
                F_BLEND_MODE = 1
                F_TRANSLUCENT = 1
                F_IGNOREZ = 0
                F_DISABLE_Z_BUFFERING = 0
                F_RENDER_BACKFACES = 0

                g_vColorTint = [1.0, 1.0, 1.0, 1.0]
                g_flFresnelExponent = 1.5
                g_flFresnelFalloff = 5.0
                g_flFresnelMax = 0.0
                g_flFresnelMin = 1.0
                g_flColorBoost = 20.0
                g_flOpacityScale = 0.6

                g_tColor = resource:"materials/dev/primary_white_color_tga_21186c76.vtex"
                g_tMask1 = resource:"materials/default/default_mask_tga_344101f8.vtex"
                g_tMask2 = resource:"materials/default/default_mask_tga_344101f8.vtex"
                g_tMask3 = resource:"materials/default/default_mask_tga_344101f8.vtex"
            })#";
inline constexpr char glow_ignorez[] = R"#(<!-- kv3 encoding:text:version{e21c7f3c-8a33-41c5-9977-a76d3a32aa0d}
            format:generic:version{7412167c-06e9-4698-aff2-e63eb59037e7} -->
            {
                shader = "csgo_effects.vfx"

                F_ADDITIVE_BLEND = 1
                F_BLEND_MODE = 1
                F_TRANSLUCENT = 1
                F_IGNOREZ = 1
                F_DISABLE_Z_BUFFERING = 1
                F_DISABLE_Z_WRITE = 1
                F_RENDER_BACKFACES = 0

                g_vColorTint = [1.0, 1.0, 1.0, 1.0]
                g_flFresnelExponent = 1.5
                g_flFresnelFalloff = 5.0
                g_flFresnelMax = 0.0
                g_flFresnelMin = 1.0
                g_flColorBoost = 20.0
                g_flOpacityScale = 0.6

                g_tColor = resource:"materials/dev/primary_white_color_tga_21186c76.vtex"
                g_tMask1 = resource:"materials/default/default_mask_tga_344101f8.vtex"
                g_tMask2 = resource:"materials/default/default_mask_tga_344101f8.vtex"
                g_tMask3 = resource:"materials/default/default_mask_tga_344101f8.vtex"
            })#";
inline constexpr char hologram[] = R"#(<!-- kv3 encoding:text:version{e21c7f3c-8a33-41c5-9977-a76d3a32aa0d}
            format:generic:version{7412167c-06e9-4698-aff2-e63eb59037e7} -->
            {
                shader = "csgo_complex.vfx"

                F_SELF_ILLUM = 1
                F_RENDER_BACKFACES = 1
                F_TRANSLUCENT = 1

                g_vColorTint = [0.0, 0.0, 0.0]
                g_flModelTintAmount = 1.0
                g_flOpacityScale = 0.6

                g_flSelfIllumBrightness = 4.5
                g_flSelfIllumScale = 2.0
                g_vSelfIllumTint = [0.45, 0.85, 1.0]
                g_flSelfIllumAlbedoFactor = 0.55
                g_vSelfIllumScrollSpeed = [0.0, 0.35]

                g_vTexCoordScale = [0.75, 9.0]

                g_bFogEnabled = 0

                g_tColor = resource:"materials/dev/primary_white_color_tga_21186c76.vtex"
                g_tNormal = resource:"materials/default/default_normal_tga_7652cb.vtex"
                g_tSelfIllumMask = resource:"materials/dev/water_waves.vtex"
                g_tAmbientOcclusion = resource:"materials/default/default_mask_tga_fde710a5.vtex"
                g_tTintMask = resource:"materials/default/default_mask_tga_fde710a5.vtex"
            })#";
inline constexpr char hologram_ignorez[] = R"#(<!-- kv3 encoding:text:version{e21c7f3c-8a33-41c5-9977-a76d3a32aa0d}
            format:generic:version{7412167c-06e9-4698-aff2-e63eb59037e7} -->
            {
                shader = "csgo_complex.vfx"

                F_SELF_ILLUM = 1
                F_RENDER_BACKFACES = 1
                F_TRANSLUCENT = 1
                F_DISABLE_Z_BUFFERING = 1

                g_vColorTint = [0.0, 0.0, 0.0]
                g_flModelTintAmount = 1.0
                g_flOpacityScale = 0.6

                g_flSelfIllumBrightness = 4.5
                g_flSelfIllumScale = 2.0
                g_vSelfIllumTint = [0.45, 0.85, 1.0]
                g_flSelfIllumAlbedoFactor = 0.55
                g_vSelfIllumScrollSpeed = [0.0, 0.35]

                g_vTexCoordScale = [0.75, 9.0]

                g_bFogEnabled = 0

                g_tColor = resource:"materials/dev/primary_white_color_tga_21186c76.vtex"
                g_tNormal = resource:"materials/default/default_normal_tga_7652cb.vtex"
                g_tSelfIllumMask = resource:"materials/dev/water_waves.vtex"
                g_tAmbientOcclusion = resource:"materials/default/default_mask_tga_fde710a5.vtex"
                g_tTintMask = resource:"materials/default/default_mask_tga_fde710a5.vtex"
            })#";
inline constexpr char distortion[] = R"#(<!-- kv3 encoding:text:version{e21c7f3c-8a33-41c5-9977-a76d3a32aa0d}
            format:generic:version{7412167c-06e9-4698-aff2-e63eb59037e7} -->
            {
                shader = "csgo_effects.vfx"

                F_ADDITIVE_BLEND = 1
                F_BLEND_MODE = 1
                F_TRANSLUCENT = 1
                F_RENDER_BACKFACES = 1

                g_vColorTint = [1.0, 1.0, 1.0, 1.0]
                g_flOpacityScale = 0.85
                g_flFresnelExponent = 1.25
                g_flFresnelFalloff = 2.25
                g_flFresnelMax = 0.32
                g_flFresnelMin = 1.0
                g_flColorBoost = 14.0
                g_vTexCoordScrollSpeed = [0.24, 0.17]
                g_vTexCoordScale = [2.75, 2.75]
                g_flToolsVisCubemapReflectionRoughness = 1.0
                g_flBeginMixingRoughness = 1.0

                g_tColor = resource:"materials/dev/water_waves.vtex"
                g_tMask1 = resource:"materials/dev/water_waves.vtex"
                g_tMask2 = resource:"materials/default/default_mask_tga_344101f8.vtex"
                g_tMask3 = resource:"materials/default/default_mask_tga_344101f8.vtex"
                g_tSceneDepth = resource:"materials/default/default_mask_tga_fde710a5.vtex"
            })#";
inline constexpr char distortion_ignorez[] = R"#(<!-- kv3 encoding:text:version{e21c7f3c-8a33-41c5-9977-a76d3a32aa0d}
            format:generic:version{7412167c-06e9-4698-aff2-e63eb59037e7} -->
            {
                shader = "csgo_effects.vfx"

                F_ADDITIVE_BLEND = 1
                F_BLEND_MODE = 1
                F_TRANSLUCENT = 1
                F_RENDER_BACKFACES = 1
                F_DISABLE_Z_BUFFERING = 1
                F_DISABLE_Z_WRITE = 1

                g_vColorTint = [1.0, 1.0, 1.0, 1.0]
                g_flOpacityScale = 0.85
                g_flFresnelExponent = 1.25
                g_flFresnelFalloff = 2.25
                g_flFresnelMax = 0.32
                g_flFresnelMin = 1.0
                g_flColorBoost = 14.0
                g_vTexCoordScrollSpeed = [0.24, 0.17]
                g_vTexCoordScale = [2.75, 2.75]
                g_flToolsVisCubemapReflectionRoughness = 1.0
                g_flBeginMixingRoughness = 1.0

                g_tColor = resource:"materials/dev/water_waves.vtex"
                g_tMask1 = resource:"materials/dev/water_waves.vtex"
                g_tMask2 = resource:"materials/default/default_mask_tga_344101f8.vtex"
                g_tMask3 = resource:"materials/default/default_mask_tga_344101f8.vtex"
                g_tSceneDepth = resource:"materials/default/default_mask_tga_fde710a5.vtex"
            })#";
inline constexpr char pearl[] = R"#(<!-- kv3 encoding:text:version{e21c7f3c-8a33-41c5-9977-a76d3a32aa0d}
            format:generic:version{7412167c-06e9-4698-aff2-e63eb59037e7} -->
            {
                shader = "csgo_character.vfx"

                F_IRIDESCENCE = 1
                F_CLOTH_SHADING = 1
                F_RENDER_BACKFACES = 1
                F_DISABLE_Z_PREPASS = 1

                g_vColorTint = [1.0, 1.0, 1.0]
                g_flModelTintAmount = 1.0
                g_flOpacityScale = 1.0

                g_vTexCoordScale = [1.0, 1.0]

                g_flIridescentStrength = 3.5
                g_flIridescentFresnelStrength = 4.0
                g_flIridescentHueShift = 1.0

                g_flSheenScale = 6.0
                g_flSheenTintColor = [1.0, 1.0, 1.0]

                g_fContrast = 0.35
                g_fBrightness = 1.25
                g_fSaturation = 1.6

                g_flAmbientOcclusionMasking = 0.0
                g_bFogEnabled = 0

                g_tColor = resource:"materials/dev/primary_white_color_tga_21186c76.vtex"
                g_tNormal = resource:"materials/default/default_normal_tga_7652cb.vtex"
                g_tMetalness = resource:"materials/default/default_mask_tga_344101f8.vtex"
                g_tAmbientOcclusion = resource:"materials/default/default_mask_tga_fde710a5.vtex"
                g_tIridescentThickness_Mask = resource:"materials/dev/primary_white_color_tga_21186c76.vtex"
            })#";
inline std::string Source(int style,bool hidden) {
 const char* visible[]={liquid,metallic,matte,bloom,outlines,electric,distortion,hologram,pearl};
 const char* depth[]={liquid_ignorez,metallic,matte_ignorez,bloom_ignorez,outlines_ignorez,electric,distortion_ignorez,hologram_ignorez,pearl};
 if(style<4 || style>Count)return {};
 std::string source=hidden?depth[style-4]:visible[style-4];
 for(const char* flag:{"F_DISABLE_Z_BUFFERING","F_DISABLE_Z_WRITE","F_IGNOREZ"}) {
  const auto found=source.find(flag);
  if(found!=std::string::npos){const auto equal=source.find('=',found);const auto value=source.find_first_not_of(" \t",equal+1);if(value!=std::string::npos && (source[value]=='0'||source[value]=='1'))source[value]=hidden?'1':'0';}
  else {const auto header=source.find("-->");const auto body=source.find('{',header==std::string::npos?0:header+3);if(body!=std::string::npos)source.insert(body+1,"\n"+std::string(flag)+(hidden?" = 1\n":" = 0\n"));}
 }
 return source;
}
}
