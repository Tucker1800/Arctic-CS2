// Adapter between the existing Windows host and the portable UI.
#include "CArcticMenu.hpp"
#include "src/menu/base_menu.h"
#include "imgui.h"
#include "imgui_internal.h"
#include "AppActions.hpp"

// Configures the Arctic menu fonts. The regular font is used for the main menu, and the semibold font is used for the title. If the regular font is not provided, the default ImGui font will be used. If the semibold font is not provided, the default ImGui font will be used.
void ConfigureArcticMenuFonts(ImFont* regular, ImFont* semibold) {
    base_ui::Configure();
    if (regular) ImGui::GetIO().FontDefault = regular;
    base_ui::SetTitleFont(semibold);
    base_ui::SetTitle("ARCTIC", "INTERNAL");
}

// Renders the Arctic menu. If the visible pointer is provided, it will be used to determine whether the menu should be rendered. If the visible pointer is not provided, the menu will always be rendered. The stopRequested pointer is used to determine whether the menu should stop rendering. If the stopRequested pointer is not provided, the menu will always continue rendering.
void CArcticMenu::OnRenderMenu(bool* visible) {
    bool localVisible = true;
    base_ui::Render(visible ? visible : &localVisible, &ExitRequested());
}
CArcticMenu* GetArcticMenu() { static CArcticMenu menu; return &menu; }

// Gets the bounds of the Arctic menu window. If the window is not found or not active, the function returns false. Otherwise, it fills the output parameter with the window's position and size and returns true.
bool GetArcticMenuBounds(ArcticMenuBounds& output) {
    if (!ImGui::GetCurrentContext()) return false;
    const auto* window = ImGui::FindWindowByName("##ArcticPreview");
    if (!window || !window->Active) return false;
    output = {window->Pos.x, window->Pos.y, window->Size.x, window->Size.y};
    return true;
}

