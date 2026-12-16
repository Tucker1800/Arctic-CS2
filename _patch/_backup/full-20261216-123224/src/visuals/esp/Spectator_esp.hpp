#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include <d3d11.h>
#include "imgui.h"

struct spectator_row {
    std::uint64_t steam_id{};
    std::string name;
    bool watching_me{};
};

namespace spectator_esp {
void tick();                                // safe to call every frame
const std::vector<spectator_row>& rows();   // render-thread snapshot
ImTextureID avatar(std::uint64_t steam_id); // {} until the SRV exists
void set_device(ID3D11Device* dev);         // call once at overlay init
void release();                             // device reset / unload
} // namespace spectator_esp
