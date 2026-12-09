#pragma once
#include "imgui_internal.h"
#include "src/menu/Typography.hpp"
#include "imgui.h"
#include "MenuTheme.hpp"
#include "ControlMetrics.hpp"
#include <algorithm>
#include <string>
#include <cfloat>
#include <cmath>
#include <cstdlib>
#include <cstdio>
#include <cctype>
#include <type_traits>

namespace arctic_ui {
inline bool animationsEnabled = false;
inline void PanelHeading(ImDrawList* draw, ImVec2 at, float width, const char* title, float scale) {
    const float height=arctic_presentation::HeadingSize*scale;
    draw->AddRectFilled(at,{at.x+arctic_presentation::AccentWidth*scale,at.y+19.f*scale},
                        ImGui::GetColorU32(arctic_theme::Accent()));
    draw->PushClipRect(at,{at.x+width,at.y+27.f*scale},true);
    Text(draw,headingFont?headingFont:ImGui::GetFont(),height,{at.x+11.f*scale,at.y},
         ImGui::GetColorU32(arctic_theme::Text()),title);
    draw->PopClipRect();
    draw->AddLine({at.x,at.y+26.f*scale},{at.x+width,at.y+26.f*scale},
                  ImGui::GetColorU32(arctic_theme::Rgb(arctic_presentation::Divider)),scale);
}
inline void GlassRect(ImDrawList* draw, ImVec2 min, ImVec2 max, float radius, ImVec4 top, ImVec4 bottom) {
    const int start = draw->VtxBuffer.Size;
    draw->AddRectFilled(min, max, IM_COL32_WHITE, radius);
    for (int i = start; i < draw->VtxBuffer.Size; ++i) {
        auto& vertex = draw->VtxBuffer[i];
        const float t = std::clamp((vertex.pos.y - min.y) / std::max(1.f, max.y - min.y), 0.f, 1.f);
        vertex.col = ImGui::GetColorU32(ImVec4(top.x + (bottom.x - top.x) * t, top.y + (bottom.y - top.y) * t,
                                               top.z + (bottom.z - top.z) * t, top.w + (bottom.w - top.w) * t));
    }
}
inline void SelectionGlow(ImDrawList* draw, ImVec2 min, ImVec2 max, float scale, float intensity = 1.f) {
    intensity *= .15f;
    const ImU32 colour = ImGui::GetColorU32(arctic_theme::Tone(arctic_theme::Accent(), 1.f, .045f * intensity));
    const int first = draw->VtxBuffer.Size;
    for (int ring = 5; ring > 0; --ring) {
        const float pad = float(ring) * .6f;
        draw->AddRect(
            ImVec2(min.x - pad * scale, min.y - pad * scale), ImVec2(max.x + pad * scale, max.y + pad * scale), colour,
            (appearance::Round(8.f) + pad * (appearance::options.rounding > 0.f ? 1.f : 0.f)) * scale, 0, 2.f * scale);
    }
    if (arctic_theme::rgbEnabled)
        arctic_theme::ShadeAccent(draw, first, 3.f);
}
inline void GradientRect(ImDrawList* draw, ImVec2 min, ImVec2 max, float rounding, ImU32 left, ImU32 right) {
    const int first = draw->VtxBuffer.Size;
    draw->AddRectFilled(min, max, left, rounding);
    const float width = std::max(1.f, max.x - min.x);
    for (int i = first; i < draw->VtxBuffer.Size; ++i) {
        ImDrawVert& vertex = draw->VtxBuffer[i];
        const float t = std::clamp((vertex.pos.x - min.x) / width, 0.f, 1.f);
        ImU32 colour = 0;
        for (int shift : {IM_COL32_R_SHIFT, IM_COL32_G_SHIFT, IM_COL32_B_SHIFT, IM_COL32_A_SHIFT}) {
            const int a = (left >> shift) & 255, b = (right >> shift) & 255;
            const float coverage = shift == IM_COL32_A_SHIFT && (left & IM_COL32_A_MASK)
                                       ? float(vertex.col >> IM_COL32_A_SHIFT) / float(left >> IM_COL32_A_SHIFT)
                                       : 1.f;
            colour |= ImU32((a + (b - a) * t) * coverage + .5f) << shift;
        }
        vertex.col = colour;
    }
}

// Rows are the unit of card height. Bodies are sized from a row budget rather
// than from their own content, so sibling cards in a grid row are always the
// same height and the end shadow terminates every card identically.
inline constexpr int kPanelBodyRows = 5;

inline float PanelRowPitch() {
    return arctic_controls::Grid(arctic_controls::FrameHeight) + arctic_controls::LayoutGrid(ui::ROW_GAP);
}
inline float PanelBodyHeight(int rows = kPanelBodyRows) {
    const int budget = rows > 0 ? rows : kPanelBodyRows;
    return PanelRowPitch() * float(budget) + arctic_controls::Grid(ui::CARD_PAD);
}

// Use the scroll body's remaining range, but paint to the owning card edge.
// Draw on the body's list after its controls and explicitly clip to the card,
// not the inset content region. This keeps the fade continuous across margins.
inline void ScrollEndShadow(float scale, float height = arctic_presentation::FadeHeight, bool coverParentCard = false) {
    const auto* body = ImGui::GetCurrentWindow();
    const auto* card = coverParentCard && body->ParentWindow ? body->ParentWindow : body;
    if (body->ScrollMax.y <= .5f || body->Size.y <= 2.f) return;
    const float inset = std::max(1.f, card->WindowBorderSize);
    const float left = card->Pos.x + inset, right = card->Pos.x + card->Size.x - inset;
    const float top = std::max(body->InnerClipRect.Min.y, card->Pos.y + inset);
    const float bottom = std::min(body->InnerClipRect.Max.y, card->Pos.y + card->Size.y - inset);
    const float fade = std::min(height * scale, (bottom - top) * .28f);
    if (fade <= 0 || right <= left) return;
    auto* draw = ImGui::GetWindowDrawList();
    draw->PushClipRect(card->OuterRectClipped.Min, card->OuterRectClipped.Max, false);
    auto edge = [&](bool upper, float distance) {
        float strength = std::clamp(distance / std::max(1.f, 30.f * scale), 0.f, 1.f);
        strength = strength * strength * (3.f - 2.f * strength);
        if (strength <= 0.f) return;
        const float a = upper ? top : bottom - fade, b = upper ? top + fade : bottom;
        const int first = draw->VtxBuffer.Size;
        const float rounding = upper ? 0.f : std::max(0.f, card->WindowRounding - inset);
        draw->AddRectFilled({left,a}, {right,b}, IM_COL32_WHITE, rounding,
                            upper ? ImDrawFlags_None : ImDrawFlags_RoundCornersBottom);
        for (int i=first;i<draw->VtxBuffer.Size;++i) {
            auto& v=draw->VtxBuffer[i];
            const float t=std::clamp((v.pos.y-a)/fade,0.f,1.f);
            const float coverage=float((v.col>>IM_COL32_A_SHIFT)&255)/255.f;
            v.col=IM_COL32(0,0,0,int(255.f*.48f*ImGui::GetStyle().Alpha*strength*(upper?1.f-t:t)*coverage));
        }
    };
    edge(true,body->Scroll.y);
    edge(false,body->ScrollMax.y-body->Scroll.y);
    draw->PopClipRect();
}

// Call immediately after BeginChild() on children using NoScrollWithMouse.
// Wheel input builds a destination and eases toward it, while direct navigation,
// SetScrollHereY(), filtering and content-size changes remain authoritative.
// Middle-drag pans the scroll surface; left clicks remain reserved for widgets.
inline void SmoothChildScroll(float scale) {
    ImGuiStorage* storage = ImGui::GetStateStorage();
    const ImGuiID base = ImGui::GetID("##arcticSmoothScroll");
    const ImGuiID targetId = base ^ 0x51A9u;
    const ImGuiID appliedId = base ^ 0x726Du;
    const ImGuiID activeId = base ^ 0x93C1u;
    const ImGuiID dragId = base ^ 0x2F17u;
    const ImGuiID anchorId = base ^ 0x4A63u;
    const float current = ImGui::GetScrollY();
    const float maximum = ImGui::GetScrollMaxY();

    const ImGuiIO& io = ImGui::GetIO();
    const bool hoverScrollSurface =
        ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows | ImGuiHoveredFlags_NoPopupHierarchy);

