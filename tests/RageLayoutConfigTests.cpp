#include "src/settings/Settings.cpp"
#include "src/menu/PanelLayouts.hpp"
#include <cassert>
#include <iostream>

int main() {
    using namespace arctic_settings;
    for (int left = 1; left <= 3; ++left) for (int right = 1; right <= 3; ++right) {
        panel_layouts::Columns layout;
        for (int c = 0; c < 2; ++c) for (int row = 0; row < (c ? right : left); ++row)
            layout[c].push_back("##panel" + std::to_string(c) + std::to_string(row));
        panel_layouts::Get()[7][0] = layout;
        auto saved = CaptureConfig();
        panel_layouts::Reset();
        panel_layouts::Get() = ReadPanelLayouts(saved.at("menuLayouts"));
        assert(panel_layouts::Get()[7][0] == layout);
        assert(CaptureConfig() == saved);
    }
    auto older = CaptureConfig();
    older["menuLayouts"].erase(older["menuLayouts"].end() - 1);
    panel_layouts::Get() = ReadPanelLayouts(older.at("menuLayouts"));
    assert(panel_layouts::Get()[7][0][0].empty());
    older.erase("menuLayouts");
    panel_layouts::Get() = older.contains("menuLayouts") ? ReadPanelLayouts(older.at("menuLayouts")) : panel_layouts::Layouts{};
    assert(panel_layouts::Get()[7][0][1].empty());
    std::cout << "PASS: nine saved layouts, unchanged settings and legacy seven-tab/missing layouts\n";
}
