cmake_minimum_required(VERSION 3.20)
project(Arctic_CS2_Internal LANGUAGES C CXX RC)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(IMGUI third_party/imgui)
add_subdirectory(third_party/minhook)
add_library(ArcticCS2Overlay SHARED
    CsgoFontResource.rc BunnyHop.cpp RuntimeOffsets.cpp DllMain.cpp SkinRuntime.cpp third_party/lootline/game_inventory.cpp Chams.cpp ModuleQuiescence.cpp InternalRuntime.cpp SdlMenuInput.cpp InternalScreenshot.cpp EspOverlay.cpp CArcticMenu.cpp src/menu/Base_Menu.cpp src/settings/Settings.cpp Catalogue_Images.cpp Catalogue_Images_Dx11.cpp AppConfig.cpp WindowTracker.cpp GameState.cpp GsiServer.cpp GameStateHud.cpp
    ${IMGUI}/imgui.cpp ${IMGUI}/imgui_draw.cpp ${IMGUI}/imgui_tables.cpp ${IMGUI}/imgui_widgets.cpp
    ${IMGUI}/imgui_impl_win32.cpp ${IMGUI}/imgui_impl_dx11.cpp)
set_target_properties(ArcticCS2Overlay PROPERTIES OUTPUT_NAME ArcticCS2Internal)
target_include_directories(ArcticCS2Overlay PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${IMGUI})
target_compile_definitions(ArcticCS2Overlay PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
target_link_libraries(ArcticCS2Overlay PRIVATE minhook winhttp d3d11 dxgi d3dcompiler user32 gdi32 imm32 windowscodecs ole32 shell32 ws2_32 uuid dwmapi)


add_custom_command(TARGET ArcticCS2Overlay POST_BUILD
 COMMAND ${CMAKE_COMMAND} -E copy_if_different
  "${CMAKE_CURRENT_SOURCE_DIR}/third_party/minhook/LICENSE.txt"
  "$<TARGET_FILE_DIR:ArcticCS2Overlay>/MINHOOK-LICENSE.txt")



add_custom_command(TARGET ArcticCS2Overlay POST_BUILD
 COMMAND ${CMAKE_COMMAND} -E copy_if_different
 "${CMAKE_CURRENT_SOURCE_DIR}/third_party/games8th-reference/LICENSE"
 "$<TARGET_FILE_DIR:ArcticCS2Overlay>/GAMES8TH-REFERENCE-LICENSE.txt")

add_custom_command(TARGET ArcticCS2Overlay POST_BUILD
 COMMAND ${CMAKE_COMMAND} -E copy_if_different
 "${CMAKE_CURRENT_SOURCE_DIR}/Runtime-Offsets.json"
 "$<TARGET_FILE_DIR:ArcticCS2Overlay>/Runtime-Offsets.json")

set(EMBEDDED_DIR "${CMAKE_CURRENT_BINARY_DIR}/embedded-assets")
file(GLOB EMBEDDED_INPUTS CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/assets/catalogue-cache/*")
list(APPEND EMBEDDED_INPUTS
    "${CMAKE_CURRENT_SOURCE_DIR}/Fonts/Ubuntu-Regular.ttf"
    "${CMAKE_CURRENT_SOURCE_DIR}/Fonts/Ubuntu-Bold.ttf"
    "${CMAKE_CURRENT_SOURCE_DIR}/catalogue/weapons.tsv"
    "${CMAKE_CURRENT_SOURCE_DIR}/catalogue/skins.tsv"
    "${CMAKE_CURRENT_SOURCE_DIR}/assets/esp-tactical-scene.png"
    "${CMAKE_CURRENT_SOURCE_DIR}/assets/esp-courtyard.png"
    "${CMAKE_CURRENT_SOURCE_DIR}/assets/menu/arctic_navy_header_background.png")
add_custom_command(OUTPUT "${EMBEDDED_DIR}/ArcticAssets.rc"
    COMMAND powershell.exe -NoProfile -ExecutionPolicy Bypass -File
        "${CMAKE_CURRENT_SOURCE_DIR}/tools/Build-EmbeddedAssets.ps1" -OutputDirectory "${EMBEDDED_DIR}"
    COMMAND ${CMAKE_COMMAND} -E touch "${EMBEDDED_DIR}/ArcticAssets.rc"
    DEPENDS ${EMBEDDED_INPUTS} "${CMAKE_CURRENT_SOURCE_DIR}/tools/Build-EmbeddedAssets.ps1"
    VERBATIM)
target_sources(ArcticCS2Overlay PRIVATE "${EMBEDDED_DIR}/ArcticAssets.rc")

add_custom_command(TARGET ArcticCS2Overlay POST_BUILD
 COMMAND ${CMAKE_COMMAND} -E copy_if_different
 "${CMAKE_CURRENT_SOURCE_DIR}/Licenses/Ubuntu-Font-Notices.txt"
 "$<TARGET_FILE_DIR:ArcticCS2Overlay>/Ubuntu-Font-Notices.txt")
