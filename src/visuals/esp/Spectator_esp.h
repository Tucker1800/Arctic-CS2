#pragma once
// ARCTIC-SPECTATOR: spectator list module (header)
#include <cstdint>
#include <string>
#include <vector>
#include <d3d11.h>
#include "imgui.h"

namespace spectator_esp {

struct row {
    std::uint64_t steam_id{};
    std::string   name;
    bool          watching_me{};
};

bool&        enabled();                        // menu + config binding
void         set_device(ID3D11Device* dev);    // call once at overlay init
void         tick();                           // once per frame, before draw
const std::vector<row>& rows();
ImTextureID  avatar_for(std::uint64_t steam_id);
ImVec2       Size();
void         draw(ImDrawList* dl, bool speedOn);
const char*  status();                         // why rows() is empty, if it is
void         release();                        // device reset / unload

} // namespace spectator_esp