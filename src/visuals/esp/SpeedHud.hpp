#pragma once
#include "imgui.h"
namespace speed_hud {
void   tick();
ImVec2 Size();
void   draw(ImDrawList* dl, ImVec2 topLeft);
}