    bool dragging = storage->GetBool(dragId, false);
    if (dragging && (!ImGui::IsMouseDown(ImGuiMouseButton_Middle) || maximum <= 0.f))
        dragging = false;
    if (!dragging && hoverScrollSurface && maximum > 0.f && ImGui::IsMouseClicked(ImGuiMouseButton_Middle)) {
        dragging = true;
        storage->SetFloat(anchorId, io.MousePos.y);
    }
    storage->SetBool(dragId, dragging);

    if (dragging && maximum > 0.f) {
        // 1:1 panning: the content follows the cursor, no easing, so the
        // document does not lag behind the hand.
        const float anchor = storage->GetFloat(anchorId, io.MousePos.y);
        const float delta = io.MousePos.y - anchor;
        storage->SetFloat(anchorId, io.MousePos.y);
        if (delta != 0.f) {
            const float panned = std::clamp(current - delta, 0.f, maximum);
            ImGui::SetScrollY(panned);
            storage->SetFloat(targetId, panned);
            storage->SetFloat(appliedId, panned);
            storage->SetBool(activeId, false);
        }
        return; // the drag owns the scroll this frame
    }
    storage->SetFloat(anchorId, io.MousePos.y);

    bool active = storage->GetBool(activeId, false);
    float target = storage->GetFloat(targetId, current);
    const float lastApplied = storage->GetFloat(appliedId, current);

    // A scroll position that did not come from our previous command belongs to
    // keyboard navigation or a widget's SetScrollHereY request. Adopt it.
    if (active && std::abs(current - lastApplied) > 1.f * scale) {
        target = current;
        active = false;
    }
    target = std::clamp(target, 0.f, maximum);

    // Accordion children are part of this scroll surface. Accept wheel input
    // over them as well as over the parent, but leave floating popups alone.
    const float wheel = hoverScrollSurface && !io.KeyShift ? io.MouseWheel : 0.f;
    if (maximum > 0.f && wheel != 0.f) {
        if (!active)
            target = current;
        target = std::clamp(target - wheel * 72.f * scale, 0.f, maximum);
        active = true;
    }

    float next = current;
    if (active) {
        const float response =
            1.f - std::exp(-15.f * appearance::options.animationSpeed * std::min(io.DeltaTime, .05f));
        next = current + (target - current) * response;
        if (std::abs(target - next) <= .35f * scale) {
            next = target;
            active = false;
        }
        if (active && std::abs(next - current) < 1.f)
            next = current + std::clamp(target - current, -1.f, 1.f);
        ImGui::SetScrollY(next);
    }
    storage->SetFloat(targetId, target);
    storage->SetFloat(appliedId, next);
    storage->SetBool(activeId, active);
}

