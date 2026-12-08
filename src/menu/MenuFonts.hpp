#pragma once
#include "imgui.h"
#include <cstdlib>
#include <filesystem>
#include <system_error>
#include <vector>

namespace arctic_presentation {
// Use a locally installed font; never distribute Microsoft font files.
inline ImFont* LoadMenuFont(float size) {
    namespace fs = std::filesystem;
    std::vector<fs::path> candidates;
#if defined(_WIN32)
    if (const char* windows = std::getenv("WINDIR"))
        candidates.emplace_back(fs::path(windows) / "Fonts" / "micross.ttf");
    candidates.emplace_back("C:/Windows/Fonts/micross.ttf");
#elif defined(__APPLE__)
    candidates.emplace_back("/System/Library/Fonts/Supplemental/Microsoft Sans Serif.ttf");
    candidates.emplace_back("/Library/Fonts/Microsoft Sans Serif.ttf");
    if (const char* home = std::getenv("HOME"))
        candidates.emplace_back(fs::path(home) / "Library/Fonts/Microsoft Sans Serif.ttf");
#endif
    auto& io = ImGui::GetIO();
    for (const auto& path : candidates) {
        std::error_code ec;
        if (!fs::is_regular_file(path, ec) || ec)
            continue;
        if (auto* font = io.Fonts->AddFontFromFileTTF(path.string().c_str(), size))
            return font;
    }
    // Keep portable previews usable on systems without Microsoft Sans Serif.
    ImFontConfig config;
    config.SizePixels = size;
    return io.Fonts->AddFontDefault(&config);
}
}
