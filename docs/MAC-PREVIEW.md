# Mac UI preview

Double-click `Preview-Mac.command` in the project folder. It builds and opens a
native Mac window using the same `Base_Menu.cpp`, menu adapter, fonts and local
artwork as the Windows DLL. Run it again after editing the UI to rebuild. It opens a new instance of the
updated app; close any earlier preview windows to avoid confusing versions.

The first build requires Apple's Command Line Tools (`xcode-select --install`).
No Homebrew packages or additional downloads are needed. The bundled ImGui
Metal and macOS backends match the project's ImGui version and retain its MIT licence.

Use the menu normally to test tabs, controls, colours, spacing, scaling, the
character preview and weapon icons. Resize the window to check smaller screens.
Choose **Arctic UI Preview → Show Menu** (Command-M) if the menu is hidden, or
Command-Q to quit. Choose Settings → Unload to close the preview.

This is a UI preview: game memory, hooks, live ESP, live Chams and injection are
not included. Catalogue images use the bundled offline cache; missing online
images remain placeholders. Local preset save/load uses the project folder.

To personalise the sidebar profile tile, save your own avatar as `assets/profile-avatar.png` in the project asset root and restart the preview. The image is cached locally, centre-cropped, and displayed inside a circular frame; if absent, a profile icon is shown. No Steam account lookup is performed by the preview itself. Click the avatar tile for the compact profile popover. Appearance expands the cosmetic controls in the profile popover; its circular swatch opens the accent picker. The main Settings page no longer duplicates the Colour & surface card. Config opens a compact adjacent panel with Save, Set Default, Import and Export; a single click selects a saved config and a double-click requests the existing load action. The accent star marks the startup default. The separate Windows helper can retrieve a public avatar for a configured SteamID64.

Keep the app in `build/mac/` so it can find the project's fonts and artwork.
Generated app files are excluded from Git. The Windows build is unchanged.

For a rendering check that writes a screenshot and exits:

```sh
bash preview/mac/Build.sh
"build/mac/Arctic UI Preview.app/Contents/MacOS/ArcticPreview" --smoke-test /tmp/arctic-preview.png
```

The header search covers all tabs, setting names, weapons and finishes. Click a
result or press Return to open the first match. Escape clears the search.
Searching never turns features on or executes actions such as Unload.

On Visuals, **Preview** toggles a separate Character Preview window. It starts
hidden, is locked beside the menu, and closes independently with X. Its
open state survives tab changes and hiding/showing the menu. The character
uses fixed framing with room for ESP overlays; scrolling and double-clicking
do not change its scale.

The menu and preview have fixed sizes, automatically reduced together when needed
to fit the screen. The preview stays vertically centred beside the menu and
follows it when the menu is moved. Neither window can be resized.