// Keep the card heading in its parent; only this body participates in scrolling.
// The outer card can supply its remaining height; the row budget remains
// available for independent callers with fixed-size bodies.
inline bool BeginPanelBody(float scale, int rows = kPanelBodyRows, bool fillAvailableHeight = false) {
    // Use the card's physical interior edge rather than its content extent,
    // which can retain a previous frame's scrollable height.
    const auto* card = ImGui::GetCurrentWindow();
    const float bottom = std::min(card->InnerRect.Max.y,
                                  card->Pos.y + card->Size.y - std::max(1.f, card->WindowBorderSize));
    const float height = fillAvailableHeight
        ? std::max(1.f, std::floor(bottom - ImGui::GetCursorScreenPos().y))
        : PanelBodyHeight(rows);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {0, 0});
    const bool visible = ImGui::BeginChild("##panelBody", {0, height}, 0,
                                           ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoScrollbar |
                                               ImGuiWindowFlags_NoScrollWithMouse);
    if (visible)
        SmoothChildScroll(scale);
    ImGui::PopStyleVar();
    return visible;
}
inline float EndPanelBody(float scale) {
    ImGui::Dummy({0, arctic_controls::LayoutGrid(arctic_controls::compactRows ? 6.f : arctic_presentation::Padding)});
    const float contentPx = ImGui::GetCursorPosY();
    const float contentHeight = contentPx / scale;
    // The final control retains bottom padding after the edge fade disappears.
    ScrollEndShadow(scale, 18.f, true);
    ImGui::EndChild();
    return contentHeight;
}

// Native button behaviour preserves pointer, keyboard and disabled-state handling.
inline void DrawSwitch(ImVec2 min, ImVec2 max, bool value, float scale) {
    auto* draw = ImGui::GetWindowDrawList();
    auto* storage = ImGui::GetStateStorage();
    const ImGuiID key = ImGui::GetItemID() ^ 0x7139u;
    const float target = value ? 1.f : 0.f;
    const float previous = storage->GetFloat(key, target);
    const float progress = animationsEnabled
        ? target + (previous-target)*std::exp(-18.f*appearance::options.animationSpeed*ImGui::GetIO().DeltaTime)
        : target;
    storage->SetFloat(key, progress);
    const ImVec4 off = arctic_theme::Rgb(0x303034), on = arctic_theme::Toggle();
    ImVec4 colour{off.x+(on.x-off.x)*progress,off.y+(on.y-off.y)*progress,off.z+(on.z-off.z)*progress,1.f};
    if (ImGui::IsItemHovered()) { colour.x+=.035f; colour.y+=.035f; colour.z+=.035f; }
    const int first=draw->VtxBuffer.Size;
    draw->AddRectFilled(min,max,ImGui::GetColorU32(colour),(max.y-min.y)*.5f);
    if(value && arctic_theme::rgbEnabled) arctic_theme::ShadeAccent(draw,first);
    const float radius=arctic_controls::Grid(ui::TOGGLE_KNOB*.5f);
    const float inset=arctic_controls::Grid(arctic_controls::ToggleInset);
    const ImVec2 knob{min.x+inset+radius+(max.x-min.x-2*(inset+radius))*progress,(min.y+max.y)*.5f};
    draw->AddCircleFilled(knob,radius,ImGui::GetColorU32(value?arctic_theme::Text():arctic_theme::Muted()),24);
    if(ImGui::IsItemFocused())
        draw->AddRect({min.x-2*scale,min.y-2*scale},{max.x+2*scale,max.y+2*scale},
                       ImGui::GetColorU32(arctic_theme::HoverAccent()),11*scale,0,scale);
}
inline bool Toggle(const char* id, ImVec2 position, bool* value, float scale) {
    scale = arctic_controls::scale;
    ImGui::SetCursorScreenPos(position);
    const bool changed =
        ImGui::InvisibleButton(id, ImVec2(arctic_controls::Grid(ui::TOGGLE_W), arctic_controls::Grid(ui::TOGGLE_H)),
                               ImGuiButtonFlags_EnableNav);
    if (changed)
        *value = !*value;
    DrawSwitch(ImGui::GetItemRectMin(), ImGui::GetItemRectMax(), *value, scale);
    return changed;
}
inline bool MoreButton(const char* id, ImVec2 position, float scale) {
    scale = arctic_controls::scale;
    ImGui::SetCursorScreenPos(position);
    const bool pressed = ImGui::InvisibleButton(
        id, ImVec2(arctic_controls::Grid(ui::DOTS_W), arctic_controls::Grid(ui::SWATCH_H)), ImGuiButtonFlags_EnableNav);
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const ImU32 colour = ImGui::GetColorU32(ImGui::IsItemHovered() ? ImGuiCol_Text : ImGuiCol_TextDisabled);
    for (int i = 0; i < 3; ++i)
        draw->AddCircleFilled(ImVec2(position.x + arctic_controls::Grid(ui::DOTS_W * .5f) + 5 * (i - 1) * scale,
                                     position.y + arctic_controls::Grid(ui::SWATCH_H * .5f)),
                              1.4f * scale, colour, 12);
    return pressed;
}
inline bool ColourControls(const char* id, ImVec2 right, ImVec4 colour, float scale) {
    const float width = arctic_controls::Grid(ui::SWATCH_W);
    const float height = arctic_controls::Grid(ui::SWATCH_H);
    const float gap = arctic_controls::Grid(ui::DOT_GAP);
    const ImVec2 swatch{right.x - width, right.y};
    const ImVec2 dots{swatch.x - gap - arctic_controls::Grid(ui::DOTS_W), right.y};
    char hex[8];
    const auto rgb = ImGui::ColorConvertFloat4ToU32(colour);
    std::snprintf(hex, sizeof(hex), "#%02X%02X%02X", unsigned(rgb >> IM_COL32_R_SHIFT) & 255,
                  unsigned(rgb >> IM_COL32_G_SHIFT) & 255, unsigned(rgb >> IM_COL32_B_SHIFT) & 255);
    auto* font = ImGui::GetFont();
    const float fontSize = arctic_controls::LabelSize * arctic_controls::scale;
    const auto text = font->CalcTextSizeA(fontSize, FLT_MAX, 0, hex);
    auto* draw = ImGui::GetWindowDrawList();
    arctic_ui::Text(draw, font, fontSize, {dots.x - gap - text.x, right.y + (height - text.y) * .5f},
                    ImGui::GetColorU32(ImGuiCol_TextDisabled), hex);
    ImGui::PushID(id);
    const bool more = MoreButton("##more", dots, scale);
    ImGui::SetCursorScreenPos(swatch);
    const bool picked = ImGui::InvisibleButton("##swatch", {width, height}, ImGuiButtonFlags_EnableNav);
    const ImVec2 centre{swatch.x + width * .5f, swatch.y + height * .5f};
    const float radius = height * .4f;
    draw->AddCircleFilled(centre, radius, ImGui::GetColorU32(colour));
    draw->AddCircle(centre, radius, ImGui::GetColorU32(ImGuiCol_Border));
    ImGui::PopID();
    return more || picked;
}
inline bool Button(const char* label, ImVec2 size = {}) {
    return ImGui::Button(label, size);
}
inline float DropdownHeight() {
    return arctic_controls::Grid(arctic_controls::FrameUnits());
}

