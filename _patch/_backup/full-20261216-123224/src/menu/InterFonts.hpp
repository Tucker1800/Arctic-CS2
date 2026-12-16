#pragma once
#include "imgui.h"
#include <cstdio>
#include <cstring>

namespace arctic_inter {
namespace data {
#include "InterData.inl"
}

// Supply only missing faces. The atlas borrows the read-only data for its lifetime.
template <size_t N>
inline ImFont* Face(ImFontAtlas& atlas, ImFont* current, const unsigned char (&bytes)[N],
                    const char* weight, float size) {
    if (current && atlas.Fonts.contains(current) && std::strncmp(current->GetDebugName(), "Proggy", 6) != 0)
        return current;
    ImFontConfig config;
    config.FontDataOwnedByAtlas = false;
    std::snprintf(config.Name, sizeof(config.Name), "Inter-%s.ttf", weight);
    return atlas.AddFontFromMemoryTTF(const_cast<unsigned char*>(bytes), int(N), size, &config);
}

inline void Configure(ImGuiIO& io, ImFont*& regular, ImFont*& bold, ImFont*& medium, ImFont*& semiBold) {
    auto& atlas = *io.Fonts;
    regular = Face(atlas, regular, data::Regular, "Regular", 18.f);
    bold = Face(atlas, bold, data::Bold, "Bold", 20.f);
    medium = Face(atlas, medium, data::Medium, "Medium", 20.f);
    semiBold = Face(atlas, semiBold, data::SemiBold, "SemiBold", 20.f);
    io.FontDefault = regular ? regular : atlas.AddFontDefault();
}
}
