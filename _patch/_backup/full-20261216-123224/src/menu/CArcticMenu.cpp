// Adapter between the existing Windows host and the portable UI.
#include "src/menu/CArcticMenu.hpp"
#include "src/menu/Base_Menu.h"
#include "src/menu/InterFonts.hpp"
#include "MenuFonts.hpp"
#include "src/menu/EspVisualStyle.hpp"
#include "imgui.h"
#include "imgui_internal.h"
#include "src/runtime/AppActions.hpp"

// Preserve fonts provided by the host and supply missing weights from the bundle.
void ConfigureArcticMenuFonts(ImFont* regular, ImFont* bold) {
    base_ui::Configure();
    auto& io = ImGui::GetIO();
    menu_fonts::Load(io);
    const auto& faces = menu_fonts::faces;
    regular = menu_fonts::Or(faces.label, regular);
    bold = menu_fonts::Or(faces.heading, bold);
    esp_style::mediumFont = menu_fonts::Or(faces.pixel, esp_style::mediumFont);
    esp_style::semiBoldFont = menu_fonts::Or(faces.pixel, esp_style::semiBoldFont);
    arctic_inter::Configure(io, regular, bold, esp_style::mediumFont, esp_style::semiBoldFont);
    base_ui::SetTitleFont(bold);
    base_ui::SetTitle("ARCTIC", "INTERNAL");
}

void CArcticMenu::OnRenderMenu(bool* visible) {
    bool localVisible = true;
    base_ui::Render(visible ? visible : &localVisible, &ExitRequested());
}
CArcticMenu* GetArcticMenu() {
    // A guarded function-local object comes up zeroed under a manual map: the
    // init guard reads as already-initialised, the constructor never runs and
    // the vtable pointer stays null, so the first virtual call jumps into heap.
    // A plain pointer static carries no init guard.
    static CArcticMenu* menu;
    if (!menu) menu = new CArcticMenu();
    return &*menu;
}

bool GetArcticMenuBounds(ArcticMenuBounds& output) {
    if (!ImGui::GetCurrentContext()) return false;
    const auto* window = ImGui::FindWindowByName("##ArcticPreview");
    if (!window || !window->Active) return false;
    output = {window->Pos.x, window->Pos.y, window->Size.x, window->Size.y};
    return true;
}