inline float AccordionIndent() {
    return arctic_controls::Grid(ui::CARD_PAD);
}

// Shared profile popup row: fixed geometry and vertically centred label.
inline constexpr float ProfileRowUnits = 28.f;
inline void ProfileRowDots(ImDrawList* draw, ImVec2 at, float width, float scale, ImU32 ink) {
    const float cx = at.x+width-14.f*scale;
    const float cy = at.y+ProfileRowUnits*scale*.5f;
    for (int i=-1;i<=1;++i)
        draw->AddCircleFilled({cx+i*4.f*scale,cy},1.25f*scale,ink,12);
}
inline bool ProfileMenuRow(const char* id, const char* label, bool selected, float scale,
                           bool accentSwatch = false, bool* accentPressed = nullptr) {
    const float h = ProfileRowUnits*scale;
    const float w = std::max(1.f,ImGui::GetContentRegionAvail().x);
    const ImVec2 at = ImGui::GetCursorScreenPos();
    auto* draw = ImGui::GetWindowDrawList();
    ImGui::PushID(id);
    const float swatchWidth = accentSwatch ? h : 0.f;
    const float mainWidth = std::max(1.f,w-swatchWidth-h);
    bool hovered = false, dotsPressed = false, swatchHovered = false;
    // Appearance uses leading dots and a trailing independent colour swatch.
    if (accentSwatch) {
        dotsPressed = ImGui::InvisibleButton("##more",{h,h},ImGuiButtonFlags_EnableNav);
        hovered = ImGui::IsItemHovered();
        ImGui::SameLine(0.f,0.f);
    }
    const bool mainPressed = ImGui::InvisibleButton("##label",{mainWidth,h},ImGuiButtonFlags_EnableNav);
    hovered = hovered || ImGui::IsItemHovered();
    if (accentPressed) *accentPressed = false;
    ImGui::SameLine(0.f,0.f);
    if (accentSwatch) {
        const bool pressed = ImGui::InvisibleButton("##swatch",{h,h},ImGuiButtonFlags_EnableNav);
        if (accentPressed) *accentPressed = pressed;
        swatchHovered = ImGui::IsItemHovered();
        hovered = hovered || swatchHovered;
    } else {
        dotsPressed = ImGui::InvisibleButton("##more",{h,h},ImGuiButtonFlags_EnableNav);
        hovered = hovered || ImGui::IsItemHovered();
    }
    const ImVec2 end(at.x+w,at.y+h);
    const float rounding = appearance::Round(7.f)*scale;
    if (selected || hovered) {
        draw->AddRectFilled(at,end,ImGui::GetColorU32(arctic_theme::Translucent(
            arctic_theme::Accent(),selected?.20f:.10f)),rounding);
        if (selected)
            draw->AddRect(at,end,ImGui::GetColorU32(arctic_theme::Translucent(arctic_theme::Accent(),.65f)),rounding);
    }
    const ImU32 ink = ImGui::GetColorU32(arctic_theme::Text());
    const float labelLeft = at.x+(accentSwatch ? h : 0.f);
    draw->PushClipRect({labelLeft,at.y},{labelLeft+mainWidth,at.y+h},true);
    Text(draw,ImGui::GetFont(),ImGui::GetFontSize(),
         {labelLeft+9.f*scale,at.y+(h-ImGui::GetFontSize())*.5f},ink,label);
    draw->PopClipRect();
    if (accentSwatch) {
        const ImVec2 center(at.x+w-h*.5f,at.y+h*.5f);
        draw->AddCircleFilled(center,7.f*scale,ImGui::GetColorU32(arctic_theme::Accent()),32);
        draw->AddCircle(center,8.5f*scale,ImGui::GetColorU32(swatchHovered?arctic_theme::Text():arctic_theme::Border()),32,scale);
    }
    ProfileRowDots(draw,at,accentSwatch ? h : w,scale,ink);
    ImGui::PopID();
    return mainPressed || dotsPressed;
}

inline void DrawChevron(ImVec2 center, bool down, ImU32 ink) {
    const float scale = arctic_controls::scale;
    const float halfWidth = 4.f * scale, halfHeight = 2.5f * scale;
    const ImVec2 points[] = {
        down ? ImVec2(center.x - halfWidth, center.y - halfHeight)
             : ImVec2(center.x - halfHeight, center.y - halfWidth),
        down ? ImVec2(center.x, center.y + halfHeight) : ImVec2(center.x + halfHeight, center.y),
        down ? ImVec2(center.x + halfWidth, center.y - halfHeight)
             : ImVec2(center.x - halfHeight, center.y + halfWidth),
    };
    ImGui::GetWindowDrawList()->AddPolyline(points, 3, ink, 0, 1.25f * scale);
}

