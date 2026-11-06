#include "src/resources/EmbeddedResource.h"
#include "src/resources/resource.h"
#include "src/resources/CsgoFontResource.h"
#define STB_TRUETYPE_IMPLEMENTATION
#include "third_party/imgui/imstb_truetype.h"
#include <cassert>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <vector>

int wmain(int argc, wchar_t** argv) {
    assert(argc == 3);
    // Inspect resources without executing DllMain or starting the runtime.
    const auto module = LoadLibraryExW(argv[1], nullptr,
        LOAD_LIBRARY_AS_DATAFILE_EXCLUSIVE | LOAD_LIBRARY_AS_IMAGE_RESOURCE);
    assert(module);
    const auto root = std::filesystem::path(argv[2]);
    struct Expected { unsigned id; const wchar_t* file; };
    const Expected expected[] = {
        {IDR_RUNTIME_OFFSETS, L"Runtime-Offsets.json"},
        {IDR_CSGO_ICON_FONT, L"Fonts/csgo_icon_font.ttf"}
    };
    for (const auto& item : expected) {
        const void* data = nullptr;
        std::size_t bytes = 0;
        assert(resources::Load(module, item.id, data, bytes));
        std::ifstream input(root / item.file, std::ios::binary);
        const std::vector<char> original((std::istreambuf_iterator<char>(input)), {});
        assert(bytes == original.size());
        assert(std::memcmp(data, original.data(), bytes) == 0);
        if (item.id == IDR_CSGO_ICON_FONT) {
            const auto* fontData = static_cast<const unsigned char*>(data);
            stbtt_fontinfo font{};
            assert(stbtt_InitFont(&font, fontData, stbtt_GetFontOffsetForIndex(fontData, 0)));
            const int knife = stbtt_FindGlyphIndex(&font, 'v');
            assert(knife != 0);
            int x0=0, y0=0, x1=0, y1=0;
            assert(stbtt_GetGlyphBox(&font, knife, &x0, &y0, &x1, &y1));
            assert(x1 > x0 && y1 > y0);
        }
    }
    FreeLibrary(module);
    std::cout << "Embedded offsets, icon font, and knife glyph checks passed\n";
}
