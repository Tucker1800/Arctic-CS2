#pragma once
#include <array>
#include <string>
#include <vector>

namespace panel_layouts {
using Columns = std::array<std::vector<std::string>, 2>;
using Layouts = std::array<std::array<Columns, 5>, 8>;
inline Layouts& Get() {
    static Layouts* layouts;
    if (!layouts) layouts = new Layouts();
    return *layouts;
}
inline void Reset() {
    Get() = Layouts{};
}
} // namespace panel_layouts
