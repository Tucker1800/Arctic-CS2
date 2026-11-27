#include "src/runtime/Lazy_Static.h"
#pragma once
#include <windows.h>
#include <cstddef>
#include <cstdint>
#include <cwchar>
#include <vector>

extern "C" void WINAPI ArcticLogText(const char* text);

namespace resources {
    // Backing store for the disk fallback, one buffer per resource. The caller keeps
    // the returned pointer (the offsets pointer is used on every refresh tick), so
    // the storage has to outlive the call and must not move.
    inline std::vector<std::uint8_t>& FallbackBuffer(const wchar_t* leaf) {
        auto& offsets = arctic::lazyStatic<std::vector<std::uint8_t>>();
        auto& icons = arctic::lazyStatic<std::vector<std::uint8_t>>();
        if (leaf && std::wcscmp(leaf, L"Runtime-Offsets.json") == 0) return offsets;
        return icons;
    }

    // Reads 'leaf' from the directory holding the host executable. Used when the
    // image has no .rsrc, which is what a mapper that strips the section leaves.
    inline bool LoadFromDisk(const wchar_t* leaf, const void*& data, std::size_t& size) {
        ArcticLogText("res: disk");
        if (!leaf) return false;

        wchar_t dir[MAX_PATH];
        const DWORD len = GetModuleFileNameW(nullptr, dir, DWORD(std::size(dir)));
        if (!len || len >= DWORD(std::size(dir))) return false;

        wchar_t* slash = nullptr;
        for (wchar_t* p = dir; *p; ++p)
            if (*p == L'\\' || *p == L'/') slash = p;
        if (!slash) return false;
        slash[1] = 0;   // keep the separator

        wchar_t path[MAX_PATH];
        if (std::wcslen(dir) + std::wcslen(leaf) >= std::size(path)) {
            ArcticLogText("res: disk path too long");
            return false;
        }
        wcscpy_s(path, dir);
        wcscat_s(path, leaf);

        const HANDLE file = CreateFileW(path, GENERIC_READ,
            FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING,
            FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file == INVALID_HANDLE_VALUE) {
            ArcticLogText("res: disk open failed");
            return false;
        }

        LARGE_INTEGER fileSize{};
        if (!GetFileSizeEx(file, &fileSize) || fileSize.QuadPart <= 0
            || fileSize.QuadPart > 64 * 1024 * 1024) {
            ArcticLogText("res: disk size bad");
            CloseHandle(file);
            return false;
        }

        auto& buffer = FallbackBuffer(leaf);
        buffer.resize(std::size_t(fileSize.QuadPart));

        DWORD read = 0;
        const BOOL ok = ReadFile(file, buffer.data(), DWORD(buffer.size()), &read, nullptr);
        CloseHandle(file);
        if (!ok || read != buffer.size()) {
            ArcticLogText("res: disk read failed");
            buffer.clear();
            return false;
        }

        data = buffer.data();
        size = buffer.size();
        ArcticLogText("res: disk ok");
        return true;
    }

    // Returns a pointer that lives as long as the process. Resource first so a
    // loader-mapped image keeps using the embedded copy; disk only when the section
    // is absent.
    inline bool Load(HMODULE module, std::uint32_t id, const void*& data, std::size_t& size,
        const wchar_t* diskLeaf = nullptr) {

        ArcticLogText("res: find");
        const HRSRC found = FindResourceW(module, MAKEINTRESOURCEW(id), MAKEINTRESOURCEW(10));
        ArcticLogText(found ? "res: found" : "res: not found");
        if (found) {
            ArcticLogText("res: load");
            const HGLOBAL handle = LoadResource(module, found);
            ArcticLogText(handle ? "res: loaded" : "res: load failed");
            if (handle) {
                data = LockResource(handle);
                size = SizeofResource(module, found);
                if (data && size) {
                    ArcticLogText("res: ok");
                    return true;
                }
            }
        }
        return LoadFromDisk(diskLeaf, data, size);
    }
}