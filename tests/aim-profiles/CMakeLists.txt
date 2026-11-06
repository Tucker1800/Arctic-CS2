cmake_minimum_required(VERSION 3.20)
project(ArcticAimProfilesTests LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 17)
get_filename_component(REPO "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)
add_executable(AimProfilesTests "${REPO}/tests/AimProfilesTests.cpp" "${REPO}/src/settings/Settings.cpp" "${REPO}/src/menu/AimProfileRuntime.cpp"
    "${REPO}/third_party/imgui/imgui.cpp" "${REPO}/third_party/imgui/imgui_draw.cpp"
    "${REPO}/third_party/imgui/imgui_tables.cpp" "${REPO}/third_party/imgui/imgui_widgets.cpp")
target_include_directories(AimProfilesTests PRIVATE "${REPO}" "${REPO}/third_party/imgui")
target_compile_definitions(AimProfilesTests PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
if(MSVC)
 target_compile_options(AimProfilesTests PRIVATE /O2 /Gy)
 target_link_options(AimProfilesTests PRIVATE /OPT:REF)
endif()
target_link_libraries(AimProfilesTests PRIVATE shell32 ole32 user32)
enable_testing()
add_test(NAME AimProfiles COMMAND AimProfilesTests)
# Compile the changed production UI/runtime without linking the unrelated DLL entry point.
add_library(AimRuntimeCompile OBJECT "${REPO}/src/menu/Base_Menu.cpp" "${REPO}/src/visuals/esp/EspOverlay.cpp")
target_include_directories(AimRuntimeCompile PRIVATE "${REPO}" "${REPO}/third_party/imgui")
target_compile_definitions(AimRuntimeCompile PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
if(MSVC)
 target_compile_options(AimRuntimeCompile PRIVATE /O2)
endif()
# Exercise the real resource/font loader in a harmless executable.
enable_language(RC)
add_executable(WeaponIconTests "${REPO}/tests/WeaponIconTests.cpp" "${REPO}/src/resources/CsgoFontResource.rc"
    "${REPO}/third_party/imgui/imgui.cpp" "${REPO}/third_party/imgui/imgui_draw.cpp"
    "${REPO}/third_party/imgui/imgui_tables.cpp" "${REPO}/third_party/imgui/imgui_widgets.cpp")
target_include_directories(WeaponIconTests PRIVATE "${REPO}" "${REPO}/third_party/imgui")
target_compile_definitions(WeaponIconTests PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
add_test(NAME WeaponIcons COMMAND WeaponIconTests)
