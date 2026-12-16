#include "src/runtime/Lazy_Static.h"
#include "src/grenades/Lineups.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <sstream>

// The preview build is menu-only on macOS and never touches process memory,
// so the reader side is Windows-only and degrades to a no-op elsewhere.
#ifdef _WIN32
#include "src/memory/LocalMemory.hpp"
#include "src/memory/RuntimeOffsets.hpp"
#include "src/game-state/GsiServer.hpp"
#endif

namespace {
constexpr const char* kPath = "arctic_lineups.tsv";
std::vector<lineups::Entry> entries;
bool loaded = false;

void ensureLoaded() {
    if (loaded) return;
    loaded = true;
    std::ifstream in(kPath);
    std::string line;
    while (std::getline(in, line)) {
        std::istringstream row(line);
        lineups::Entry e;
        std::string grenade;
        if (!std::getline(row, e.map, '\t')) continue;
        if (!std::getline(row, grenade, '\t')) continue;
        if (!(row >> e.position.x >> e.position.y >> e.position.z)) continue;
        row.ignore();
        std::getline(row, e.name);
        e.grenade = std::atoi(grenade.c_str());
        if (aim_core::Finite(e.position)) entries.push_back(e);
    }
}

std::string currentMap() {
#ifdef _WIN32
    return Gsi().Snapshot().map;
#else
    return {};
#endif
}

bool localOrigin(aim_core::Vec3& out) {
#ifdef _WIN32
    const auto snap = runtime_offsets::Current();
    if (!snap) return false;
    const auto scene = snap->OptionalField("C_BaseEntity::m_pGameSceneNode");
    const auto origin = snap->OptionalField("CGameSceneNode::m_vecAbsOrigin");
    const auto localG = snap->Global("dwLocalPlayerPawn");
    if (!scene || !origin || !localG) return false;
    uintptr_t local = 0, node = 0;
    if (!local_memory::Read(snap->client + localG, &local, sizeof(local)) || !local) return false;
    if (!local_memory::Read(local + scene, &node, sizeof(node)) || !node) return false;
    return local_memory::Read(node + origin, &out, sizeof(out)) && aim_core::Finite(out);
#else
    (void)out;
    return false;
#endif
}
} // namespace

namespace lineups {
void Load() { ensureLoaded(); }

void Save() {
    std::ofstream out(kPath, std::ios::trunc);
    for (const auto& e : entries)
        out << e.map << '\t' << e.grenade << '\t' << e.position.x << '\t'
            << e.position.y << '\t' << e.position.z << '\t' << e.name << '\n';
}

const std::vector<Entry>& All() { ensureLoaded(); return entries; }

const std::string& CurrentMap() {
    auto& cached = arctic::lazyStatic<std::string>();
    cached = currentMap();
    return cached;
}

bool CaptureHere(int grenade, const char* name) {
    ensureLoaded();
    aim_core::Vec3 at{};
    if (!localOrigin(at)) return false;
    if (Match(at, 24.f) >= 0) return false;
    Entry e;
    e.map = currentMap();
    e.position = at;
    e.grenade = grenade;
    e.name = name ? name : "";
    entries.push_back(e);
    Save();
    return true;
}

void Remove(int index) {
    ensureLoaded();
    if (index < 0 || std::size_t(index) >= entries.size()) return;
    entries.erase(entries.begin() + index);
    Save();
}

int Match(aim_core::Vec3 position, float radius) {
    ensureLoaded();
    const std::string map = currentMap();
    int best = -1;
    float closest = radius;
    for (std::size_t i = 0; i < entries.size(); ++i) {
        if (!map.empty() && entries[i].map != map) continue;
        const auto& p = entries[i].position;
        const float d = std::sqrt((p.x-position.x)*(p.x-position.x) +
                                  (p.y-position.y)*(p.y-position.y) +
                                  (p.z-position.z)*(p.z-position.z));
        if (d <= closest) { closest = d; best = int(i); }
    }
    return best;
}
} // namespace lineups
