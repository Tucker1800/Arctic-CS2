#pragma once
#include <cstdint>
#include <cstring>
#include <functional>
#include <limits>
#include <map>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <vector>

// Platform-independent scanner and bounded schema reader. Memory access is
// supplied by the caller; no function pointers from the game are invoked.
namespace runtime_offsets::core {
struct Section { uintptr_t rva; std::vector<std::uint8_t> bytes; };
struct Pattern {
    std::string name, signature, subName, subSignature;
    int offset = 0, size = 0, readSize = 4, subOffset = 0;
    bool rip = false;
    bool address = false;
};
inline std::optional<std::vector<int>> Parse(const std::string& signature) {
    std::vector<int> bytes;
    std::istringstream stream(signature);
    std::string token;
    while (stream >> token) {
        if (bytes.size() >= 256) return {};
        if (token == "?" || token == "??") { bytes.push_back(-1); continue; }
        if (token.size() != 2 || token.find_first_not_of("0123456789abcdefABCDEF") != std::string::npos) return {};
        bytes.push_back(std::stoi(token, nullptr, 16));
    }
    if (bytes.empty()) return {};
    bool concrete = false;
    for (int b : bytes) concrete |= b >= 0;
    if (!concrete) return {};
    return bytes;
}
struct Match { const Section* section; std::size_t position; };
inline std::optional<Match> Unique(const std::vector<Section>& sections, const std::string& signature) {
    const auto pattern = Parse(signature);
    if (!pattern) return {};
    const std::size_t length = pattern->size();
    // Candidates are located with memchr on the first concrete byte instead of
    // stepping every position. At 128 MB of code across three modules that is the
    // difference between one pass finishing and one pass never finishing.
    std::size_t anchor = 0;
    while (anchor < length && (*pattern)[anchor] < 0) ++anchor;
    if (anchor == length) return {};
    const auto needle = static_cast<unsigned char>((*pattern)[anchor]);

    std::optional<Match> match;
    for (const auto& section : sections) {
        if (section.bytes.size() < length) continue;
        const auto last = section.bytes.size() - length;
        const std::uint8_t* const base = section.bytes.data();
        for (std::size_t i = 0; i <= last; ) {
            const void* const hit = std::memchr(base + i + anchor, needle, last - i + 1);
            if (!hit) break;
            const auto at = static_cast<std::size_t>(
                static_cast<const std::uint8_t*>(hit) - base) - anchor;
            bool equal = true;
            for (std::size_t j = 0; j < length; ++j)
                if ((*pattern)[j] >= 0 && base[at + j] != (*pattern)[j]) { equal = false; break; }
            if (equal) {
                if (match) return {}; // Ambiguous signatures are never accepted.
                match = Match{ &section, at };
            }
            i = at + 1;
        }
    }
    return match;
}
inline std::optional<std::uint32_t> Immediate(const Match& match, int offset, int width) {
    if (offset < 0 || (width != 1 && width != 4)) return {};
    const auto& bytes = match.section->bytes;
    const auto at = match.position + static_cast<std::size_t>(offset);
    if (at > bytes.size() || static_cast<std::size_t>(width) > bytes.size() - at) return {};
    std::uint32_t value = 0;
    std::memcpy(&value, bytes.data() + at, width);
    return value;
}
inline std::optional<uintptr_t> Resolve(const std::vector<Section>& sections, uintptr_t imageSize, const Pattern& p) {
    const auto match = Unique(sections, p.signature);
    if (!match) return {};
    if (p.address) {
        const auto address = match->section->rva + match->position;
        return address < imageSize ? std::optional<uintptr_t>(address) : std::nullopt;
    }
    const auto raw = Immediate(*match, p.offset, p.rip ? 4 : p.readSize);
    if (!raw) return {};
    std::int64_t value = *raw;
    if (p.rip) {
        if (p.size <= 0 || p.size > 256) return {};
        std::int32_t displacement;
        std::memcpy(&displacement, &*raw, sizeof(displacement));
        value = static_cast<std::int64_t>(match->section->rva + match->position) + p.size + displacement;
    }
    if (value < 0 || static_cast<uintptr_t>(value) >= imageSize) return {};
    return static_cast<uintptr_t>(value);
}
using Reader = std::function<bool(uintptr_t, void*, std::size_t)>;
template<class T> bool Read(const Reader& reader, uintptr_t address, T& value) {
    return address >= 0x10000 && address <= 0x00007fffffff0000ull - sizeof(T) &&
        reader(address, &value, sizeof(T));
}
inline std::string String(const Reader& reader, uintptr_t address) {
    std::string value;
    for (unsigned i = 0; i < 128; ++i) {
        char ch = 0;
        if (!Read(reader, address + i, ch)) return {};
        if (!ch) return value;
        if (static_cast<unsigned char>(ch) < 32 || static_cast<unsigned char>(ch) > 126) return {};
        value += ch;
    }
    return {};
}
// SchemaSystem layout used by RuntimeCS2OffsetDumper. Its own layout is not
// discoverable from schema, so every count and traversal is explicitly bounded.
inline std::map<std::string, uintptr_t> Schemas(const Reader& reader, uintptr_t root,
    const std::set<std::string>& wanted) {
    std::map<std::string, uintptr_t> result;
    std::int32_t scopes = 0;
    uintptr_t list = 0;
    if (!Read(reader, root + 0x190, scopes) || scopes < 1 || scopes > 128 ||
        !Read(reader, root + 0x198, list) || list < 0x10000) return result;
    std::set<uintptr_t> seen;
    unsigned fieldBudget = 65536;
    for (int scope = 0; scope < scopes; ++scope) {
        uintptr_t pointer = 0;
        if (!Read(reader, list + scope * 8, pointer) || pointer < 0x10000) continue;
        if (String(reader, pointer + 8) != "client.dll") continue;
        const uintptr_t hash = pointer + 0x560;
        std::int32_t allocated = 0;
        if (!Read(reader, hash + 0x0c, allocated) || allocated < 1 || allocated > 32768) continue;
        for (unsigned bucket = 0; bucket < 256; ++bucket) {
            uintptr_t node = 0;
            if (!Read(reader, hash + 0x60 + bucket * 0x18 + 0x10, node)) continue;
            while (node >= 0x10000) {
                if (seen.size() >= 32768 || !seen.insert(node).second) break;
                uintptr_t data = 0, next = 0, name = 0, fields = 0;
                if (!Read(reader, node + 8, next) || !Read(reader, node + 0x10, data)) break;
                node = next;
                if (!Read(reader, data + 8, name)) continue;
                const auto className = String(reader, name);
                bool needed = false;
                for (const auto& field : wanted) if (field.compare(0, className.size()+2, className+"::") == 0) { needed = true; break; }
                if (!needed || className.empty()) continue;
                std::int16_t count = 0;
                if (!Read(reader, data + 0x24, count) || count < 0 || count > 8192 ||
                    !Read(reader, data + 0x30, fields) || fields < 0x10000) continue;
                for (int i = 0; i < count; ++i) {
                    if (!fieldBudget--) return {};
                    uintptr_t fieldName = 0;
                    std::int32_t offset = -1;
                    const auto entry = fields + i * 0x20;
                    if (!Read(reader, entry, fieldName)) continue;
                    const auto key = className + "::" + String(reader, fieldName);
                    if (!wanted.count(key) || !Read(reader, entry + 0x10, offset) || offset < 0 || offset > 0x10000) continue;
                    // Conflicting duplicate metadata invalidates the dump.
                    const auto old = result.find(key);
                    if (old != result.end() && old->second != static_cast<uintptr_t>(offset)) return {};
                    result[key] = static_cast<uintptr_t>(offset);
                }
            }
        }
    }
    return result;
}
}