inline bool UnhookAction() {
    ImGui::TextWrapped("Detach ARCTIC from the game and close its menu.");
    ImGui::Dummy({0, arctic_controls::Grid(ui::ROW_GAP)});
    ImGui::PushStyleColor(ImGuiCol_Button, arctic_theme::Tone(arctic_theme::Accent(), .52f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, arctic_theme::Tone(arctic_theme::Accent(), .72f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, arctic_theme::Accent());
    const bool pressed = Button("Unhook", {-1, DropdownHeight()});
    ImGui::PopStyleColor(3);
    return pressed;
}

inline bool DropdownButton(const char* id, const char* label, float width, float scale, bool folder = false) {
    scale = arctic_controls::scale;
    const float height=folder ? arctic_controls::Grid(arctic_controls::FrameHeight) : DropdownHeight();
    ImGui::PushFont(ImGui::GetFont(), arctic_controls::LabelSize * scale);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, appearance::Round(arctic_presentation::ControlRadius) * scale);
    ImGui::PushStyleVar(ImGuiStyleVar_ButtonTextAlign, ImVec2(folder ? .23f : .5f, .5f));
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,
                        ImVec2(8.f*scale,std::max(0.f,(height-ImGui::GetFontSize())*.5f)));
    ImGui::PushStyleColor(ImGuiCol_Button, arctic_theme::Button());
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, arctic_theme::Tone(arctic_theme::Button(), 1.2f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, arctic_theme::Tone(arctic_theme::Button(), 1.4f));
    const std::string text = std::string(label) + "###" + id;
    const bool pressed = Button(text.c_str(), ImVec2(width, height));
    const ImVec2 min = ImGui::GetItemRectMin(), max = ImGui::GetItemRectMax();
    if(folder) {
        const ImVec2 at{min.x+14.f*scale,(min.y+max.y)*.5f-7.f*scale};
        const ImVec2 points[]={{at.x,at.y},{at.x+6*scale,at.y},{at.x+9*scale,at.y+3*scale},
            {at.x+19*scale,at.y+3*scale},{at.x+19*scale,at.y+14*scale},{at.x,at.y+14*scale}};
        ImGui::GetWindowDrawList()->AddPolyline(points,6,ImGui::GetColorU32(arctic_theme::Text()),
                                               ImDrawFlags_Closed,1.5f*scale);
    }
    DrawChevron({max.x - 12.f * scale, (min.y + max.y) * .5f}, true, ImGui::GetColorU32(arctic_theme::Muted()));
    ImGui::PopStyleColor(3);
    ImGui::PopStyleVar(3);
    ImGui::PopFont();
    return pressed;
}
// Per-parent, per-ID opening time. No animation state is shared between controls.
inline float DropdownFade(const char* id, bool open) {
    auto* storage = ImGui::GetStateStorage();
    const ImGuiID key = ImGui::GetID(id);
    const ImGuiID frameKey = key ^ 0x2C948AF1u, timeKey = key ^ 0x79D415E3u;
    const int frame = ImGui::GetFrameCount();
    if (!open) {
        storage->SetInt(frameKey, -100);
        return 1.f;
    }
    const int previous = storage->GetInt(frameKey, -100);
    const float now = float(ImGui::GetTime());
    if (previous < frame - 1)
        storage->SetFloat(timeKey, now);
    storage->SetInt(frameKey, frame);
    const float t =
        std::clamp((now - storage->GetFloat(timeKey, now)) / std::max(.06f, appearance::Duration(.16f)), 0.f, 1.f);
    return .18f + .82f * t * t * (3.f - 2.f * t);
}
inline ImVec4 DropdownSurface() {
    return arctic_theme::Tone(arctic_theme::Panel(), .78f, appearance::options.opacity);
}
// Invalidate every panel's transient accordion state when the menu reopens.
// An epoch avoids retaining pointers to individual ImGui window storage.
inline int accordionEpoch = 0;
inline int accordionMenuFrame = -1;
inline void CloseAccordions() {
    accordionMenuFrame = -1;
}
inline bool BeginAccordionFrame() {
    const int frame = ImGui::GetFrameCount();
    const bool reopened = accordionMenuFrame < 0 || frame > accordionMenuFrame + 1 || frame < accordionMenuFrame;
    if (reopened)
        ++accordionEpoch;
    accordionMenuFrame = frame;
    return reopened;
}
// One active settings section per parent panel. The header never changes feature enablement.
inline bool AccordionTrigger(const char* id, ImVec2 at, float width, float height, float scale, bool reveal = false) {
    auto* storage = ImGui::GetStateStorage();
    const ImGuiID group = ImGui::GetID("##arcticAccordionActive");
    const ImGuiID key = ImGui::GetID(id);
    const ImGuiID epochKey = group ^ 0x1B452FC9u;
    if (storage->GetInt(epochKey, -1) != accordionEpoch) {
        storage->SetInt(epochKey, accordionEpoch);
        storage->SetInt(group, 0);
    }
    ImGuiID active = static_cast<ImGuiID>(storage->GetInt(group, 0));
    if (reveal)
        active = key;
    const ImVec2 saved = ImGui::GetCursorScreenPos();
    ImGui::SetCursorScreenPos(at);
    ImGui::PushID(id);
    if (ImGui::InvisibleButton("##expand", {width, height}, ImGuiButtonFlags_EnableNav))
        active = active == key ? 0 : key;
    const bool hovered = ImGui::IsItemHovered();
    ImGui::PopID();
    storage->SetInt(group, static_cast<int>(active));
    const bool open = active == key;
    const ImU32 ink = ImGui::GetColorU32(open      ? arctic_theme::Accent()
                                         : hovered ? arctic_theme::Text()
                                                   : arctic_theme::Muted());
    DrawChevron({at.x + AccordionIndent() * .5f, at.y + height * .5f}, open, ink);
    ImGui::SetCursorScreenPos(saved);
    return open;
}
// Transparent, indented options with an accent guide and animated height.
template <class Render> inline void ExpandedOptions(const char* id, bool open, float scale, Render&& render) {
    auto* storage = ImGui::GetStateStorage();
    const ImGuiID key = ImGui::GetID(id);
    const ImGuiID progressKey = key ^ 0x65AC041Bu, frameKey = key ^ 0x314BC829u;
    const ImGuiID heightKey = key ^ 0x3A82C415u;
    const int frame = ImGui::GetFrameCount();
    float progress = storage->GetFloat(progressKey, 0.f);
    const ImGuiID epochKey = key ^ 0x73C12E49u;
    if (storage->GetInt(frameKey, -100) < frame - 1 || storage->GetInt(epochKey, -1) != accordionEpoch)
        progress = 0.f;
    storage->SetInt(epochKey, accordionEpoch);
    storage->SetInt(frameKey, frame);
    const float step = std::min(ImGui::GetIO().DeltaTime, .05f) / std::max(.06f, appearance::Duration(.16f));
    progress = std::clamp(progress + (open ? step : -step), 0.f, 1.f);
    storage->SetFloat(progressKey, progress);
    if (!open && progress <= 0.f)
        return;
    const float fade = std::max(.01f, progress * progress * (3.f - 2.f * progress));
    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, ImGui::GetStyle().Alpha * fade);
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 0.f);
    ImGui::PushStyleVar(ImGuiStyleVar_ChildBorderSize, 0.f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(18.f * scale, 5.f * scale));
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0, 0, 0, 0));
    const float measuredHeight = storage->GetFloat(heightKey, 0.f);
    if (measuredHeight > 0.f && progress < 1.f)
        ImGui::SetNextWindowSizeConstraints({0.f, 0.f}, {FLT_MAX, std::max(1.f, measuredHeight * fade)});
    if (ImGui::BeginChild(id, ImVec2(0.f, 0.f), ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_AlwaysUseWindowPadding,
                          ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse |
                              (open ? ImGuiWindowFlags_None : ImGuiWindowFlags_NoInputs))) {
        if (!open)
            ImGui::BeginDisabled();
        render();
        if (!open)
            ImGui::EndDisabled();
        const ImVec2 pos = ImGui::GetWindowPos();
        const float contentHeight = ImGui::GetCursorScreenPos().y - pos.y + 5.f * scale;
        // Do not let clipped transition frames replace the fully measured height.
        if (progress >= 1.f || measuredHeight <= 0.f)
            storage->SetFloat(heightKey, std::max(12.f * scale, contentHeight));
        const float h = ImGui::GetWindowHeight();
        if (h > 8.f * scale)
            ImGui::GetWindowDrawList()->AddLine({pos.x + 5.f * scale, pos.y + 4.f * scale},
                                                {pos.x + 5.f * scale, pos.y + h - 4.f * scale},
                                                ImGui::GetColorU32(arctic_theme::Accent()), 1.5f * scale);
    }
    ImGui::EndChild();
    ImGui::PopStyleColor();
    ImGui::PopStyleVar(4);
}
inline bool BeginDropdownPopup(const char* id, ImVec2 at, float width, float height, float scale) {
    const bool open = ImGui::IsPopupOpen(id);
    const float fade = DropdownFade(id, open);
    if (!open)
        return false;
    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, ImGui::GetStyle().Alpha * fade);
    ImGui::SetNextWindowPos(ImVec2(at.x, at.y + height + 6 * scale), ImGuiCond_Appearing);
    ImGui::SetNextWindowSizeConstraints(ImVec2(width, 0), ImVec2(width, FLT_MAX));
    ImGui::PushStyleVar(ImGuiStyleVar_PopupRounding, appearance::Round(10) * scale);
    ImGui::PushStyleVar(ImGuiStyleVar_PopupBorderSize, scale);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(8 * scale, 8 * scale));
    ImGui::PushStyleVar(ImGuiStyleVar_SelectableTextAlign, ImVec2(.5f, .5f));
    ImGui::PushStyleVar(ImGuiStyleVar_SelectableRounding, appearance::Round(5) * scale);
    ImGui::PushStyleColor(ImGuiCol_PopupBg, DropdownSurface());
    ImGui::PushStyleColor(ImGuiCol_Border, arctic_theme::Border());
    ImGui::PushStyleColor(ImGuiCol_HeaderHovered, arctic_theme::Translucent(arctic_theme::Accent(), .30f));
    if (ImGui::BeginPopup(id, ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoScrollbar))
        return true;
    ImGui::PopStyleColor(3);
    ImGui::PopStyleVar(6);
    return false;
}
inline void EndDropdownPopup() {
    ImGui::EndPopup();
    ImGui::PopStyleColor(3);
    ImGui::PopStyleVar(6);
}
inline float ControlFramePaddingY() {
    return std::max(0.f, (DropdownHeight() - ImGui::GetFontSize()) * .5f);
}

