> Historical portable-package notes. This Windows integration now uses a 1100 x 720 layout and adds background HTTPS thumbnail downloads. See README.md for current behaviour.

# Arctic UI base for your Windows project

This is editable UI source, not a Mac executable. It contains the current five-tab menu, ESP grid/character preview, Box and Chams selectors, working colour pickers, Skin Changer gallery and preset code. Shadow Daggers is classified once under Knives. No game-process integration is included.

## Files to add to your existing project

Compile these three files:

- `Base_Menu.cpp`
- `src/catalogue/Catalogue_Images.cpp`
- `src/catalogue/Catalogue_Images_Dx11.cpp` (the supplied optional Direct3D 11 texture adapter)

Keep their headers, `Skin_Changer.h` and `src/catalogue/Catalogue_Data.h` alongside them. Skin Changer is header-only: do not look for a skin_changer.cpp.

The UI was built with Dear ImGui **1.93.1 WIP**. That exact core and Windows/DX11 backends are included under `third_party/imgui`. Use one matching ImGui installation across your entire application. Do not compile both the bundled copy and another copy. Older ImGui releases may need changes to font-size calls and draw-list APIs.

Keep `assets`, `Fonts` and `catalogue` together in a known data folder. Pass its absolute UTF-8 path to InitializeDX11 before the first menu render. This resolves artwork and catalogue files independently of your current working directory.

The preset files still use the host application's current working directory. Use a writable working directory, or adapt FileName in Skin_Changer.h to your existing configuration directory.

## Integrate with an existing DX11 + ImGui render loop

The host must already create the window, D3D11 device, ImGui context and Win32/DX11 ImGui backends. This UI base does not create a window or install hooks.

```cpp
#include "Base_Menu.h"
#include "src/menu/MenuFonts.hpp"
#include "src/catalogue/Catalogue_Images.h"
#include "src/catalogue/Catalogue_Images_Dx11.h"

// Once, after your ImGui context and D3D11 device exist:
const std::string uiRoot = "C:/YourProject/Arctic-UI-Base";
if (!catalogue_images::InitializeDX11(g_pd3dDevice, uiRoot.c_str())) {
    // Report failure through your application's existing error handling.
}
base_ui::Configure(); // Sets global ImGui style; apply your own style overrides after it.
base_ui::SetTitle("CS2", "EXTERNAL");
ImGuiIO& io = ImGui::GetIO();
ImFont* regular = arctic_presentation::LoadMenuFont(18.f);
ImFont* bold = arctic_presentation::LoadMenuFont(20.f);
if (regular) io.FontDefault = regular;
if (bold) base_ui::SetTitleFont(bold);

// Persistent host state:
static bool menuVisible = true;
static bool closeRequested = false;

// Each frame, AFTER ImGui::NewFrame() and BEFORE ImGui::Render():
base_ui::Render(&menuVisible, &closeRequested);
// Handle closeRequested in your own application; do not terminate the process here.
// Map your existing F1 input to menuVisible. The UI renders the F1 hint;
// keyboard polling belonged to the original Mac host, not Base_Menu.cpp.

// On final shutdown, after the last UI frame and before releasing your device:
catalogue_images::ShutdownDX11();
```

Call texture initialization, rendering and shutdown on the same rendering thread. The adapter handles COM setup for its WIC decoder. Link `d3d11.lib`, `windowscodecs.lib`, `ole32.lib` (MSVC pragma directives are provided). Your existing ImGui backend owns normal DX11 rendering.

## Catalogue images

The main ZIP includes the complete current catalogue metadata and the ESP/hero artwork. The separate optional **Arctic-UI-Catalogue-Cache.zip** contains the catalogue PNGs already cached on the Mac, with the same hashed filenames. Extract both ZIPs into the same parent folder, merging `Arctic-UI-Base`. Images will then be available under `assets/catalogue-cache`.

The supplied WIC/DX11 adapter loads local PNG files, including cached `.image` files. It does not download images. The optional cache is a snapshot of previously loaded images, not every possible catalogue finish. Missing thumbnails remain unavailable until supplied locally or through your own image loader.

If your renderer already has texture loading, omit `src/catalogue/Catalogue_Images_Dx11.cpp` and register your own callback with `SetTextureLoader`. The bridge passes a local filename when cached; otherwise it passes the catalogue HTTPS URL. It retries missing textures on subsequent frames, which allows your callback to queue asynchronous downloads and return an empty Texture until ready.

```cpp
catalogue_images::SetAssetRoot(uiRoot.c_str());
catalogue_images::SetTextureLoader(MyTextureLoader, myRendererContext);
```

Your callback returns an ImTextureID plus image dimensions. It must preserve the character canvas, trim transparent catalogue padding when requested, and keep alpha while replacing RGB with white for the Chams mask request. Keep GPU resources alive until the UI is finished using them. DX12/OpenGL/Vulkan hosts can implement this callback using their own texture-ID conventions.

## Verification and limits

- The portable UI and texture bridge compile with the included ImGui headers on the Mac.
- The isolated interaction check passes all 20 colour targets and verifies changed colours reach preview draw commands.
- The generic bridge's caching, asset resolution and mask flags are checked with a mock texture loader.
- The DX11/WIC adapter is source for your Windows build. It has **not been compiled or run on Windows here**.
- No GLFW, Metal, Cocoa, macOS launcher or Mac binary is required by this package.

The menu uses locally installed Microsoft Sans Serif, with the built-in ImGui font as a fallback. Microsoft font files are not redistributed. The third-party ImGui licence and historical Ubuntu font notices are retained.
Catalogue source: https://github.com/ByMykel/CSGO-API
