#pragma once
#include "src/memory/BuildCompatibility.hpp"
#include <atomic>
#include <cstdint>
#include <cstddef>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace runtime_offsets {
    struct Snapshot {
        uintptr_t client = 0, engine = 0, schema = 0, particles = 0;
        int build = 0;
        bool miscReady = false, espReady = false, bhopReady = false, skinLayoutReady = false;
        // Unverified builds use schema-backed reads and entity-layout validation;
        // fixed native entry points remain restricted to verified builds.
        bool schemaLayout = false;
        // Expected native-skin members whose resolved offset no longer matches.
        // Empty means the fixed item layout is still valid for this build.
        std::vector<std::string> skinMismatch;
        std::map<std::string, uintptr_t> globals, fields;
        uintptr_t Global(const char* name) const { return globals.at(name); }
        uintptr_t Field(const char* name) const { return name ? fields.at(name) : 0; }
        uintptr_t OptionalField(const char* name) const {
            const auto it = name ? fields.find(name) : fields.end();
            return it == fields.end() ? 0 : it->second;
        }
    };
    // Consumers hold an immutable snapshot for an entire sample/attachment.
    inline std::atomic<std::shared_ptr<const Snapshot>> published;
    inline std::shared_ptr<const Snapshot> Current() { return published.load(); }
    // Call only from the existing DLL worker, never DllMain or Present.
    void Refresh(const char* begin, std::size_t bytes);
    std::string Status();
}