inline void BeginSliderStyle(float scale) {
    scale = arctic_controls::scale;
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(0, ControlFramePaddingY()));
    ImGui::PushStyleVar(ImGuiStyleVar_GrabMinSize, 14.f * scale);
    for (ImGuiCol colour : {ImGuiCol_FrameBg, ImGuiCol_FrameBgHovered, ImGuiCol_FrameBgActive, ImGuiCol_SliderGrab,
                            ImGuiCol_SliderGrabActive})
        ImGui::PushStyleColor(colour, ImVec4(0, 0, 0, 0));
}

inline void EndSliderStyle(float progress, float scale) {
    scale = arctic_controls::scale;
    const bool hovered = ImGui::IsItemHovered(), active = ImGui::IsItemActive();
    const ImVec2 min = ImGui::GetItemRectMin(), max = ImGui::GetItemRectMax();
    ImGui::PopStyleColor(5);
    ImGui::PopStyleVar(2);
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const float left = min.x + 9.f * scale, right = max.x - 9.f * scale;
    const float y = (min.y + max.y) * .5f;
    progress = std::clamp(progress, 0.f, 1.f);
    const float x = left + (right - left) * progress;
    draw->AddRectFilled(ImVec2(left, y - arctic_controls::Grid(ui::TRACK_H * .5f)),
                        ImVec2(right, y + arctic_controls::Grid(ui::TRACK_H * .5f)),
                        ImGui::GetColorU32(arctic_theme::Surface(3.f)), appearance::Round(2.f) * scale);
    const int fillStart = draw->VtxBuffer.Size;
    if (progress > 0.f)
        GradientRect(draw, ImVec2(left, y - arctic_controls::Grid(ui::TRACK_H * .5f)),
                     ImVec2(x, y + arctic_controls::Grid(ui::TRACK_H * .5f)), appearance::Round(2.f) * scale,
                     ImGui::GetColorU32(arctic_theme::Tone(arctic_theme::Accent(), .85f)),
                     ImGui::GetColorU32(arctic_theme::Accent()));

    if (arctic_theme::rgbEnabled)
        arctic_theme::ShadeAccent(draw, fillStart, 2.f);
    draw->AddCircleFilled(ImVec2(x, y), arctic_controls::Grid(ui::THUMB_D * .5f),
                          (arctic_theme::rgbEnabled ? ImGui::GetColorU32(arctic_theme::Spectrum({x, y}))
                                                    : ImGui::GetColorU32(IM_COL32(242, 246, 255, 255))));
    draw->AddCircle(ImVec2(x, y), arctic_controls::Grid(ui::THUMB_D * .5f),
                    ImGui::GetColorU32(hovered || active ? arctic_theme::HoverAccent() : arctic_theme::Accent()), 0,
                    scale);
}

