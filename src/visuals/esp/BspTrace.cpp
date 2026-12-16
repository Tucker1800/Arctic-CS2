#include "src/runtime/Lazy_Static.h"
#include "src/visuals/esp/BspTrace.hpp"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace {
struct Plane { float nx, ny, nz, dist; };
struct Node { std::int32_t planenum, child0, child1; };
struct Leaf { std::int32_t contents; };

std::vector<Plane> planes;
std::vector<Node> nodes;
std::vector<Leaf> leafs;
std::string loadedMap;
std::atomic<bool> loading{false};
struct Guard { Guard() { loading = true; } ~Guard() { loading = false; } };

constexpr std::int32_t CONTENTS_SOLID = -2;
constexpr int LUMP_PLANES = 1, LUMP_NODES = 5, LUMP_LEAFS = 6;

std::string gameDir() {
#ifdef _WIN32
    wchar_t path[MAX_PATH]{};
    if (!GetModuleFileNameW(nullptr, path, MAX_PATH)) return {};
    std::wstring w(path);
    const auto pos = w.find_last_of(L"\\/");
    if (pos == std::wstring::npos) return {};
    w.resize(pos);
    for (int i = 0; i < 3; ++i) {
        const auto cut = w.find_last_of(L"\\/");
        if (cut == std::wstring::npos) break;
        w.resize(cut);
    }
    return std::string(w.begin(), w.end());
#else
    return {};
#endif
}

bool readFile(const std::string& path, std::size_t offset, std::size_t length, std::vector<std::uint8_t>& out) {
#ifdef _WIN32
    HANDLE f = CreateFileA(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER li{};
    li.QuadPart = LONGLONG(offset);
    if (!SetFilePointerEx(f, li, nullptr, FILE_BEGIN)) { CloseHandle(f); return false; }
    out.resize(length);
    DWORD got = 0;
    const bool ok = ReadFile(f, out.data(), DWORD(length), &got, nullptr) && got == length;
    CloseHandle(f);
    return ok;
#else
    (void)path; (void)offset; (void)length; (void)out;
    return false;
#endif
}

// Locate maps/<map>.bsp inside pak01_dir.vpk and pull the archive it lives in.
bool fetchBsp(const char* map, std::vector<std::uint8_t>& out) {
#ifdef _WIN32
    const std::string base = gameDir();
    if (base.empty()) return false;
    const char* tails[] = { "\\game\\csgo", "\\csgo", "" };
    std::string dir;
    for (const char* tail : tails) {
        const std::string candidate = base + tail;
        if (GetFileAttributesA((candidate + "\\pak01_dir.vpk").c_str()) != INVALID_FILE_ATTRIBUTES) { dir = candidate; break; }
    }
    if (dir.empty()) return false;
    const std::string vpk = dir + "\\pak01_dir.vpk";
    std::vector<std::uint8_t> head;
    if (!readFile(vpk, 0, 12, head)) return false;
    if (head[0] != 0x34 || head[1] != 0x12 || head[2] != 0xAA || head[3] != 0x55) return false;
    std::uint32_t treeSize = 0;
    std::memcpy(&treeSize, head.data() + 8, 4);
    if (treeSize == 0 || treeSize > 64u * 1024u * 1024u) return false;
    std::vector<std::uint8_t> tree;
    if (!readFile(vpk, 12, treeSize, tree)) return false;

    const std::string want(map ? map : "");
    std::size_t at = 0;
    auto str = [&]() -> std::string {
        const char* s = reinterpret_cast<const char*>(tree.data() + at);
        const std::size_t n = std::strlen(s);
        at += n + 1;
        return std::string(s, n);
    };
    while (at < tree.size()) {
        const std::string ext = str();
        if (ext.empty()) break;
        while (at < tree.size()) {
            const std::string path = str();
            if (path.empty()) break;
            while (at < tree.size()) {
                const std::string name = str();
                if (name.empty()) break;
                if (at + 18 > tree.size()) return false;
                std::uint32_t crc, preload;
                std::uint16_t archive;
                std::uint32_t offset, length;
                std::memcpy(&crc, tree.data() + at, 4);
                std::memcpy(&preload, tree.data() + at + 4, 2);
                std::memcpy(&archive, tree.data() + at + 6, 2);
                std::memcpy(&offset, tree.data() + at + 8, 4);
                std::memcpy(&length, tree.data() + at + 12, 4);
                at += 16 + preload + 2;
                if (ext != "bsp" || name != want || path != "maps") continue;
                if (length == 0 || length > 256u * 1024u * 1024u) return false;
                if (archive == 0x7FFF)
                    return readFile(vpk, 12 + treeSize + offset, length, out);
                char arc[32];
                std::snprintf(arc, sizeof(arc), "\\pak01_%03u.vpk", archive);
                return readFile(dir + arc, offset, length, out);
            }
        }
    }
    return false;
#else
    (void)map; (void)out;
    return false;
#endif
}
} // namespace

