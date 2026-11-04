#pragma once
#include "src/memory/BuildCompatibility.hpp"
#include <atomic>
#include <cstdint>
#include <filesystem>
#include <map>
#include <memory>
#include <string>

namespace runtime_offsets {
struct Snapshot {
    uintptr_t client = 0, engine = 0, schema = 0;
    int build = 0;
    bool miscReady = false, espReady = false, bhopReady = false, skinLayoutReady = false;
    std::map<std::string, uintptr_t> globals, fields;
    uintptr_t Global(const char* name) const { return globals.at(name); }
    uintptr_t Field(const char* name) const { return fields.at(name); }
};
// Consumers hold an immutable snapshot for an entire sample/attachment.
inline std::shared_ptr<const Snapshot> published;
inline std::shared_ptr<const Snapshot> Current() { return std::atomic_load(&published); }
// Call only from the existing DLL worker, never DllMain or Present.
void Refresh(const std::filesystem::path& config);
std::string Status();
}