inline bool SliderFloat(const char* id, float* value, float min, float max, float scale) {
    BeginSliderStyle(scale);
    const bool changed = ImGui::SliderFloat(id, value, min, max, "", ImGuiSliderFlags_NoInput);
    EndSliderStyle(max > min ? (*value - min) / (max - min) : 0.f, scale);
    return changed;
}

inline bool SliderInt(const char* id, int* value, int min, int max, float scale) {
    BeginSliderStyle(scale);
    const bool changed = ImGui::SliderInt(id, value, min, max, "", ImGuiSliderFlags_NoInput);
    EndSliderStyle(max > min ? float(*value - min) / float(max - min) : 0.f, scale);
    return changed;
}

inline void SliderValue(const char* text, ImVec2 right, float scale, ImU32 colour) {
    scale = arctic_controls::scale;
    ImFont* font = ImGui::GetFont();
    const float size = 11.f * scale;
    const ImVec2 measured = font->CalcTextSizeA(size, 10000.f, 0.f, text);
    arctic_ui::Text(ImGui::GetWindowDrawList(), font, size, ImVec2(right.x - measured.x, right.y),
                    ImGui::GetColorU32(colour), text);
}

struct ScalarEditor {
    ImGuiContext* context = nullptr;
    ImGuiID id = 0;
    int frame = -1;
    bool focus = false;
    double original = 0;
    char text[64]{};
};
inline ScalarEditor scalarEditor;

// Edits the numeric label without changing the slider's layout. Values are
// committed on Enter/click-away, clamped to the slider range, and cancelled by Esc.
template <class T>
inline bool SliderValue(const char* id, const char* text, ImVec2 right, float scale, ImU32 colour, T* value, T min,
                        T max, float displayScale = 1.f) {
    scale = arctic_controls::scale;
    const ImVec2 cursor = ImGui::GetCursorScreenPos();
    const int frame = ImGui::GetFrameCount();
    auto& edit = scalarEditor;
    if (edit.context != ImGui::GetCurrentContext() || edit.frame < frame - 1)
        edit.id = 0;
    ImGui::PushID(id);
    ImGui::PushID(value);
    const ImGuiID widget = ImGui::GetID("##number");
    if (edit.id == widget && double(*value) != edit.original)
        edit.id = 0;
    const float textWidth = ImGui::GetFont()->CalcTextSizeA(11.f * scale, FLT_MAX, 0, text).x;
    const float width = std::max(arctic_controls::Grid(ui::VALUE_W), textWidth + 8.f * scale);
    const ImVec2 at(right.x - width, right.y - scale);
    bool changed = false;
    ImGui::SetCursorScreenPos(at);
    if (edit.id == widget) {
        edit.frame = frame;
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(4 * scale, 0));
        ImGui::SetNextItemWidth(width);
        const bool opening = edit.focus;
        if (opening) {
            ImGui::SetKeyboardFocusHere();
            edit.focus = false;
        }
        const bool entered = ImGui::InputText("##number", edit.text, sizeof(edit.text),
                                              ImGuiInputTextFlags_AutoSelectAll | ImGuiInputTextFlags_EnterReturnsTrue |
                                                  ImGuiInputTextFlags_CharsScientific);
        const bool disabled = (ImGui::GetItemFlags() & ImGuiItemFlags_Disabled) != 0;
        const bool escaped = ImGui::IsKeyPressed(ImGuiKey_Escape, false);
        if (entered || (!opening && ImGui::IsItemDeactivated()) || disabled) {
            if (!escaped && !disabled) {
                char* end = nullptr;
                const double parsed = std::strtod(edit.text, &end);
                const bool parsedAny = end != edit.text;
                while (end && std::isspace(static_cast<unsigned char>(*end)))
                    ++end;
                const double number = parsed / displayScale;
                const bool whole = !std::is_integral_v<T> || std::trunc(number) == number;
                if (parsedAny && end && !*end && std::isfinite(number) && whole) {
                    const T next = static_cast<T>(std::clamp(number, double(min), double(max)));
                    changed = next != *value;
                    *value = next;
                }
            }
            edit.id = 0;
        }
        ImGui::PopStyleVar();
    } else {
        ImGui::InvisibleButton("##activate", ImVec2(width, 13.f * scale), ImGuiButtonFlags_EnableNav);
        SliderValue(text, right, scale, colour);
        if (ImGui::IsItemHovered())
            ImGui::SetMouseCursor(ImGuiMouseCursor_TextInput);
        if ((ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) ||
            (ImGui::IsItemFocused() && ImGui::IsKeyPressed(ImGuiKey_Enter, false))) {
            edit.context = ImGui::GetCurrentContext();
            edit.id = widget;
            edit.frame = frame;
            edit.focus = true;
            edit.original = double(*value);
            std::snprintf(edit.text, sizeof(edit.text), "%.9g", double(*value) * displayScale);
        }
    }
    ImGui::PopID();
    ImGui::PopID();
    ImGui::SetCursorScreenPos(cursor);
    return changed;
}

