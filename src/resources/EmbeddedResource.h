#pragma once
#include <windows.h>
#include <cstddef>
#include <cstdint>

namespace resources {
    // Returns a pointer into the mapped image. The data is read-only and lives
    // as long as the module does; do not free it.
    inline bool Load(HMODULE module, std::uint32_t id, const void*& data, std::size_t& size) {
        const HRSRC found = FindResourceW(module, MAKEINTRESOURCEW(id), MAKEINTRESOURCEW(10));
        if (!found) return false;
        const HGLOBAL handle = LoadResource(module, found);
        if (!handle) return false;
        data = LockResource(handle);
        size = SizeofResource(module, found);
        return data && size;
    }
}