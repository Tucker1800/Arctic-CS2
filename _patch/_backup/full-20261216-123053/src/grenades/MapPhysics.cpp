#include "src/runtime/Lazy_Static.h"
#include "src/grenades/MapPhysics.hpp"
#include "src/grenades/grenade_collision_mesh.h"
#include "grenade_engine_trace.hpp" // ARCTIC-GRENADE-ENGINE-TRACE
#include <windows.h>
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <vector>
#include <map>
#include <mutex>
#include "src/game-state/GsiServer.hpp"
#include "src/memory/RuntimeOffsets.hpp"
#include "src/memory/LocalMemory.hpp"


namespace arctic::grenades {
namespace {
constexpr std::uint32_t kSignature = 0x55AA1234u;
constexpr std::uint16_t kEmbedded = 0x7FFFu;
constexpr std::uint32_t kPhysType = 0x53594850u;
constexpr std::size_t kDataBase = 20;
constexpr std::size_t kFrameWindow = 4096;
constexpr std::size_t kMaxPayload = 256u << 20;
constexpr unsigned char kZstdMagic[4] = {0x28, 0xB5, 0x2F, 0xFD};

using ZstdCreate = void*(__cdecl*)();
using ZstdInit = std::size_t(__cdecl*)(void*);
using ZstdFree = std::size_t(__cdecl*)(void*);
using ZstdIsError = unsigned(__cdecl*)(std::size_t);

struct ZstdIn {
    const void* src;
    std::size_t size;
    std::size_t pos;
};
struct ZstdOut {
    void* dst;
    std::size_t size;
    std::size_t pos;
};
using ZstdStream = std::size_t(__cdecl*)(void*, ZstdOut*, ZstdIn*);

struct ZstdApi {
    ZstdCreate create = nullptr;
    ZstdInit init = nullptr;
    ZstdFree release = nullptr;
    ZstdIsError is_error = nullptr;
    ZstdStream stream = nullptr;
    bool ready() const {
        return create && init && release && is_error && stream;
    }
};

const ZstdApi& Zstd() {
    static const ZstdApi api = [] {
        ZstdApi z{};
        HMODULE module = GetModuleHandleW(L"tier0.dll");
        if (!module)
            module = LoadLibraryW(L"tier0.dll");
        if (!module)
            return z;
        z.create = reinterpret_cast<ZstdCreate>(reinterpret_cast<void*>(GetProcAddress(module, "V_ZSTD_createDCtx")));
        z.init = reinterpret_cast<ZstdInit>(reinterpret_cast<void*>(GetProcAddress(module, "V_ZSTD_initDStream")));
        z.release = reinterpret_cast<ZstdFree>(reinterpret_cast<void*>(GetProcAddress(module, "V_ZSTD_freeDCtx")));
        z.is_error = reinterpret_cast<ZstdIsError>(reinterpret_cast<void*>(GetProcAddress(module, "V_ZSTD_isError")));
        z.stream =
            reinterpret_cast<ZstdStream>(reinterpret_cast<void*>(GetProcAddress(module, "V_ZSTD_decompressStream")));
        return z;
    }();
    return api;
}

std::wstring AutoGameDir() {
    wchar_t exe[MAX_PATH]{};
    if (!GetModuleFileNameW(nullptr, exe, MAX_PATH))
        return {};
    std::filesystem::path dir = std::filesystem::path(exe).parent_path();
    for (int depth = 0; depth < 7 && !dir.empty(); ++depth) {
        std::error_code ec;
        if (dir.filename() == L"game") {
            const auto csgo = dir / L"csgo";
            if (std::filesystem::is_directory(csgo, ec))
                return csgo.wstring();
        }
        if (dir.filename() == L"csgo" && std::filesystem::is_directory(dir / L"maps", ec))
            return dir.wstring();
        const auto parent = dir.parent_path();
        if (parent == dir)
            break;
        dir = parent;
    }
    return {};
}
std::wstring RootDir() {
    wchar_t buffer[1024]{};
    const DWORD length = GetEnvironmentVariableW(L"ARCTIC_GAME_DIR", buffer, 1024);
    if (length && length < 1024)
        return buffer;
    const std::wstring detected = AutoGameDir();
    if (!detected.empty())
        return detected;
    return L"E:\\SteamLibrary\\steamapps\\common\\Counter-Strike Global Offensive\\game\\csgo";
}

bool ReadAt(const std::wstring& path, std::uint64_t offset, std::uint32_t size, std::string& out) {
    if (!size || size > kMaxPayload)
        return false;
    std::ifstream file(path, std::ios::binary);
    if (!file)
        return false;
    file.seekg(static_cast<std::streamoff>(offset));
    out.resize(size);
    file.read(out.data(), size);
    out.resize(static_cast<std::size_t>(file.gcount()));
    return !out.empty();
}

struct Candidate {
    std::uint16_t preload = 0;
    std::uint16_t archive = 0;
    std::uint32_t offset = 0;
    std::uint32_t length = 0;
    std::size_t entry = 0;
};

// Streaming inflate: no declared size needed, trailing bytes are ignored, and
// the destination grows until the frame terminates.
bool Inflate(const std::string& src, std::size_t srcOffset, std::size_t srcLen, std::string& out, std::string& err) {
    const ZstdApi& z = Zstd();
    if (!z.ready()) {
        err = "no-zstd";
        return false;
    }
    void* dctx = z.create();
    if (!dctx) {
        err = "no-dctx";
        return false;
    }
    z.init(dctx);

    ZstdIn in{src.data() + srcOffset, srcLen, 0};
    std::size_t cap = 16u << 20;
    std::size_t total = 0;
    out.assign(cap, '\0');
    bool ok = false;
    for (;;) {
        ZstdOut ob{out.data() + total, cap - total, 0};
        const std::size_t ret = z.stream(dctx, &ob, &in);
        total += ob.pos;
        if (z.is_error(ret)) {
            err = "stream[" + std::to_string(static_cast<long long>(ret)) + "]";
            break;
        }
        if (ret == 0) {
            ok = true;
            break;
        }
        if (total == cap) {
            if (cap >= kMaxPayload) {
                err = "cap";
                break;
            }
            cap = std::min<std::size_t>(cap * 2, kMaxPayload);
            out.resize(cap);
        } else if (in.pos == in.size) {
            err = "truncated";
            break;
        }
    }
    z.release(dctx);
    if (ok)
        out.resize(total);
    return ok;
}

bool TryCandidate(const std::wstring& root, const std::wstring& directory, const std::string& tree,
                  std::uint32_t treeSize, const Candidate& candidate, std::string& phys, std::string& err) {
    std::string resource;
    if (candidate.preload) {
        if (candidate.entry + 18 + candidate.preload > tree.size()) {
            err = "preload-trunc";
            return false;
        }
        resource.assign(tree.data() + candidate.entry + 18, candidate.preload);
    }
    if (candidate.archive == kEmbedded) {
        std::string rest;
        if (!ReadAt(directory, 28ull + treeSize + candidate.offset, candidate.length + 4096, rest)) {
            err = "read-embedded";
            return false;
        }
        resource += rest;
    } else {
        wchar_t archiveName[64]{};
        wsprintfW(archiveName, L"\\pak01_%03u.vpk", candidate.archive);
        std::string rest;
        if (!ReadAt(root + archiveName, candidate.offset, candidate.length, rest)) {
            err = "read-archive";
            return false;
        }
        resource += rest;
    }

    if (resource.size() < 32) {
        err = "too-small";
        return false;
    }
    std::uint32_t blocksOffset = 0, blockCount = 0;
    std::memcpy(&blocksOffset, resource.data() + 8, 4);
    std::memcpy(&blockCount, resource.data() + 12, 4);
    err = "cnt=" + std::to_string(blockCount);
    if (!blockCount || blockCount > 64)
        return false;
    const std::size_t table = std::size_t(blocksOffset) + 8;
    if (table + blockCount * 12ull > resource.size()) {
        err = "table";
        return false;
    }

    std::string types;
    for (std::uint32_t i = 0; i < blockCount; ++i) {
        std::uint32_t type = 0, blockOffset = 0, blockSize = 0;
        const std::size_t row = table + i * 12ull;
        std::memcpy(&type, resource.data() + row, 4);
        std::memcpy(&blockOffset, resource.data() + row + 4, 4);
        std::memcpy(&blockSize, resource.data() + row + 8, 4);
        types.append(reinterpret_cast<const char*>(&type), 4);
        types += ',';
        if (type != kPhysType)
            continue;

        const std::size_t start = kDataBase + blockOffset;
        err = "types=" + types;
        if (start >= resource.size() || !blockSize)
            return false;
        const std::size_t avail = resource.size() - start;
        const std::size_t blockLen = blockSize < avail ? blockSize : avail;

        const std::size_t window = std::min(kFrameWindow, blockLen);
        std::size_t frame = std::string::npos;
        for (std::size_t k = 0; k + 4 <= window; ++k) {
            if (std::memcmp(resource.data() + start + k, kZstdMagic, 4) == 0) {
                frame = k;
                break;
            }
        }
        if (frame == std::string::npos) {
            err = "no-magic types=" + types;
            return false;
        }

        return Inflate(resource, start + frame, blockLen - frame, phys, err);
    }
    err = "no-PHYS types=" + types;
    return false;
}
} // namespace

bool ReadMapPhysics(const std::string& map, std::string& phys, std::string& error) {
    phys.clear();
    error.clear();
    if (map.empty()) {
        error = "no map";
        return false;
    }
    const std::wstring root = RootDir();
    const std::wstring directory = root + L"\\maps\\" + std::wstring(map.begin(), map.end()) + L".vpk";

    std::string header;
    if (!ReadAt(directory, 0, 28, header)) {
        error = "no map vpk";
        return false;
    }
    std::uint32_t signature = 0, treeSize = 0;
    std::uint16_t version = 0;
    std::memcpy(&signature, header.data(), 4);
    std::memcpy(&version, header.data() + 4, 2);
    std::memcpy(&treeSize, header.data() + 8, 4);
    if (signature != kSignature || version != 2 || !treeSize || treeSize > (64u << 20)) {
        error = "unexpected vpk header";
        return false;
    }

    std::string tree;
    if (!ReadAt(directory, 28, treeSize, tree)) {
        error = "vpk tree unreadable";
        return false;
    }

    const std::string needle = std::string("world_physics") + '\0';
    std::vector<Candidate> candidates;
    for (std::size_t at = tree.find(needle); at != std::string::npos; at = tree.find(needle, at + 1)) {
        const std::size_t end = at + needle.size();
        if (end + 18 > tree.size())
            continue;
        std::uint16_t terminator = 0;
        std::memcpy(&terminator, tree.data() + end + 16, 2);
        if (terminator != 0xFFFF)
            continue;
        Candidate candidate{};
        std::memcpy(&candidate.preload, tree.data() + end + 4, 2);
        std::memcpy(&candidate.archive, tree.data() + end + 6, 2);
        std::memcpy(&candidate.offset, tree.data() + end + 8, 4);
        std::memcpy(&candidate.length, tree.data() + end + 12, 4);
        candidate.entry = end;
        if (!candidate.length || candidate.length > kMaxPayload)
            continue;
        candidates.push_back(candidate);
    }
    if (candidates.empty()) {
        error = "world_physics missing from vpk";
        return false;
    }

    std::string trace = "n=" + std::to_string(candidates.size());
    for (const Candidate& candidate : candidates) {
        std::string err;
        if (TryCandidate(root, directory, tree, treeSize, candidate, phys, err))
            return true;
        trace += " [" + std::to_string(candidate.length) + ":" + err + "]";
    }
    error = trace;
    return false;
}

namespace {
void MeshLog(const std::string& map, const std::string& text) {
    std::ofstream out("C:/Users/Owner/Documents/Cheating/Arctic-CS2/physmesh.txt", std::ios::app);
    out << map << ": " << text << "\n";
}
}
std::shared_ptr<const CollisionMesh> BuildMapPhysicsMesh(const std::string& map, std::string& error, std::vector<Vec3>* soupOut) {
    std::string blob;
    if (!ReadMapPhysics(map, blob, error)) return {};
    if (blob.size() < 0x900) { error = "phys too small"; return {}; }

    std::vector<Vec3> soup;
    soup.reserve(400000);
    std::vector<Vec3> run;
    Vec3 lo{}, hi{};

    auto good = [&](std::size_t at, Vec3& out) {
        if (at + 24 > blob.size()) return false;
        double v[3];
        std::memcpy(v, blob.data() + at, 24);
        if (!std::isfinite(v[0]) || !std::isfinite(v[1]) || !std::isfinite(v[2])) return false;
        if (std::abs(v[0]) > 16384.0 || std::abs(v[1]) > 16384.0)
            return false;
        if (v[2] < -4096.0 || v[2] > 8192.0)
            return false;
        if (std::abs(v[0]) + std::abs(v[1]) + std::abs(v[2]) < 0.1)
            return false;
        out = Vec3{static_cast<float>(v[0]), static_cast<float>(v[1]), static_cast<float>(v[2])};
        return true;
    };
    auto flush = [&]() {
        if (run.size() >= 3) {
            const Vec3 extent{hi.x - lo.x, hi.y - lo.y, hi.z - lo.z};
            const float span = extent.length();
            if (span > 20.0f && span < 40000.0f) {
                for (std::size_t i = 1; i + 1 < run.size(); ++i) {
                    soup.push_back(run[0]);
                    soup.push_back(run[i]);
                    soup.push_back(run[i + 1]);
                }
            }
        }
        run.clear();
    };

    std::size_t at = 0x700;
    while (at + 24 <= blob.size() && soup.size() < 900000) {
        Vec3 p{};
        if (!good(at, p)) { if (!run.empty()) flush(); at += 8; continue; }
        if (run.empty()) { Vec3 nxt{}; if (!good(at + 24, nxt)) { at += 8; continue; } }
        if (!run.empty()) {
            const Vec3 d{p.x - run.back().x, p.y - run.back().y, p.z - run.back().z};
            if (d.length() > 250.0f) { flush(); at += 8; continue; }
        }
        if (run.empty()) { lo = p; hi = p; }
        else {
            lo.x = std::min(lo.x, p.x); lo.y = std::min(lo.y, p.y); lo.z = std::min(lo.z, p.z);
            hi.x = std::max(hi.x, p.x); hi.y = std::max(hi.y, p.y); hi.z = std::max(hi.z, p.z);
        }
        run.push_back(p);
        at += 24;
    }
    flush();
    if (soup.size() < 9) { MeshLog(map, "v6 none soup=" + std::to_string(soup.size())); error = "no triangles in phys"; return {}; }
    if (soupOut) *soupOut = soup;
    auto mesh = CollisionMesh::FromTriangles(soup);
    if (!mesh) { MeshLog(map, "v6 build failed"); error = "phys mesh build failed"; return {}; }
    const auto bb = mesh->Bounds();
    MeshLog(map, "v6 tris=" + std::to_string(mesh->TriangleCount()) + " lo=" + std::to_string(bb[0].x) + "," + std::to_string(bb[0].y) + "," + std::to_string(bb[0].z) + " hi=" + std::to_string(bb[1].x) + "," + std::to_string(bb[1].y) + "," + std::to_string(bb[1].z));
    error.clear();
    return mesh;
}

// Persist the parsed physics soup as OBJ so the next load skips the rebuild.
// The loader accepts a manifest-less OBJ, so no hashes or JSON are needed here.
bool SaveMapObj(const std::string& map, const std::filesystem::path& objPath, std::string& error) {
    std::vector<Vec3> soup;
    auto mesh = BuildMapPhysicsMesh(map, error, &soup);
    if (!mesh) return false;
    if (soup.size() < 9) { error = "no triangles to export"; return false; }
    std::error_code ec;
    if (!objPath.parent_path().empty()) std::filesystem::create_directories(objPath.parent_path(), ec);
    const std::wstring pending = objPath.wstring() + L".pending";
    std::ofstream out(pending, std::ios::binary);
    if (!out) { error = "obj write failed"; return false; }
    for (const auto& v : soup) out << "v " << v.x << " " << v.y << " " << v.z << "\n";
    for (std::size_t i = 0; i + 2 < soup.size(); i += 3)
        out << "f " << (i + 1) << " " << (i + 2) << " " << (i + 3) << "\n";
    out.flush();
    if (!out) { error = "obj write failed"; return false; }
    out.close();
    std::filesystem::rename(pending, objPath, ec);
    if (ec) { std::error_code rm; std::filesystem::remove(pending, rm); error = "obj rename failed"; return false; }
    error.clear();
    return true;
}

bool DumpMapPhysics(const std::string& map, std::string& error) {
    std::string phys;
    if (!ReadMapPhysics(map, phys, error))
        return false;
    wchar_t temp[MAX_PATH]{};
    GetTempPathW(MAX_PATH, temp);
    wchar_t name[128]{};
    wsprintfW(name, L"arctic_phys_%hs.bin", map.c_str());
    std::ofstream out(std::wstring(temp) + name, std::ios::binary);
    if (!out) {
        error = "dump write failed";
        return false;
    }
    out.write(phys.data(), static_cast<std::streamsize>(phys.size()));
    return true;
}

// ARCTIC-GATE: a heuristic mesh below this count is worse than a flat floor.
constexpr size_t kMinMapTriangles = 20000;

std::shared_ptr<const CollisionMesh> GetMapMesh(const std::string& map, std::string& error) {
    static std::mutex mutex;
    auto& cache = arctic::lazyStatic<std::map<std::string, std::shared_ptr<const CollisionMesh>>>();
    std::lock_guard<std::mutex> lock(mutex);
    const auto it = cache.find(map);
    if (it != cache.end()) {
        error.clear();
        return it->second;
    }

    if (SafeMapName(map)) {
        const std::filesystem::path obj =
            std::filesystem::path("C:/Users/Owner/Documents/Cheating/Arctic-CS2/maps") / (map + ".obj");
        std::error_code ec;
        if (std::filesystem::is_regular_file(obj, ec)) {
            std::string loadError;
            auto mesh = CollisionMesh::LoadObj(obj, loadError);
            if (mesh && mesh->TriangleCount() > 0) {
                cache[map] = mesh;
                error.clear();
                return mesh;
            }
        }
    }

    std::string local;
    auto mesh = BuildMapPhysicsMesh(map, local);
    if (mesh) {
        cache[map] = mesh;
        error.clear();
        return mesh;
    }
    error = local;
    return {};
}

CollisionProvider MakeMapProvider(const std::string& map, float floorHeight, std::string& error) {
    auto mesh = GetMapMesh(map, error);
    if (mesh && mesh->TriangleCount() > 0)
        return MakeMeshProvider(mesh);
    error = error.empty() ? "map mesh unavailable, using flat floor" : error + "; using flat floor";
    return MakeLocalFloorProvider(floorHeight);
}

// ARCTIC-GRENADE-FIX-BEGIN (map provider)
// ARCTIC-MAPNAME: the engine global vars beat a possibly stale GSI payload. The
// cheat is internal, so the live level name is already in-process.
std::string LiveMapName() {
    const auto snap = runtime_offsets::Current();
    if (!snap) return {};
    const auto gv = snap->Global("dwGlobalVars");
    const auto off = snap->OptionalField("CGlobalVarsBase::mapname");
    if (!gv || !off) return {};
    uintptr_t p = 0;
    if (!local_memory::Read(snap->client + gv, &p, sizeof(p)) || !p) return {};
    char buf[260]{};
    if (!local_memory::Read(p + off, buf, sizeof(buf) - 1)) return {};
    std::string s(buf);
    const auto slash = s.find_last_of("/\\");
    if (slash != std::string::npos) s = s.substr(slash + 1);
    return s;
}

bool LocalThrowContext(std::string& map, Vec3& origin) {
    map.clear();
    origin = Vec3{};
#ifdef _WIN32
    const std::string engineMap = LiveMapName();
    map = engineMap.empty() ? Gsi().Snapshot().map : engineMap;
    MeshLog(map.empty() ? std::string("?") : map, std::string("map-src=") + (engineMap.empty() ? "gsi" : "engine"));
    const auto snap = runtime_offsets::Current();
    if (!snap) return false;
    const auto scene = snap->OptionalField("C_BaseEntity::m_pGameSceneNode");
    const auto absOrigin = snap->OptionalField("CGameSceneNode::m_vecAbsOrigin");
    const auto localG = snap->Global("dwLocalPlayerPawn");
    if (!scene || !absOrigin || !localG) return false;
    uintptr_t local = 0, node = 0;
    if (!local_memory::Read(snap->client + localG, &local, sizeof(local)) || !local) return false;
    if (!local_memory::Read(local + scene, &node, sizeof(node)) || !node) return false;
    Vec3 p{};
    if (!local_memory::Read(node + absOrigin, &p, sizeof(p))) return false;
    if (!p.finite()) return false;
    origin = p;
    return true;
#else
    return false;
#endif
}

CollisionProvider MakeAutoProvider(float floorHeight, std::string* error) {
    std::string map, detail;
    Vec3 feet{};
    CollisionProvider provider;
    if (LocalThrowContext(map, feet)) provider = MakeMapProvider(map, feet.z, detail);
    else { detail = "no local player/map; using flat floor"; provider = MakeLocalFloorProvider(floorHeight); }
    if (error) *error = detail;
    return provider;
}
// ARCTIC-GRENADE-FIX-END
} // namespace arctic::grenades










