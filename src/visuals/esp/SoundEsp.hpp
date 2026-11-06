#pragma once
#include "imgui.h"
#include "src/visuals/esp/SoundEspCore.hpp"

namespace sound_esp {
struct Settings {
    bool enabled=false,enemies=false,friendly=false,teammatesEnemies=false;
    ImU32 enemyColour=IM_COL32(255,55,55,100),friendlyColour=IM_COL32(55,155,255,100);
};
void Configure(Settings settings);
bool NeedsTick();
void TickGameThread();
bool Stop();
const char* Status();
struct Diagnostics {unsigned long long received,decoded,markers;};
Diagnostics Counters();
Buffer Snapshot(std::uint64_t now,Settings& settings);
}