namespace bsp_trace {
void Unload() { g_ready = false; planes.clear(); nodes.clear(); leafs.clear(); loadedMap.clear(); }

bool Load(const char* mapName) {
    Guard guard;
    if (!mapName || !*mapName) return false;
    if (loadedMap == mapName && Ready()) return true;
    Unload();

    std::vector<std::uint8_t> data;
    if (!fetchBsp(mapName, data)) return false;
    { try { std::ofstream lg("C:/Users/Owner/Documents/Cheating/Arctic-CS2/bspdiag.txt", std::ios::app); lg << "Load(" << (mapName ? mapName : "") << ") fetched=" << data.size() << "\n"; } catch (...) {} }
    { try { std::ofstream lg("C:/Users/Owner/Documents/Cheating/Arctic-CS2/bspdiag.txt", std::ios::app); lg << "Load(" << (mapName ? mapName : "") << ") fetched=" << data.size() << "\n"; } catch (...) {} }
    if (data.size() < 64 || std::memcmp(data.data(), "VBSP", 4) != 0) return false;

    std::uint32_t lumps = 0;
    std::memcpy(&lumps, data.data() + 4, 4);
    if (lumps < 64 || lumps > 4096 || 8 + std::size_t(lumps) * 16 > data.size()) return false;

    auto lump = [&](int index, std::vector<std::uint8_t>& out) {
        std::uint32_t offset = 0, length = 0;
        std::memcpy(&offset, data.data() + 8 + index * 16, 4);
        std::memcpy(&length, data.data() + 8 + index * 16 + 4, 4);
        if (offset == 0 || length == 0 || std::size_t(offset) + length > data.size()) return false;
        out.assign(data.begin() + offset, data.begin() + offset + length);
        return true;
    };

    std::vector<std::uint8_t> raw;
    if (!lump(LUMP_PLANES, raw)) return false;
    planes.resize(raw.size() / 20);
    std::memcpy(planes.data(), raw.data(), planes.size() * 20);

    if (!lump(LUMP_NODES, raw)) return false;
    nodes.resize(raw.size() / 32);
    for (std::size_t i = 0; i < nodes.size(); ++i)
        std::memcpy(&nodes[i], raw.data() + i * 32, 12);

    if (!lump(LUMP_LEAFS, raw)) return false;
    leafs.resize(raw.size() / 32);
    for (std::size_t i = 0; i < leafs.size(); ++i)
        std::memcpy(&leafs[i], raw.data() + i * 32, 4);

    loadedMap = mapName;
    g_ready = true;
    return true;
}

bool LeafSolidAt(aim_core::Vec3 p) {
    std::int32_t node = 0;
    int guard = 0;
    while (node >= 0 && guard++ < 256 && std::size_t(node) < nodes.size()) {
        const Node& n = nodes[node];
        if (n.planenum < 0 || std::size_t(n.planenum) >= planes.size()) return false;
        const Plane& pl = planes[n.planenum];
        const float d = pl.nx*p.x + pl.ny*p.y + pl.nz*p.z - pl.dist;
        node = d >= 0.f ? n.child1 : n.child0;
    }
    if (node >= 0) return false;
    const int leaf = -node - 1;
    if (leaf == 0) return true;
    return std::size_t(leaf) < leafs.size() && leafs[leaf].contents == CONTENTS_SOLID;
}

float Thickness(aim_core::Vec3 eye, aim_core::Vec3 point) {
    if (loading.load(std::memory_order_acquire)) return 0.f;
    if (!Ready() || !aim_core::Finite(eye) || !aim_core::Finite(point)) return 0.f;
    const float dx = point.x - eye.x, dy = point.y - eye.y, dz = point.z - eye.z;
    const float len = std::sqrt(dx*dx + dy*dy + dz*dz);
    if (len < 1.f) return 0.f;
    const int steps = std::min(256, std::max(1, int(len / 8.f)));

    bool inside = false;
    float enter = 0.f, worst = 0.f;
    for (int i = 1; i < steps; ++i) {
        const float t = float(i) / float(steps);
        const aim_core::Vec3 p{ eye.x + dx*t, eye.y + dy*t, eye.z + dz*t };
        const bool solid = LeafSolidAt(p);
        if (solid && !inside) { inside = true; enter = t; }
        else if (!solid && inside) { inside = false; worst = std::max(worst, (t - enter) * len); }
    }
    if (inside) worst = std::max(worst, (1.f - enter) * len);
    return worst;
}

bool Blocked(aim_core::Vec3 eye, aim_core::Vec3 point) {
    if (loading.load(std::memory_order_acquire)) return false;
    if (!Ready() || !aim_core::Finite(eye) || !aim_core::Finite(point)) return false;
    const float dx = point.x - eye.x, dy = point.y - eye.y, dz = point.z - eye.z;
    const float len = std::sqrt(dx*dx + dy*dy + dz*dz);
    if (len < 1.f) return false;
    const int steps = std::min(256, std::max(1, int(len / 8.f)));
    for (int i = 1; i < steps; ++i) {
        const float t = float(i) / float(steps);
        if (LeafSolidAt({ eye.x + dx*t, eye.y + dy*t, eye.z + dz*t })) return true;
    }
    return false;
}

const char* DebugPath() {
    auto& cached = arctic::lazyStatic<std::string>();
    if (cached.empty()) cached = gameDir();
    return cached.c_str();
}

bool LeafSolid(aim_core::Vec3 p) { return LeafSolidAt(p); }
} // namespace bsp_trace
