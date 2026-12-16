#pragma once
#include <array>
#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace panel_layouts {
using Columns = std::array<std::vector<std::string>, 2>;
using Layouts = std::array<std::array<Columns, 5>, 8>;
inline constexpr std::size_t MaxStack = 3;

// Old configurations keep their order; only overflowing or empty columns move.
inline bool NormalizeStacks(Columns& columns) {
    if (columns[0].size() + columns[1].size() > 2 * MaxStack) return false;
    for (int c = 0; c < 2; ++c) {
        while (columns[c].size() > MaxStack) {
            columns[1 - c].push_back(std::move(columns[c][MaxStack]));
            columns[c].erase(columns[c].begin() + MaxStack);
        }
    }
    for (int c = 0; c < 2; ++c)
        if (columns[c].empty() && columns[1 - c].size() > 1) {
            columns[c].push_back(std::move(columns[1 - c].back()));
            columns[1 - c].pop_back();
        }
    return true;
}

inline bool Move(Columns& columns, const std::string& id, int target, std::size_t index) {
    if (target < 0 || target > 1) return false;
    for (int source = 0; source < 2; ++source) {
        const auto found = std::find(columns[source].begin(), columns[source].end(), id);
        if (found == columns[source].end()) continue;
        if (source != target && (columns[source].size() == 1 || columns[target].size() >= MaxStack)) return false;
        Columns next = columns;
        next[source].erase(next[source].begin() + (found - columns[source].begin()));
        auto& destination = next[target];
        destination.insert(destination.begin() + std::min(index, destination.size()), id);
        columns = std::move(next);
        return true;
    }
    return false;
}

struct Frame { float top, height; };
// Allocate each column on its own. Small panels receive their natural height;
// remaining space goes to larger panels, with a usable body viewport for all.
template <class Desired>
std::vector<Frame> StackFrames(const std::vector<std::string>& panels, float top, float height,
                               float gap, float minimum, Desired desired) {
    if (panels.empty()) return {};
    const float available = std::max(0.f, height - gap * (panels.size() - 1));
    minimum = std::min(std::max(0.f, minimum), available / panels.size());
    std::vector<float> heights(panels.size(), minimum), wants;
    for (const auto& id : panels) {
        const float value = desired(id);
        wants.push_back(std::isfinite(value) ? std::max(minimum, value) : minimum);
    }
    float remaining = available;
    std::vector<bool> fixed(panels.size(), false);
    for (std::size_t pass = 0; pass < panels.size(); ++pass) {
        float total = 0;
        for (std::size_t i = 0; i < panels.size(); ++i) if (!fixed[i]) total += wants[i];
        bool clamped = false;
        for (std::size_t i = 0; i < panels.size(); ++i) {
            if (fixed[i]) continue;
            const float share = total > 0 ? remaining * wants[i] / total : minimum;
            if (share < minimum) { fixed[i] = true; remaining -= minimum; clamped = true; }
        }
        if (!clamped) {
            for (std::size_t i = 0; i < panels.size(); ++i)
                if (!fixed[i]) heights[i] = total > 0 ? remaining * wants[i] / total : minimum;
            break;
        }
    }
    std::vector<Frame> result;
    for (const float h : heights) { result.push_back({top, h}); top += h + gap; }
    return result;
}

inline Layouts& Get() {
    static Layouts* layouts;
    if (!layouts) layouts = new Layouts();
    return *layouts;
}
inline void Reset() {
    Get() = Layouts{};
}
} // namespace panel_layouts
