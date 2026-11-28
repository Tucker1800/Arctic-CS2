#include "src/settings/Settings.hpp"
#include "src/menu/Menu_State.hpp"
#include <cassert>
int main() {
    using namespace arctic_menu;
    using namespace arctic_settings;
    espAmmoCount = espViewDirection = true;
    espSkeletonThickness = 2.5f;
    espViewDirectionLength = 120.f;
    grenadePathThickness = 3.f;
    grenadePathGlow = true;
    grenadeBounceMarkers = false;
    espStatusScoped = false;
    espStatusFlashed = false;
    espViewDirectionColour = {.2f, .3f, .4f, .5f};
    espBarStyle = 3;
    espPalette.box = {.1f,.2f,.3f,.4f};
    const auto saved = CaptureConfig();
    espBarStyle = 0;
    espPalette.box = {};
    espAmmoCount = espViewDirection = false;
    espSkeletonThickness = 1.f;
    grenadePathGlow = false;
    assert(ApplyConfig(saved));
    assert(espBarStyle == 3 && espPalette.box.x == .1f && espPalette.box.w == .4f);
    for (int style : {0,1,2}) {
        auto oldStyle = saved;
        oldStyle["settings"]["espBarStyle"] = style;
        assert(ApplyConfig(oldStyle) && espBarStyle == style);
    }
    assert(espAmmoCount && espViewDirection && espSkeletonThickness == 2.5f && espViewDirectionLength == 120.f);
    assert(grenadePathGlow && grenadePathThickness == 3.f && !grenadeBounceMarkers);
    assert(!espStatusScoped && !espStatusFlashed && espViewDirectionColour.w == .5f);
    auto legacy = saved;
    for (const char* key :
         {"espAmmoCount", "espViewDirection", "espViewDirectionLength", "espSkeletonThickness", "espStatusScoped",
          "espStatusDefusing", "espStatusReloading", "espStatusFlashed", "grenadePathThickness", "grenadePathGlow",
          "grenadeBounceMarkers", "grenadeEndpoint", "grenadeFlightTime", "colour.viewDirection.r",
          "colour.viewDirection.g", "colour.viewDirection.b", "colour.viewDirection.a"})
        legacy["settings"].erase(key);
    assert(ApplyConfig(legacy));
    assert(!espAmmoCount && !espViewDirection && espSkeletonThickness == 1.4f && espViewDirectionLength == 50.f);
    assert(espStatusScoped && espStatusDefusing && espStatusReloading && espStatusFlashed);
    assert(grenadePathThickness == 1.5f && !grenadePathGlow && grenadeBounceMarkers && grenadeEndpoint &&
           grenadeFlightTime);
    assert(espViewDirectionColour.x == 1.f && espViewDirectionColour.w == 1.f);
}
