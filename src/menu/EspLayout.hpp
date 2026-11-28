#pragma once
#include "imgui.h"
#include <algorithm>
#include <array>
#include <cmath>

namespace esp_layout {
enum Element { Name, Health, Armor, Details, Count };
enum Edge { Top, Right, Bottom, Left, EdgeCount };
inline constexpr std::array<const char*, Count> keys{"name","health","armor","details"};

struct Placement {
    float x = 0.f;
    float y = 0.f;
    float scale = 1.f;
    int edge = -1;
};

using Layout = std::array<Placement, Count>;
struct Rect { ImVec2 min{}, max{}; };

// Compress gaps on small projected boxes, independently of UI resolution.
inline float SpacingScale(Rect box, float uiScale) {
    const float height = (box.max.y - box.min.y) / std::max(uiScale, .01f);
    return std::clamp(height / 100.f, .4f, 1.f);
}

inline bool Vertical(Edge edge) { return edge==Left || edge==Right; }

inline Edge NearestEdge(Rect box, ImVec2 point) {
    const float x=std::clamp(point.x,box.min.x,box.max.x);
    const float y=std::clamp(point.y,box.min.y,box.max.y);
    const float distances[]{
        std::hypot(point.x-x,point.y-box.min.y),
        std::hypot(point.x-box.max.x,point.y-y),
        std::hypot(point.x-x,point.y-box.max.y),
        std::hypot(point.x-box.min.x,point.y-y)
    };
    return static_cast<Edge>(std::min_element(distances,distances+EdgeCount)-distances);
}

inline Edge BarEdge(const Placement& placement, Element element) {
    if(placement.edge>=0 && placement.edge<EdgeCount)return static_cast<Edge>(placement.edge);
    if(element==Health)return placement.x>.15f ? Right : Left;
    return placement.y<-.2f ? Top : Bottom;
}

struct Bars {
    std::array<float,EdgeCount> inset{};
    std::array<Rect,Count> bounds{};
    std::array<Edge,Count> edges{};
    std::array<Rect,EdgeCount> conceptTracks{};
};

inline Rect AlongEdge(Rect box, Edge edge, float width, float height, float distance, float alignment) {
    const float x=box.min.x+(box.max.x-box.min.x)*(.5f+alignment);
    const float y=box.min.y+(box.max.y-box.min.y)*(.5f+alignment);
    switch(edge) {
    case Top: return {{x-width*.5f,box.min.y-distance-height},{x+width*.5f,box.min.y-distance}};
    case Right: return {{box.max.x+distance,y-height*.5f},{box.max.x+distance+width,y+height*.5f}};
    case Bottom: return {{x-width*.5f,box.max.y+distance},{x+width*.5f,box.max.y+distance+height}};
    default: return {{box.min.x-distance-width,y-height*.5f},{box.min.x-distance,y+height*.5f}};
    }
}

inline Bars PlaceBars(Rect box, const Layout& layout, bool health, bool armor, float scale, bool healthCompact = false, float compactScale = 1.f, bool healthValues = true,
                      int armorStyle = -1, int armorValues = -1) {
    Bars bars;
    const float spacing = scale * SpacingScale(box, scale);
    for (Element element:{Health,Armor}) {
        if ((element==Health && !health) || (element==Armor && !armor))continue;
        const auto& placement=layout[element];
        const bool armorCompact = armorStyle < 0 ? healthCompact : armorStyle == 3;
        const bool compact = element == Health ? healthCompact : armorCompact;
        const bool barValues = element == Health || armorValues < 0 ? healthValues : armorValues != 0;
        const Edge edge = compact && placement.edge < 0 ? Left : BarEdge(placement,element);
        if (compact) {
            const float unit = scale * placement.scale * compactScale;
            const bool sameEdge = element == Armor && health && bars.edges[Health] == edge;
            const bool second = sameEdge && healthCompact;
            const float gap = 4.f * spacing;
            const bool side = Vertical(edge);
            // With values hidden, keep only the icon and fill; release label space.
            const float width = (barValues ? 38.f : 18.f) * unit, height = (side ? 24.f : 14.f) * unit;
            const float offset = gap + (sameEdge && (!side || !second) ? bars.inset[edge] : 0.f);
            Rect row = AlongEdge(box, edge, width, height, offset, 0.f);
            if (side) {
                const float top = second ? bars.bounds[Health].max.y + 2.f * scale
                                         : box.min.y + 4.f * scale;
                row.min.y = top;
                row.max.y = top + height;
                // The reference has a single narrow tail below the stacked indicators.
                const float trackX = edge == Left ? row.max.x - 2.f * unit : row.min.x + 2.f * unit;
                bars.conceptTracks[edge] = {{trackX - .5f * scale, row.max.y + 2.f * scale},
                                            {trackX + .5f * scale, box.max.y - 4.f * scale}};
            }
            bars.bounds[element] = row;
            bars.edges[element] = edge;
            bars.inset[edge] = std::max(bars.inset[edge], offset + (side ? width : height));
            continue;
        }
        const float thickness=std::max(scale, 3.f*spacing*placement.scale);
        const float length=(Vertical(edge) ? box.max.y-box.min.y : box.max.x-box.min.x)*placement.scale;
        const float distance=spacing*(3.f+placement.scale)+bars.inset[edge];
        bars.edges[element]=edge;
        bars.bounds[element]=AlongEdge(box,edge,Vertical(edge)?thickness:length,
            Vertical(edge)?length:thickness,distance,0.f);
        bars.inset[edge]=distance+thickness+scale*placement.scale;
    }
    return bars;
}

inline Rect PlaceLabel(Rect box, const Bars& bars, const Placement& placement,
    Rect initial, float scale, const Rect* previous=nullptr) {
    const ImVec2 center((initial.min.x+initial.max.x)*.5f,(initial.min.y+initial.max.y)*.5f);
    const bool snapped=placement.edge>=0 && placement.edge<EdgeCount;
    const Edge edge=snapped ? static_cast<Edge>(placement.edge) : NearestEdge(box,center);
    const float gap=5.f*scale*SpacingScale(box, scale);
    if (snapped) {
        initial=AlongEdge(box,edge,initial.max.x-initial.min.x,initial.max.y-initial.min.y,
            bars.inset[edge]+gap,Vertical(edge)?placement.y:placement.x);
    }

    // Resolve collisions iteratively because moving past one bar can meet another.
    // This shared function is used by both the preview and the live overlay.
    const auto overlaps=[&](Rect obstacle) {
        return initial.min.x<obstacle.max.x+gap && initial.max.x>obstacle.min.x-gap &&
            initial.min.y<obstacle.max.y+gap && initial.max.y>obstacle.min.y-gap;
    };
    const auto movePast=[&](Rect obstacle) {
        if(!overlaps(obstacle))return false;
        ImVec2 shift{};
        switch(edge) {
        case Top: shift.y=obstacle.min.y-gap-initial.max.y;break;
        case Right: shift.x=obstacle.max.x+gap-initial.min.x;break;
        case Bottom: shift.y=obstacle.max.y+gap-initial.min.y;break;
        case Left: shift.x=obstacle.min.x-gap-initial.max.x;break;
        default: break;
        }
        initial.min.x+=shift.x;initial.min.y+=shift.y;
        initial.max.x+=shift.x;initial.max.y+=shift.y;
        return true;
    };
    // Prioritise bars, then the name tag; recheck all obstacles after each move.
    for(int pass=0;pass<6;++pass) {
        bool moved=false;
        for(Element element:{Health,Armor}) {
            const Rect bar=bars.bounds[element];
            if(bar.max.x>bar.min.x && bar.max.y>bar.min.y)
                moved=movePast(bar)||moved;
        }
        if(previous)moved=movePast(*previous)||moved;
        if(!moved)break;
    }
    return initial;
}
}
