#include "src/menu/PanelLayouts.hpp"
#include <cassert>
#include <cmath>
#include <iostream>
#include <set>

int main() {
    using namespace panel_layouts;
    for (int left = 1; left <= 3; ++left) for (int right = 1; right <= 3; ++right) {
        Columns columns;
        int id = 0;
        for (int c = 0; c < 2; ++c) for (int i = 0; i < (c ? right : left); ++i)
            columns[c].push_back("##panel" + std::to_string(id++));
        const auto original = columns;
        assert(NormalizeStacks(columns) && columns == original);
        for (int c = 0; c < 2; ++c) {
            auto frames = StackFrames(columns[c], 20, 560, 16, 96, [](const auto& name) {
                return name.back() % 2 ? 180.f : 800.f;
            });
            assert(frames.size() == columns[c].size());
            float bottom = 20;
            for (std::size_t i = 0; i < frames.size(); ++i) {
                assert(std::isfinite(frames[i].height) && frames[i].height >= 96 - .001f);
                assert(std::abs(frames[i].top - bottom) < .002f);
                bottom += frames[i].height + (i + 1 < frames.size() ? 16 : 0);
            }
            assert(std::abs(bottom - 580) < .002f);
        }
        if (left > 1 && right < 3) assert(Move(columns, columns[0].front(), 1, 0));
        else assert(!Move(columns, columns[0].front(), 1, 0) && columns == original);
        assert(columns[0].size() <= 3 && columns[1].size() <= 3);
        std::set<std::string> names;
        for (auto& column : columns) for (auto& name : column) assert(names.insert(name).second);
        assert(names.size() == std::size_t(left + right));
    }
    Columns legacy{{{"##a", "##b", "##c", "##d"}, {}}};
    assert(NormalizeStacks(legacy));
    assert((legacy == Columns{{{"##a", "##b", "##c"}, {"##d"}}}));
    const auto before = legacy;
    assert(!Move(legacy, "##d", 0, 0) && legacy == before);
    assert(Move(legacy, "##b", 0, 0) && legacy[0].front() == "##b");
    assert(!Move(legacy, "##missing", 1, 0));
    auto frames = StackFrames(std::vector<std::string>{"small", "large"}, 0, 560, 16, 96,
                              [](const auto& id) { return id == "small" ? 100.f : 5000.f; });
    assert(std::abs(frames[0].height - 96) < .001f && frames[1].height > 400);
    std::cout << "PASS: all nine independent stack combinations, capacity, ordering and legacy layouts\n";
}
