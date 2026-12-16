#pragma once
#include "imgui.h"
#include <vector>
#include "src/visuals/esp/SoundEspCore.hpp"

namespace sound_esp {
struct Settings {
    bool enabled=false,enemies=false,friendly=false,teammatesEnemies=false;
    ImU32 enemyColour=IM_COL32(255,55,55,100),friendlyColour=IM_COL32(55,155,255,100);
    float maxDistance=1800.f;
    bool dimOccluded=true;
};
void Configure(Settings settings);
void ConfigureHitEvents(bool enabled);
struct SmokeDetonation { int entity; Position position; std::uint64_t started; };
void ConfigureSmokeEvents(bool enabled);
std::vector<SmokeDetonation> ActiveSmokeDetonations(std::uint64_t now);
bool HitEventsReady();
unsigned long long HitCount();
bool NeedsTick();
void TickGameThread();
bool Stop();
const char* Status();
struct Diagnostics {unsigned long long received,decoded,markers;};
Diagnostics Counters();
Buffer Snapshot(std::uint64_t now,Settings& settings);
}
