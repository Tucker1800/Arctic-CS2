#pragma once
#include <windows.h>
#include <string>

namespace bunny_hop {
// Render thread publishes controls; the callback never reads ImGui/menu state.
void SetContext(HWND window, bool enabled, bool menuOpen, bool airStrafe = false);
void SetSlowWalk(bool enabled, float ratio);
// Called by the existing DLL worker after MinHook initialization.
void Maintain();
bool Stop();
std::string Status();
}