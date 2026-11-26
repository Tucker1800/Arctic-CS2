// Adapter between the existing Windows host and the portable UI.
#include "src/menu/CArcticMenu.hpp"
#include "src/menu/Base_Menu.h"
#include "imgui.h"
#include "imgui_internal.h"
#include "src/runtime/AppActions.hpp"

// Configure the shared menu fonts, falling back to ImGui for regular text.
void ConfigureArcticMenuFonts(ImFont* regular, ImFont* semibold) {
    base_ui::Configure();
    if (regular) ImGui::GetIO().FontDefault = regular;
    base_ui::SetTitleFont(semibold);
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

