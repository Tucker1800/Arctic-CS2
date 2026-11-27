cmake_minimum_required(VERSION 3.20)
project(Arctic_CS2_Internal LANGUAGES C CXX RC)
set(ARCTIC_TAG "" CACHE STRING "Build tag; empty means random per configure")
include(cmake/rotate.cmake)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_DEBUG_INFORMATION_FORMAT "$<$<CONFIG:Release>:ProgramDatabase>")
set(CMAKE_SHARED_LINKER_FLAGS_RELEASE "${CMAKE_SHARED_LINKER_FLAGS_RELEASE} /DEBUG")
option(ARCTIC_DIAGNOSTIC_NO_GSI "Diagnostic build: omit GSI server startup and config export" OFF)

# /MT: the image then carries no msvcp140 / ucrtbase imports at all.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
set(CMAKE_INTERPROCEDURAL_OPTIMIZATION_RELEASE ON)

set(IMGUI third_party/imgui)
add_subdirectory(third_party/minhook)
add_library(ArcticCS2Overlay SHARED
        resolver.cpp
        "${CMAKE_CURRENT_BINARY_DIR}/generated/arctic.def"
        src/menu/VisualEnhancements.hpp
        src/visuals/chams/ChamsMaterials.hpp
        src/aim/AimCore.hpp
        src/grenades/grenade_effects.cpp
        src/grenades/grenade_prediction.cpp
        src/grenades/grenade_collision_mesh.cpp
        src/grenades/grenade_imgui.cpp
        src/resources/CsgoFontResource.rc
        src/movement/BunnyHop.cpp
        src/misc/AutoAccept.cpp
        src/memory/RuntimeOffsets.cpp
        src/visuals/esp/NativeRadar.cpp
        src/visuals/esp/SoundEsp.cpp
        src/runtime/DllMain.cpp
        src/skins/SkinRuntime.cpp
        src/visuals/environment/NightMode.cpp
        third_party/lootline/game_inventory.cpp
        src/visuals/chams/Chams.cpp
        src/runtime/ModuleQuiescence.cpp
        src/runtime/InternalRuntime.cpp
        src/runtime/SdlMenuInput.cpp
        src/runtime/InternalScreenshot.cpp
        src/runtime/HookMemory.cpp
        src/visuals/esp/EspOverlay.cpp
        src/menu/CArcticMenu.cpp
        src/menu/Base_Menu.cpp
        # <glow:auto>
        src/menu/StudioGlowPreview.cpp
        # </glow:auto>
        src/menu/AimProfileRuntime.cpp
        src/settings/Settings.cpp
        src/catalogue/Catalogue_Images.cpp
        src/catalogue/Catalogue_Images_Dx11.cpp
        src/settings/AppConfig.cpp
        src/legacy-host/WindowTracker.cpp
        src/game-state/GameState.cpp
        src/game-state/GsiServer.cpp
        src/game-state/GameStateHud.cpp
        src/resources/OffsetsResource.rc
        ${IMGUI}/imgui.cpp
        ${IMGUI}/imgui_draw.cpp
        ${IMGUI}/imgui_tables.cpp
        ${IMGUI}/imgui_widgets.cpp
        ${IMGUI}/imgui_impl_win32.cpp
        ${IMGUI}/imgui_impl_dx11.cpp
)
set_target_properties(ArcticCS2Overlay PROPERTIES OUTPUT_NAME "Arctic${ARCTIC_TAG}")
target_include_directories(ArcticCS2Overlay PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${IMGUI}
        "${CMAKE_CURRENT_BINARY_DIR}/generated")
target_compile_definitions(ArcticCS2Overlay PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
if(ARCTIC_DIAGNOSTIC_NO_GSI)
 target_compile_definitions(ArcticCS2Overlay PRIVATE ARCTIC_DIAGNOSTIC_NO_GSI)
endif()
set_source_files_properties(src/resources/OffsetsResource.rc PROPERTIES
        INCLUDE_DIRECTORIES "${CMAKE_CURRENT_SOURCE_DIR}/src/resources"
        OBJECT_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/Runtime-Offsets.json")
if(MSVC)
        target_compile_options(ArcticCS2Overlay PRIVATE /guard:cf-
         $<$<CONFIG:Release>:/Gy /Oi>
         /Zc:__cplusplus)
 # /DEBUG:NONE keeps the PDB path out of the image; /Brepro replaces the
 # build timestamp with a hash.
 target_link_options(ArcticCS2Overlay PRIVATE
         $<$<CONFIG:Release>:/Brepro /OPT:REF /OPT:ICF /DEBUG>
         /MANIFEST:NO /GUARD:NO /DYNAMICBASE /HIGHENTROPYVA)
endif()

target_link_libraries(ArcticCS2Overlay PRIVATE minhook winhttp winmm d3d11 dxgi d3dcompiler
        user32 gdi32 imm32 windowscodecs ole32 shell32 uuid dwmapi bcrypt)

foreach(ASSET_DIR assets Fonts catalogue Licenses)
 add_custom_command(TARGET ArcticCS2Overlay POST_BUILD
         COMMAND ${CMAKE_COMMAND} -E copy_directory
         "${CMAKE_CURRENT_SOURCE_DIR}/${ASSET_DIR}"
         "$<TARGET_FILE_DIR:ArcticCS2Overlay>/${ASSET_DIR}")
endforeach()
add_custom_command(TARGET ArcticCS2Overlay POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_CURRENT_SOURCE_DIR}/third_party/minhook/LICENSE.txt"
        "$<TARGET_FILE_DIR:ArcticCS2Overlay>/MINHOOK-LICENSE.txt")
add_custom_command(TARGET ArcticCS2Overlay POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_CURRENT_SOURCE_DIR}/third_party/games8th-reference/LICENSE"
        "$<TARGET_FILE_DIR:ArcticCS2Overlay>/GAMES8TH-REFERENCE-LICENSE.txt")

set(CMAKE_CXX_FLAGS_RELEASE "${CMAKE_CXX_FLAGS_RELEASE} /Zi")
set(CMAKE_EXE_LINKER_FLAGS_RELEASE "${CMAKE_EXE_LINKER_FLAGS_RELEASE} /DEBUG")
set(CMAKE_CXX_FLAGS_RELEASE "${CMAKE_CXX_FLAGS_RELEASE} /Zi")
set(CMAKE_EXE_LINKER_FLAGS_RELEASE "${CMAKE_EXE_LINKER_FLAGS_RELEASE} /DEBUG")
target_compile_options(ArcticCS2Overlay PRIVATE /EHsc)
