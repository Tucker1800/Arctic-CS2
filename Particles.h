#pragma once
#include "imgui.h"
namespace particles {
// Deterministic screen-space effects; no native particle API or resource handles.
void Draw(ImDrawList* draw,ImVec2 min,ImVec2 max,int style,float radius,float speed,ImU32 color,double seconds,float phase=0);
}
