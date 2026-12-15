#include "src/menu/Appearance.hpp"
#include "src/menu/PanelLayouts.hpp"
#include "src/menu/MenuTheme.hpp"
#include "src/menu/Menu_State.hpp"
#include "src/settings/Settings.hpp"
#include <cassert>
#include <chrono>
#include <fstream>

int main() {
    using namespace arctic_settings;
    using namespace arctic_menu;
    ResetAppearance();
    assert(std::abs(appearance::Round(9) - 5.4f) < .001f && appearance::UiScale() == 1 && appearance::Split() == .5f);
    appearance::options.background = 3;
    appearance::options.backgroundTransparency = .4f;
    appearance::options.backgroundR = .3f;
    appearance::options.opacity = .6f;
    appearance::options.fontScale = 1.1f;
    appearance::options.rounding = 0;
    appearance::options.layoutPreset = 1;
    appearance::options.tabStyle = 2;
    appearance::options.animationSpeed = 2;
    appearance::options.previewBackground = 2;
    arctic_theme::MenuColour() = {.2f, .4f, .8f, 1};
    settingsLeft[0] = true;
    panel_layouts::Get()[1][0][0] = {"##playerCard"};
    const auto surface = appearance::SurfaceOnly(appearance::options);
    assert(surface.opacity == .6f && surface.background == 3 && surface.rounding == 0);
    assert(surface.backgroundTransparency == .4f && surface.backgroundR == .3f);
    assert(surface.fontScale == 1.f && surface.layoutPreset == 0 && surface.tabStyle == 0 &&
           surface.previewBackground == 0 && surface.animationSpeed == 1.f);
    const auto profile = CaptureAppearance();
    assert(!profile["settings"].contains("espEnabled") && !profile.contains("skins"));
    ResetAppearance();
    espEnabled = true;
    espAmmoCount = true;
    aimSettings.fov = 73;
    assert(ApplyAppearance(profile));
    assert(espEnabled && espAmmoCount && aimSettings.fov == 73);
    assert(appearance::options.background == 3 && appearance::options.opacity == .6f);
    assert(appearance::options.backgroundTransparency == .4f && appearance::options.backgroundR == .3f);
    assert(appearance::options.fontScale == 1.1f && appearance::Round(9) == 0 && appearance::Split() == .6f);
    assert(appearance::Duration(.18f) == .09f && settingsLeft[0]);
    assert(panel_layouts::Get()[1][0][0].at(0) == "##playerCard");
    const auto before = CaptureAppearance();
    const auto temporary =
        std::filesystem::temp_directory_path() /
        ("Arctic-Appearance-Test-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    const auto file = temporary / "Ocean.json";
    assert(WriteConfigFile(file, before));
    std::ifstream input(file);
    const auto disk = ConfigJson::parse(input);
    input.close();
    assert(disk == before && ApplyAppearance(disk));
    std::filesystem::remove_all(temporary);
    for (const auto& bad : {nlohmann::json(-1), nlohmann::json(8), nlohmann::json(1.5), nlohmann::json("grid")}) {
        auto invalid = profile;
        invalid["settings"]["appearance.background"] = bad;
        assert(!ApplyAppearance(invalid));
        assert(CaptureAppearance() == before);
    }
    auto invalid = profile;
    invalid["layouts"][1][0][1] = {"##playerCard"};
    assert(!ApplyAppearance(invalid) && CaptureAppearance() == before);
    invalid = profile;
    invalid["settings"]["menuColour.r"] = 2;
    assert(!ApplyAppearance(invalid) && CaptureAppearance() == before);
    const auto gameplay = CaptureConfig();
    ResetAppearance();
    assert(ApplyConfig(gameplay));
    assert(CaptureAppearance() == before);
    auto legacy = gameplay;
    appearance::Options defaults;
    appearance::Visit(defaults, [&](const char* key, const auto&) { legacy["settings"].erase(key); });
    legacy.erase("menuLayouts");
    assert(ApplyConfig(legacy));
    assert(appearance::options.background == 0 && appearance::options.opacity == .98f &&
           appearance::options.fontScale == 1.f);
    assert(panel_layouts::Get()[1][0][0].empty());
    ResetAppearance();
    assert(espEnabled && espAmmoCount && aimSettings.fov == 73);
}