template <class T>
inline bool ScalarRow(const char* sliderId, const char* valueId, const char* label, const char* formatted, T& value,
                      float low, float high, float scale, ImU32 colour, float displayScale = 1.f,
                      float rowWidth = 0.f) {
    ImGui::PushFont(ImGui::GetFont(), arctic_controls::LabelSize * arctic_controls::scale);
    const ImVec2 at = ImGui::GetCursorScreenPos();
    const float width = rowWidth > 0.f ? rowWidth : ImGui::GetContentRegionAvail().x;
    const float frame = DropdownHeight();
    const float control = std::min(arctic_controls::Grid(ui::CTRL_W), width * .43f);
    const float textY = at.y + (frame - ImGui::GetFontSize()) * .5f;
    const float right = at.x + width;
    const float controlX = right - control;
    const float valueRight = controlX - arctic_controls::Grid(ui::ROW_GAP);
    auto* draw = ImGui::GetWindowDrawList();
    draw->PushClipRect(at, {std::max(at.x, valueRight - arctic_controls::Grid(ui::VALUE_W)), at.y + frame}, true);
    if (label)
        arctic_ui::Text(draw, ImGui::GetFont(), ImGui::GetFontSize(), {at.x, textY}, ImGui::GetColorU32(colour), label);
    draw->PopClipRect();
    bool changed = SliderValue(valueId, formatted, {valueRight, textY}, scale, colour, &value, static_cast<T>(low),
                               static_cast<T>(high), displayScale);
    ImGui::SetCursorScreenPos({controlX, at.y});
    ImGui::SetNextItemWidth(control);
    if constexpr (std::is_same_v<T, int>)
        changed |= SliderInt(sliderId, &value, static_cast<int>(low), static_cast<int>(high), scale);
    else
        changed |= SliderFloat(sliderId, &value, low, high, scale);
    ImGui::PopFont();
    return changed;
}

// Shared ARCTIC confirmation modal. Return true only after explicit confirmation.
inline bool ResetSettingsModal(const char* id, float scale) {
    if (!ImGui::IsPopupOpen(id))
        return false;
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, {.5f, .5f});
    ImGui::SetNextWindowSizeConstraints({360.f * scale, 0.f}, {360.f * scale, FLT_MAX});
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, appearance::Round(12.f) * scale);
    ImGui::PushStyleVar(ImGuiStyleVar_PopupRounding, appearance::Round(12.f) * scale);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, scale);
    ImGui::PushStyleVar(ImGuiStyleVar_PopupBorderSize, scale);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {20.f * scale, 18.f * scale});
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {10.f * scale, 12.f * scale});
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, appearance::Round(7.f) * scale);
    ImGui::PushStyleColor(ImGuiCol_WindowBg, arctic_theme::Panel());
    ImGui::PushStyleColor(ImGuiCol_PopupBg, arctic_theme::Panel());
    ImGui::PushStyleColor(ImGuiCol_Border, arctic_theme::Border());
    ImGui::PushStyleColor(ImGuiCol_ModalWindowDimBg, ImVec4(0, 0, 0, .48f));
    ImGui::PushStyleColor(ImGuiCol_Text, arctic_theme::Text());
    bool confirmed = false;
    if (ImGui::BeginPopupModal(id, nullptr,
                               ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                                   ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings)) {
        const auto at = ImGui::GetWindowPos();
        const auto size = ImGui::GetWindowSize();
        auto* draw = ImGui::GetWindowDrawList();
        draw->AddLine({at.x + 12.f * scale, at.y + 5.f * scale}, {at.x + size.x - 12.f * scale, at.y + 5.f * scale},
                      ImGui::GetColorU32(arctic_theme::Accent()), 2.f * scale);
        ImGui::TextColored(arctic_theme::Accent(), "ARCTIC  |  CONFIGURATION");
        ImGui::TextUnformatted("Reset settings?");
        ImGui::PushStyleColor(ImGuiCol_Text, arctic_theme::Muted());
        ImGui::TextWrapped("Restore the current settings to their defaults?");
        ImGui::PopStyleColor();
        ImGui::Separator();
        const float width = (ImGui::GetContentRegionAvail().x - 10.f * scale) * .5f;
        const ImVec2 buttonSize(width, 34.f * scale);
        ImGui::PushStyleColor(ImGuiCol_Button, arctic_theme::Button());
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, arctic_theme::Tone(arctic_theme::Button(), 1.2f));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, arctic_theme::Tone(arctic_theme::Button(), 1.4f));
        if (ImGui::Button("Cancel", buttonSize) || ImGui::IsKeyPressed(ImGuiKey_Escape, false))
            ImGui::CloseCurrentPopup();
        ImGui::SetItemDefaultFocus();
        ImGui::PopStyleColor(3);
        ImGui::SameLine();
        ImGui::PushStyleColor(ImGuiCol_Button, arctic_theme::Accent());
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, arctic_theme::HoverAccent());
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, arctic_theme::Tone(arctic_theme::Accent(), .85f));
        if (ImGui::Button("Reset settings", buttonSize)) {
            confirmed = true;
            ImGui::CloseCurrentPopup();
        }
        ImGui::PopStyleColor(3);
        ImGui::EndPopup();
    }
    ImGui::PopStyleColor(5);
    ImGui::PopStyleVar(7);
    return confirmed;
}

} // namespace arctic_ui
