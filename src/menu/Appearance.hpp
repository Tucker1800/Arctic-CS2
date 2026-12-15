#pragma once
#include "imgui.h"
#include <algorithm>
#include <cmath>
#include <string_view>

namespace appearance {
struct Options {
    float opacity = .98f, glow = .5f, rounding = 10.f, fontScale = 1.f, animationSpeed = 1.f, previewBrightness = 1.f;
    int background = 0, border = 0, uiScale = 1, density = 1, tabStyle = 0, accentEffect = 0, previewBackground = 0,
        layoutPreset = 0;
    bool tabSlides = true, tabFades = true;
    float backgroundTransparency = .65f, backgroundR = .24f, backgroundG = .24f, backgroundB = .26f;
};
inline Options SurfaceOnly(const Options& source) {
    Options result;
    result.opacity = source.opacity;
    result.glow = source.glow;
    result.rounding = source.rounding;
    result.fontScale = source.fontScale;
    result.background = source.background;
    result.backgroundTransparency = source.backgroundTransparency;
    result.backgroundR = source.backgroundR;
    result.backgroundG = source.backgroundG;
    result.backgroundB = source.backgroundB;
    result.border = source.border;
    return result;
}
inline Options options{};
template <class Visitor> void Visit(Options& value, Visitor visit) {
    visit("appearance.opacity", value.opacity);
    visit("appearance.glow", value.glow);
    visit("appearance.rounding", value.rounding);
    visit("appearance.fontScale", value.fontScale);
    visit("appearance.animationSpeed", value.animationSpeed);
    visit("appearance.previewBrightness", value.previewBrightness);
    visit("appearance.background", value.background);
    visit("appearance.backgroundTransparency", value.backgroundTransparency);
    visit("appearance.backgroundR", value.backgroundR);
    visit("appearance.backgroundG", value.backgroundG);
    visit("appearance.backgroundB", value.backgroundB);
    visit("appearance.border", value.border);
    visit("appearance.uiScale", value.uiScale);
    visit("appearance.density", value.density);
    visit("appearance.tabStyle", value.tabStyle);
    visit("appearance.accentEffect", value.accentEffect);
    visit("appearance.previewBackground", value.previewBackground);
    visit("appearance.layoutPreset", value.layoutPreset);
    visit("appearance.tabSlides", value.tabSlides);
    visit("appearance.tabFades", value.tabFades);
}
inline bool Bounds(std::string_view key, double& low, double& high) {
    if (key.substr(0, 11) != "appearance.")
        return false;
    const auto field = key.substr(11);
    low = 0;
    high = 1;
    if (field == "opacity")
        low = .35;
    else if (field == "rounding")
        high = 20;
    else if (field == "fontScale") {
        low = .75;
        high = 1.2;
    } else if (field == "animationSpeed") {
        low = .25;
        high = 3;
    } else if (field == "previewBrightness") {
        low = .3;
        high = 1.8;
    } else if (field == "background")
        high = 7;
    else if (field == "accentEffect")
        high = 3;
    else if (field == "border" || field == "uiScale" || field == "density" || field == "tabStyle" ||
             field == "previewBackground" || field == "layoutPreset")
        high = 2;
    return true;
}
inline float Round(float value) {
    return value * options.rounding / 10.f;
}
inline float Font(float value) {
    return value * std::clamp(options.fontScale, .75f, 1.f);
}
inline float Density() {
    return options.density == 0 ? .8f : options.density == 2 ? 1.2f : 1.f;
}
inline float UiScale() {
    return options.uiScale == 0 ? .85f : options.uiScale == 2 ? 1.15f : 1.f;
}
inline float Split() {
    return options.layoutPreset == 1 ? .6f : options.layoutPreset == 2 ? .4f : .5f;
}
inline float Duration(float value) {
    return value / options.animationSpeed;
}
inline void Reset() {
    options = Options{};
}
} // namespace appearance
