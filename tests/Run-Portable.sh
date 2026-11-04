#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
ARCTIC_TEST_DIR=$(mktemp -d)
trap 'rm -rf "$ARCTIC_TEST_DIR"' EXIT
c++ -std=c++17 -I. tests/Movement_Policy_Test.cpp -o "$ARCTIC_TEST_DIR/movement-policy"
"$ARCTIC_TEST_DIR/movement-policy"
c++ -std=c++17 -I. tests/Aim_Core_Test.cpp -o "$ARCTIC_TEST_DIR/aim-core"
case "$(uname -s)" in
    Darwin) AIM_LINK_FLAGS="-Wl,-dead_strip" ;;
    *) AIM_LINK_FLAGS="-Wl,--gc-sections" ;;
esac
c++ -std=c++17 -ffunction-sections -fdata-sections -Itests/win32_mocks -I. -Ithird_party/imgui tests/Aim_Runtime_Test.cpp src/grenades/grenade_prediction.cpp third_party/imgui/imgui.cpp third_party/imgui/imgui_draw.cpp third_party/imgui/imgui_tables.cpp third_party/imgui/imgui_widgets.cpp $AIM_LINK_FLAGS -o "$ARCTIC_TEST_DIR/aim-runtime"
"$ARCTIC_TEST_DIR/aim-runtime"
"$ARCTIC_TEST_DIR/aim-core"
c++ -std=c++17 -I. tests/Runtime_Offsets_Test.cpp -o "$ARCTIC_TEST_DIR/offsets"
"$ARCTIC_TEST_DIR/offsets"
c++ -std=c++17 -I. tests/Bunny_Hop_Tick_Test.cpp -o "$ARCTIC_TEST_DIR/bhop"
"$ARCTIC_TEST_DIR/bhop"
c++ -std=c++17 -Itests/bhop_win32_mocks -I. tests/Bunny_Hop_Mock_Test.cpp -o "$ARCTIC_TEST_DIR/bhop-adapter"
"$ARCTIC_TEST_DIR/bhop-adapter"
c++ -std=c++17 -I. tests/Game_State_Tests.cpp src/game-state/GameState.cpp -o "$ARCTIC_TEST_DIR/state"
"$ARCTIC_TEST_DIR/state"
c++ -std=c++17 -I. -Ithird_party/imgui tests/Texture_Bridge_Test.cpp src/catalogue/Catalogue_Images.cpp -o "$ARCTIC_TEST_DIR/bridge"
"$ARCTIC_TEST_DIR/bridge"
IMGUI_SRC="third_party/imgui/imgui.cpp third_party/imgui/imgui_draw.cpp third_party/imgui/imgui_widgets.cpp third_party/imgui/imgui_tables.cpp"
MENU_SUPPORT="tests/Menu_Runtime_Stubs.cpp src/grenades/grenade_prediction.cpp"
c++ -std=c++17 -I. -Ithird_party/imgui tests/Chams_Effects_Test.cpp $IMGUI_SRC -o "$ARCTIC_TEST_DIR/chams-effects"
"$ARCTIC_TEST_DIR/chams-effects"
c++ -std=c++17 -I. -Ithird_party/imgui tests/Visual_Enhancements_Test.cpp $IMGUI_SRC -o "$ARCTIC_TEST_DIR/visual-enhancements"
"$ARCTIC_TEST_DIR/visual-enhancements"
c++ -std=c++17 -I. -Ithird_party/imgui tests/Slider_Value_Test.cpp $IMGUI_SRC -o "$ARCTIC_TEST_DIR/slider-values"
"$ARCTIC_TEST_DIR/slider-values"
c++ -std=c++17 -I. -Ithird_party/imgui tests/Quick_Config_Test.cpp src/settings/Settings.cpp tests/Menu_Runtime_Stubs.cpp $IMGUI_SRC -o "$ARCTIC_TEST_DIR/quick-config"
"$ARCTIC_TEST_DIR/quick-config"
c++ -std=c++17 -I. -Ithird_party/imgui tests/Colour_Interaction_Test.cpp src/settings/Settings.cpp $MENU_SUPPORT $IMGUI_SRC -o "$ARCTIC_TEST_DIR/colour"
"$ARCTIC_TEST_DIR/colour"
c++ -std=c++17 -I. -Ithird_party/imgui tests/Detached_Preview_Test.cpp src/settings/Settings.cpp src/catalogue/Catalogue_Images.cpp $MENU_SUPPORT $IMGUI_SRC -o "$ARCTIC_TEST_DIR/detached-preview"
"$ARCTIC_TEST_DIR/detached-preview"
c++ -std=c++17 -I. -Ithird_party/imgui tests/Menu_Smoke.cpp src/settings/Settings.cpp src/menu/CArcticMenu.cpp src/catalogue/Catalogue_Images.cpp $MENU_SUPPORT $IMGUI_SRC -o "$ARCTIC_TEST_DIR/menu"
"$ARCTIC_TEST_DIR/menu"

c++ -std=c++17 -Itests/win32_mocks -I. -Ithird_party/imgui tests/Esp_Mock_Test.cpp $IMGUI_SRC -o "$ARCTIC_TEST_DIR/esp"
"$ARCTIC_TEST_DIR/esp"
