#include "src/rage/RageMenu.hpp"
#include "imgui_internal.h"
#include <cassert>
#include <map>

int main() {
    ImGui::CreateContext();
    auto& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.DisplaySize = {1240, 720};
    io.DeltaTime = 1.f / 60;
    io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
    io.Fonts->AddFontDefault();
    std::map<std::string, bool> disabled;
    const auto isDisabled = [] { return (ImGui::GetCurrentContext()->CurrentItemFlags & ImGuiItemFlags_Disabled) != 0; };
    rage::TabApi api{1.f, [](auto...) { return true; }, [] {},
        [&](const char* id, const char*, bool&, void*, bool, bool, const char*, bool) {
            disabled[id] = isDisabled(); return false;
        }, [](const char*) {},
        [&](const char* id, const char*, const char* const*, int, int&) { disabled[id] = isDisabled(); },
        [](ImGuiKey) { return "Mouse 5"; }};
    for (bool overrideOn : {false, true}) for (bool rageOn : {false, true})
        for (bool antiOn : {false, true}) for (bool resolverOn : {false, true}) {
            rage::SetSessionOverride(overrideOn);
            rage::settings.enabled = rageOn;
            rage::settings.antiAim = antiOn;
            rage::settings.resolver = resolverOn;
            for (int page = 0; page < 2; ++page) {
                disabled.clear();
                ImGui::NewFrame(); ImGui::Begin("Gating");
                rage::RenderTab(api, page);
                if (page == 0) {
                    assert(disabled.at("rageEnabled") == !overrideOn);
                    assert(disabled.at("rageMode") == !(overrideOn && rageOn));
                    assert(disabled.at("rageForceBodyAim") == !(overrideOn && rageOn));
                } else {
                    assert(disabled.at("rageAntiAim") == !overrideOn);
                    assert(disabled.at("rageResolver") == !overrideOn);
                    assert(disabled.at("ragePitch") == !(overrideOn && antiOn));
                    assert(disabled.at("rageResolverMode") == !(overrideOn && resolverOn));
                }
                ImGui::End(); ImGui::Render();
            }
        }
    rage::SetSessionOverride(false);
    ImGui::DestroyContext();
}
