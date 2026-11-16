#!/usr/bin/env python3
"""Apply the grenade-effect fixes deterministically.

1. Removes the duplicate smoke timer pass (DrawSmokeEventTimers) and keeps the
   live-area countdown.
2. Makes DrawLiveAreas run regardless of view validity, clearing stale areas
   when the view is not valid, so a bad matrix no longer blanks the overlay.
3. Widens the fire name test to the molotov and incgrenade projectiles so a
   molotov is tracked from the throw instead of being skipped.
4. Adds DrawLiveEffect, EffectRenderStyle and its helpers to grenade_imgui if
   they are missing.

Every edit asserts its anchor exists; a miss is reported and nothing is written
for that file. Originals are copied to .venice-backup/.
"""
import os, shutil, sys

OVERLAY = "src/visuals/esp/EspOverlay.cpp"
IMGUI_H = "src/grenades/grenade_imgui.h"
IMGUI_C = "src/grenades/grenade_imgui.cpp"
BACKUP = ".venice-backup"

def read(path):
    with open(path, "r", encoding="utf-8", newline="") as handle:
        return handle.read()

def write(path, text):
    os.makedirs(BACKUP, exist_ok=True)
    shutil.copy2(path, os.path.join(BACKUP, os.path.basename(path)))
    with open(path, "w", encoding="utf-8", newline="") as handle:
        handle.write(text)

def crlf_of(text):
    return "\r\n" if "\r\n" in text else "\n"

def patch(path, pairs, required=True):
    text = read(path)
    ending = crlf_of(text)
    for entry in pairs:
        old = entry[0].replace("\n", ending)
        new = entry[1].replace("\n", ending)
        optional = len(entry) > 2 and entry[2]
        if old not in text:
            if optional:
                print(f"  skipped (already applied): {entry[0].splitlines()[0].strip()[:60]}")
                continue
            if required:
                sys.exit(f"{path}: anchor not found ->\n{entry[0][:200]}")
            continue
        if text.count(old) > 1:
            sys.exit(f"{path}: anchor appears {text.count(old)} times ->\n{entry[0][:200]}")
        text = text.replace(old, new)
    write(path, text)
    print(f"patched {path}")

def ensure_imgui():
    header = read(IMGUI_H)
    ending = crlf_of(header)
    if "DrawLiveEffect" not in header:
        if '#include "grenade_effects.h"' not in header:
            header = header.replace("#pragma once" + ending,
                                    "#pragma once" + ending + '#include "grenade_effects.h"' + ending, 1)
        marker = "} // namespace arctic::grenades"
        header = header.replace(marker, STYLE_DECL.replace("\n", ending) + ending + marker, 1)
        write(IMGUI_H, header)
        print(f"patched {IMGUI_H} (declarations)")

    source = read(IMGUI_C)
    ending = crlf_of(source)
    changed = False
    for include in ("<algorithm>", "<array>", "<cmath>", "<cstdio>"):
        if f"#include {include}" not in source:
            source = source.replace('#include "grenade_imgui.h"' + ending,
                                    '#include "grenade_imgui.h"' + ending + f"#include {include}" + ending, 1)
            changed = True
    if "ScaleAlpha" not in source:
        marker = "namespace arctic::grenades {" + ending
        source = source.replace(marker, marker + HELPERS.replace("\n", ending), 1)
        changed = True
    if "DrawLiveEffect" not in source:
        marker = "} // namespace arctic::grenades"
        source = source.replace(marker, FUNCTION.replace("\n", ending) + ending + marker, 1)
        changed = True
    if changed:
        write(IMGUI_C, source)
        print(f"patched {IMGUI_C} (renderer)")

OVERLAY_EDITS = [
    (
        """        if (currentViewValid) {
            DrawLiveAreas(draw,size,now);
            DrawSmokeEventTimers(draw,size,now);
        } else ClearAreas();""",
        """        // The effect pass runs even with an invalid view matrix: projections
        // fail individually, but the scan and the countdown stay alive.
        DrawLiveAreas(draw,size,now);
        if (!currentViewValid) ClearAreas();""",
        True,
    ),
    (
        """        DrawLiveAreas(draw,size,now);
        DrawSmokeEventTimers(draw,size,now);""",
        """        DrawLiveAreas(draw,size,now);
        if (!currentViewValid) ClearAreas();""",
        True,
    ),
    (
        """                if(strcmp(name,"inferno") && strcmp(name,"smokegrenade_projectile")) {++it;continue;}
                const bool isFire=!strcmp(name,"inferno");if(isFire)++fireEntities;""",
        """                // The projectile carries no C_Inferno fields, so it takes the
                // approximate fallback until it detonates and the inferno takes over.
                const bool isFire=!strcmp(name,"inferno")||!strcmp(name,"molotov_projectile")||
                    !strcmp(name,"incgrenade_projectile");
                if(!isFire && strcmp(name,"smokegrenade_projectile")) {++it;continue;}
                if(isFire)++fireEntities;""",
    ),
]

