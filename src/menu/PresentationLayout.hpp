#pragma once
#include "PresentationTheme.hpp"
#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace arctic_presentation {
struct PanelRequest {
    std::string id;
    float natural = 180.f;
    bool fill = false;
};
struct PanelFrame { std::string id; float x, y, width, height; };
using Column = std::vector<PanelRequest>;

// One to three columns; natural heights are honoured while space permits.
// When constrained, each panel keeps a heading and usable scrolling viewport.
// A fill panel takes spare height instead of stretching every small section.
inline std::vector<PanelFrame> Arrange(const std::vector<Column>& columns,
                                      float x, float y, float width, float height,
                                      float scale = 1.f) {
    std::vector<PanelFrame> result;
    if (columns.empty() || columns.size()>3 || width<=0 || height<=0) return result;
    const float gap=ColumnGap*scale, vertical=StackGap*scale;
    const float cw=std::max(1.f,(width-gap*(columns.size()-1))/columns.size());
    for (std::size_t c=0;c<columns.size();++c) {
        const auto& column=columns[c];
        if (column.empty() || column.size()>3) continue;
        const float available=std::max(1.f,height-vertical*(column.size()-1));
        const float minimum=std::min(90.f*scale,available/column.size());
        std::vector<float> sizes;float total=0;int fills=0;
        for(const auto& panel:column) {
            const float h=std::isfinite(panel.natural)?std::max(minimum,panel.natural):minimum;
            sizes.push_back(h);total+=h;fills+=panel.fill;
        }
        if(total>available) {
            const float flexible=total-minimum*column.size();
            const float space=std::max(0.f,available-minimum*column.size());
            for(auto& h:sizes) h=minimum+(flexible>0?(h-minimum)*space/flexible:0.f);
        } else if(fills) {
            for(std::size_t i=0;i<sizes.size();++i) if(column[i].fill) sizes[i]+=(available-total)/fills;
        }
        float top=y;
        for(std::size_t i=0;i<sizes.size();++i) {
            result.push_back({column[i].id,x+c*(cw+gap),top,cw,sizes[i]});top+=sizes[i]+vertical;
        }
    }
    return result;
}

// Shared aligned grid: matched cards have the same row boundaries, while
// shorter columns span rows. Content measurements guide row proportions.
inline std::vector<PanelFrame> ArrangeAligned(const std::vector<Column>& columns,
                                             float x, float y, float width, float height,
                                             float scale = 1.f) {
    std::vector<PanelFrame> result;
    if (columns.empty() || columns.size()>3 || width<=0 || height<=0 || scale<=0) return result;
    std::size_t rows=0;
    for (const auto& column:columns) {
        if (column.empty() || column.size()>3) return result;
        rows=std::max(rows,column.size());
    }
    const float gap=ColumnGap*scale;
    const float vertical=rows>1 ? std::min(StackGap*scale,height/(2.f*rows)) : 0.f;
    const float cw=std::max(1.f,(width-gap*(columns.size()-1))/columns.size());
    const float available=height-vertical*(rows-1);
    const float minimum=std::min(90.f*scale,available/rows);
    std::vector<float> sizes(rows,minimum);
    // The longest columns establish the common row proportions.
    for (const auto& column:columns) {
        if (column.size()!=rows) continue;
        for (std::size_t i=0;i<rows;++i)
            if (std::isfinite(column[i].natural))
                sizes[i]=std::max(sizes[i],column[i].natural);
    }
    float total=0.f;
    for (float h:sizes) total+=h;
    if (total>available) {
        const float flexible=total-minimum*rows;
        const float space=std::max(0.f,available-minimum*rows);
        for (auto& h:sizes)
            h=minimum+(flexible>0.f ? (h-minimum)*space/flexible : 0.f);
    } else {
        const float spare=(available-total)/rows;
        for (auto& h:sizes) h+=spare;
    }
    std::vector<float> edges(rows+1,y);
    for (std::size_t i=0;i<rows;++i)
        edges[i+1]=edges[i]+sizes[i]+vertical;
    // Pin the last edge to the requested bottom to avoid rounding drift.
    edges[rows]=y+height+vertical;
    for (std::size_t c=0;c<columns.size();++c) {
        const auto& column=columns[c];
        for (std::size_t i=0;i<column.size();++i) {
            const std::size_t first=i*rows/column.size();
            const std::size_t last=(i+1)*rows/column.size();
            result.push_back({column[i].id,x+c*(cw+gap),edges[first],cw,
                              edges[last]-edges[first]-vertical});
        }
    }
    return result;
}

#if defined(ARCTIC_STANDALONE_PREVIEW) && !defined(_WIN32)
// Standalone preview only. Cache the aligned geometry, never the widget state.
class AlignedPreviewCache {
    std::vector<Column> previous_;
    std::vector<PanelFrame> frames_;
    float x_=0, y_=0, width_=0, height_=0;
    bool valid_=false;
public:
    const std::vector<PanelFrame>& Get(const std::vector<Column>& columns,
                                      float x, float y, float width, float height) {
        bool same=valid_ && x==x_ && y==y_ && width==width_ && height==height_
            && columns.size()==previous_.size();
        for (std::size_t c=0; same && c<columns.size(); ++c) {
            same=columns[c].size()==previous_[c].size();
            for (std::size_t i=0; same && i<columns[c].size(); ++i) {
                const auto& a=columns[c][i];
                const auto& b=previous_[c][i];
                same=a.id==b.id && a.natural==b.natural && a.fill==b.fill;
            }
        }
        if (!same) {
            frames_=ArrangeAligned(columns,x,y,width,height);
            previous_=columns;
            x_=x; y_=y; width_=width; height_=height;
            valid_=true;
        }
        return frames_;
    }
};
#endif
}
