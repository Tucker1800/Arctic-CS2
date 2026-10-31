#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
ARCTIC_TEST_DIR=$(mktemp -d)
trap 'rm -rf "$ARCTIC_TEST_DIR"' EXIT
c++ -std=c++17 -I. tests/runtime_offsets_test.cpp -o "$ARCTIC_TEST_DIR/offsets"
"$ARCTIC_TEST_DIR/offsets"
c++ -std=c++17 -I. tests/bunny_hop_tick_test.cpp -o "$ARCTIC_TEST_DIR/bhop"
"$ARCTIC_TEST_DIR/bhop"
c++ -std=c++17 -Itests/bhop_win32_mocks -I. tests/bunny_hop_mock_test.cpp -o "$ARCTIC_TEST_DIR/bhop-adapter"
"$ARCTIC_TEST_DIR/bhop-adapter"
c++ -std=c++17 -I. tests/game_state_tests.cpp GameState.cpp -o "$ARCTIC_TEST_DIR/state"
"$ARCTIC_TEST_DIR/state"
c++ -std=c++17 -I. -Ithird_party/imgui tests/texture_bridge_test.cpp catalogue_images.cpp -o "$ARCTIC_TEST_DIR/bridge"
"$ARCTIC_TEST_DIR/bridge"
IMGUI_SRC="third_party/imgui/imgui.cpp third_party/imgui/imgui_draw.cpp third_party/imgui/imgui_widgets.cpp third_party/imgui/imgui_tables.cpp"
c++ -std=c++17 -I. -Ithird_party/imgui tests/colour_interaction_test.cpp src/settings/settings.cpp $IMGUI_SRC -o "$ARCTIC_TEST_DIR/colour"
"$ARCTIC_TEST_DIR/colour"
c++ -std=c++17 -I. -Ithird_party/imgui tests/menu_smoke.cpp src/settings/settings.cpp CArcticMenu.cpp catalogue_images.cpp $IMGUI_SRC -o "$ARCTIC_TEST_DIR/menu"
"$ARCTIC_TEST_DIR/menu"

c++ -std=c++17 -Itests/win32_mocks -I. -Ithird_party/imgui tests/esp_mock_test.cpp $IMGUI_SRC -o "$ARCTIC_TEST_DIR/esp"
"$ARCTIC_TEST_DIR/esp"