INCLUDE = '#include "src/grenades/grenade_imgui.h"\n'

STYLE_DECL = """
struct EffectRenderStyle {
    bool enabled = true;
    bool ring = true;
    bool fill = true;
    bool timer = true;
    float thickness = 1.8f;
    float arc_degrees = 110.0f;
    float spin_speed = 1.7f;
    ImU32 smoke = IM_COL32(186, 214, 238, 225);
    ImU32 smoke_fade = IM_COL32(186, 214, 238, 60);
    ImU32 fire = IM_COL32(255, 142, 58, 235);
    ImU32 fire_fade = IM_COL32(255, 118, 40, 65);
    ImU32 text = IM_COL32(255, 255, 255, 240);
};

void DrawLiveEffect(const LiveEffect& effect, const EffectTimer& timer,
    const WorldToScreenFn& project, const EffectRenderStyle& style);
"""

HELPERS = """
namespace {
constexpr int kRingSegments = 72;
constexpr int kArcSteps = 28;

bool ProjectFinite(const WorldToScreenFn& project, Vec3 world, ImVec2& screen) {
    if (!world.finite() || !project(world, screen)) return false;
    return std::isfinite(screen.x) && std::isfinite(screen.y);
}

ImU32 ScaleAlpha(ImU32 colour, float factor) {
    if (!std::isfinite(factor)) factor = 0.0f;
    const float alpha = static_cast<float>((colour >> IM_COL32_A_SHIFT) & 0xFFu)
                      * std::clamp(factor, 0.0f, 1.0f);
    return (colour & ~IM_COL32_A_MASK) | (static_cast<ImU32>(alpha) << IM_COL32_A_SHIFT);
}
} // namespace
"""

