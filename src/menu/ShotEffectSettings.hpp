#pragma once
#include "imgui.h"

namespace shot_effects {
struct Settings {
    bool tracers=false, cubes=false, hitmarkers=false;
    ImVec4 tracerColour{.25f,.75f,1.f,1.f};
    ImVec4 hitColour{1.f,1.f,1.f,1.f};
    float thickness=2.f, duration=1.5f;
    int limit=24;
    float cubeSize=2.f, cubeOpacity=.45f, cubeFadeDistance=50.f;
    float markerSize=9.f, markerGap=3.f, markerThickness=1.5f, markerDuration=.45f;
};
}
