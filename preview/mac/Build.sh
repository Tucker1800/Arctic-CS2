#!/bin/bash
set -euo pipefail
root="$(cd "$(dirname "$0")/../.." && pwd)"
if [[ "$(uname -s)" != Darwin ]]; then
    echo "The Mac preview requires macOS." >&2
    exit 1
fi
app="$root/build/mac/Arctic UI Preview.app"
mkdir -p "$app/Contents/MacOS"
echo "Building Arctic UI Preview…"
xcrun clang++ -std=c++17 -O2 -g -fobjc-arc -DARCTIC_STANDALONE_PREVIEW=1 \
    -I"$root" -I"$root/third_party/imgui" \
    "$root/preview/mac/Main.mm" \
    "$root/src/settings/Settings.cpp" "$root/src/menu/CArcticMenu.cpp" "$root/src/menu/Base_Menu.cpp" "$root/src/catalogue/Catalogue_Images.cpp" \
    "$root/src/grenades/grenade_prediction.cpp" "$root/src/menu/StudioGlowPreview.cpp" \
    "$root/src/grenades/Lineups.cpp" \
    "$root/third_party/imgui/imgui.cpp" "$root/third_party/imgui/imgui_draw.cpp" \
    "$root/third_party/imgui/imgui_tables.cpp" "$root/third_party/imgui/imgui_widgets.cpp" \
    "$root/third_party/imgui/imgui_impl_metal.mm" "$root/third_party/imgui/imgui_impl_osx.mm" \
    -framework Cocoa -framework Metal -framework MetalKit -framework QuartzCore -framework GameController \
    -o "$app/Contents/MacOS/ArcticPreview"
cat > "$app/Contents/Info.plist" <<'PLIST'
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict>
<key>CFBundleExecutable</key><string>ArcticPreview</string>
<key>CFBundleIdentifier</key><string>local.arctic.ui-preview</string>
<key>CFBundleName</key><string>Arctic UI Preview</string>
<key>CFBundlePackageType</key><string>APPL</string>
<key>NSHighResolutionCapable</key><true/>
</dict></plist>
PLIST
mkdir -p "$app/Contents/Resources"
cp -R "$root/Licenses" "$app/Contents/Resources/"
cp "$root/Fonts/Inter-OFL.txt" "$app/Contents/Resources/"
echo "Built: $app"