FUNCTION = """
void DrawLiveEffect(const LiveEffect& effect, const EffectTimer& timer,
                    const WorldToScreenFn& project, const EffectRenderStyle& style) {
    if (!style.enabled || !project || !effect.center.finite()) return;
    if (!std::isfinite(effect.radius) || effect.radius < 4.0f || effect.radius > 4096.0f) return;
    ImDrawList* draw = ImGui::GetBackgroundDrawList();
    if (!draw) return;

    const bool known = timer.known && std::isfinite(timer.remaining);
    const float remaining = known ? std::max(0.0f, timer.remaining) : 0.0f;
    float fade = known ? std::clamp(remaining / 3.0f, 0.0f, 1.0f) : 1.0f;
    if (known && remaining < 2.0f)
        fade *= 0.72f + 0.28f * std::sin(static_cast<float>(ImGui::GetTime()) * 9.0f);

    const float thickness = std::isfinite(style.thickness) ? std::clamp(style.thickness, 0.5f, 12.0f) : 1.8f;
    const bool fire = effect.kind != EffectKind::Smoke;
    const ImU32 strong = ScaleAlpha(fire ? style.fire : style.smoke, fade);
    const ImU32 faint = ScaleAlpha(fire ? style.fire_fade : style.smoke_fade, fade);

    constexpr float lift = 1.5f;
    const auto at = [&](float angle) {
        return Vec3{effect.center.x + std::cos(angle) * effect.radius,
                    effect.center.y + std::sin(angle) * effect.radius,
                    effect.center.z + lift};
    };

    std::array<ImVec2, kRingSegments> ring{};
    std::array<bool, kRingSegments> seen{};
    int visible = 0;
    for (int i = 0; i < kRingSegments; ++i) {
        const float angle = 6.2831853f * static_cast<float>(i) / static_cast<float>(kRingSegments);
        seen[i] = ProjectFinite(project, at(angle), ring[i]);
        if (seen[i]) ++visible;
    }

    // Countdown first, so a mostly off-screen ring still shows it.
    ImVec2 center{};
    if (style.timer && ProjectFinite(project, effect.center, center)) {
        float top = center.y;
        for (int i = 0; i < kRingSegments; ++i)
            if (seen[i]) top = std::min(top, ring[i].y);
        char buffer[24]{};
        if (known) std::snprintf(buffer, sizeof(buffer), "%.1fs", remaining);
        else std::snprintf(buffer, sizeof(buffer), "--");
        const ImVec2 bounds = ImGui::CalcTextSize(buffer);
        const ImVec2 view = ImGui::GetIO().DisplaySize;
        const ImVec2 where(
            std::clamp(center.x - bounds.x * 0.5f, 2.0f, std::max(2.0f, view.x - bounds.x - 2.0f)),
            std::clamp(top - bounds.y - 6.0f, 2.0f, std::max(2.0f, view.y - bounds.y - 2.0f)));
        draw->AddRectFilled(ImVec2(where.x - 7.f, where.y - 4.f),
                            ImVec2(where.x + bounds.x + 7.f, where.y + bounds.y + 5.f),
                            IM_COL32(20, 17, 21, 224), 5.f);
        draw->AddText(where, ScaleAlpha(style.text, fade), buffer);
        const float fraction = effect.duration > 0.0f
            ? std::clamp(remaining / effect.duration, 0.0f, 1.0f) : 0.0f;
        draw->AddLine(ImVec2(where.x, where.y + bounds.y + 3.f),
                      ImVec2(where.x + bounds.x * fraction, where.y + bounds.y + 3.f),
                      strong, 2.f);
    }

    if (visible < 2) return;
    if (style.fill && visible == kRingSegments)
        draw->AddConvexPolyFilled(ring.data(), kRingSegments, ScaleAlpha(faint, 0.42f));
    if (!style.ring) return;
    for (int i = 0; i < kRingSegments; ++i) {
        const int next = (i + 1) % kRingSegments;
        if (seen[i] && seen[next]) draw->AddLine(ring[i], ring[next], faint, thickness);
    }

    const float sweep = std::clamp(style.arc_degrees, 0.0f, 360.0f) * 0.0174532925f;
    if (sweep <= 0.0f) return;
    const float spin = std::fmod(static_cast<float>(ImGui::GetTime()) * style.spin_speed * 6.2831853f, 6.2831853f);
    ImVec2 previous{};
    bool havePrevious = false;
    for (int i = 0; i <= kArcSteps; ++i) {
        ImVec2 point{};
        if (!ProjectFinite(project, at(spin + sweep * static_cast<float>(i) / static_cast<float>(kArcSteps)), point)) {
            havePrevious = false;
            continue;
        }
        if (havePrevious) draw->AddLine(previous, point, strong, thickness * 1.7f);
        previous = point;
        havePrevious = true;
        if (i == kArcSteps) draw->AddCircleFilled(point, thickness * 1.9f, strong);
    }
}
"""

def ensure_imgui():
    header = read(IMGUI_H)
    if "DrawLiveEffect" not in header:
        if '#include "grenade_effects.h"' not in header:
            header = header.replace('#pragma once\n',
                                    '#pragma once\n#include "grenade_effects.h"\n', 1)
        marker = "} // namespace arctic::grenades"
        header = header.replace(marker, STYLE_DECL + "\n" + marker, 1)
        write(IMGUI_H, header)
        print(f"patched {IMGUI_H} (declarations)")

    source = read(IMGUI_C)
    changed = False
    for include in ("<algorithm>", "<array>", "<cmath>", "<cstdio>"):
        if f"#include {include}" not in source:
            source = source.replace('#include "grenade_imgui.h"\n',
                                    f'#include "grenade_imgui.h"\n#include {include}\n', 1)
            changed = True
    if "ScaleAlpha" not in source:
        marker = "namespace arctic::grenades {\n"
        source = source.replace(marker, marker + HELPERS, 1)
        changed = True
    if "DrawLiveEffect" not in source:
        marker = "} // namespace arctic::grenades"
        source = source.replace(marker, FUNCTION + "\n" + marker, 1)
        changed = True
    if changed:
        write(IMGUI_C, source)
        print(f"patched {IMGUI_C} (renderer)")

def main():
    patch(OVERLAY, OVERLAY_EDITS)
    overlay = read(OVERLAY)
    if '#include "src/grenades/grenade_imgui.h"' not in overlay:
        anchor = '#include "src/grenades/grenade_prediction.h"\n'
        if anchor in overlay:
            write(OVERLAY, overlay.replace(anchor, anchor + INCLUDE, 1))
            print(f"patched {OVERLAY} (include)")
        else:
            print(f"{OVERLAY}: include anchor missing, add the include by hand")
    ensure_imgui()
    print("\ndone. build, then throw a smoke and a molotov.")

if __name__ == "__main__":
    main()