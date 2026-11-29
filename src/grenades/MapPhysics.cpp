#include "src/grenades/MapPhysics.hpp"
#include <windows.h>
#include <cstring>
#include <fstream>

namespace arctic::grenades {
namespace {
constexpr std::uint32_t kSignature = 0x55AA1234u;
constexpr std::uint16_t kEmbedded = 0x7FFFu;

std::wstring RootDir() {
    wchar_t buffer[1024]{};
    const DWORD length = GetEnvironmentVariableW(L"ARCTIC_GAME_DIR", buffer, 1024);
    if (length && length < 1024) return buffer;
    return L"E:\\SteamLibrary\\steamapps\\common\\Counter-Strike Global Offensive\\game\\csgo";
}
bool ReadAt(const std::wstring& path, std::uint64_t offset, std::uint32_t size, std::string& out) {
    if (!size || size > (256u << 20)) return false;
    std::ifstream file(path, std::ios::binary);
    if (!file) return false;
    file.seekg(static_cast<std::streamoff>(offset));
    out.resize(size);
    file.read(out.data(), size);
    return file.gcount() == static_cast<std::streamsize>(size);
}
bool ReadString(const std::string& tree, std::size_t& at, std::string& out) {
    out.clear();
    while (at < tree.size() && tree[at]) out.push_back(tree[at++]);
    if (at >= tree.size()) return false;
    ++at;
    return true;
}
}

bool ReadMapPhysics(const std::string& map, std::string& phys, std::string& error) {
    phys.clear();
    error.clear();
    if (map.empty()) { error = "no map"; return false; }
    const std::wstring root = RootDir();
    const std::wstring directory = root + L"\\pak01_dir.vpk";

    std::string header;
    if (!ReadAt(directory, 0, 16, header)) { error = "no pak01_dir.vpk"; return false; }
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
    if (!ReadAt(directory, 16, treeSize, tree)) { error = "vpk tree unreadable"; return false; }

    const std::string wantedPath = "maps/" + map;
    std::size_t at = 0, preloadBase = 0;
    std::string ext, path, name;
    if (!ReadString(tree, at, ext)) { error = "vpk tree malformed"; return false; }

    bool found = false;
    std::size_t preloadHere = 0;
    std::size_t preloadHere = 0;
    std::uint32_t entryOffset = 0, entryLength = 0;
    std::uint16_t archive = 0, preloadBytes = 0;

    while (at + 2 <= tree.size()) {
        std::uint16_t marker = 0;
        std::memcpy(&marker, tree.data() + at, 2);
        if (marker == 0xFFFF) {
            at += 2;
            if (!ReadString(tree, at, ext) || ext.empty()) break;
            continue;
        }
        if (!ReadString(tree, at, path) || !ReadString(tree, at, name)) break;
        if (at + 16 > tree.size()) break;
        std::memcpy(&preloadBytes, tree.data() + at + 4, 2);
        std::memcpy(&archive, tree.data() + at + 6, 2);
        std::memcpy(&entryOffset, tree.data() + at + 8, 4);
        std::memcpy(&entryLength, tree.data() + at + 12, 4);
        at += 16;
        preloadHere = preloadBase;
        preloadBase += preloadBytes;
        if (path == wantedPath && name == "world_physics" && ext == "vmdl_c") {
            found = true;
            break;
        }
    }
    if (!found) { error = "world_physics missing from vpk"; return false; }

    std::string resource;
    if (archive == kEmbedded) {
        if (!ReadAt(directory, 16ull + treeSize + preloadHere + preloadBytes, entryLength, resource)) {
            error = "embedded physics unreadable";
            return false;
        }
    } else {
        wchar_t archiveName[64]{};
        wsprintfW(archiveName, L"\\pak01_%03u.vpk", archive);
        if (!ReadAt(root + archiveName, entryOffset, entryLength, resource)) {
            error = "physics archive unreadable";
            return false;
        }
    }

    if (resource.size() < 16) { error = "resource too small"; return false; }
    std::uint32_t blocksOffset = 0, blockCount = 0;
    std::memcpy(&blocksOffset, resource.data() + 8, 4);
    std::memcpy(&blockCount, resource.data() + 12, 4);
    if (!blockCount || blockCount > 64 || blocksOffset < 16 ||
        blocksOffset + blockCount * 12ull > resource.size()) {
        error = "resource block table invalid";
        return false;
    }
    for (std::uint32_t i = 0; i < blockCount; ++i) {
        std::uint32_t type = 0, offset = 0, size = 0;
        const std::size_t entry = blocksOffset + i * 12ull;
        std::memcpy(&type, resource.data() + entry, 4);
        std::memcpy(&offset, resource.data() + entry + 4, 4);
        std::memcpy(&size, resource.data() + entry + 8, 4);
        if (type != 0x53594850u) continue;
        const std::size_t start = blocksOffset + offset;
        if (!size || start + size > resource.size()) { error = "PHYS block out of range"; return false; }
        phys.assign(resource.data() + start, size);
        return true;
    }
    error = "no PHYS block";
    return false;
}

bool DumpMapPhysics(const std::string& map, std::string& error) {
    std::string phys;
    if (!ReadMapPhysics(map, phys, error)) return false;
    wchar_t temp[MAX_PATH]{};
    GetTempPathW(MAX_PATH, temp);
    wchar_t name[128]{};
    wsprintfW(name, L"arctic_phys_%hs.bin", map.c_str());
    std::ofstream out(std::wstring(temp) + name, std::ios::binary);
    if (!out) { error = "dump write failed"; return false; }
    out.write(phys.data(), phys.size());
    return true;
}
}
