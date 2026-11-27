#include "src/runtime/Lazy_Static.h"
#include "resolver.h"
#include <vector>
#include <string>
#include <cstdio>

namespace resolver {
    namespace {

        struct Slot { std::string name; uintptr_t value; bool required; bool ok; };
        std::vector<Slot> g_slots;

        bool Parse(const char* text, std::vector<std::uint8_t>& bytes, std::vector<std::uint8_t>& mask) {
            for (const char* p = text; *p;) {
                while (*p == ' ') ++p;
                if (!*p) break;
                if (*p == '?') {
                    bytes.push_back(0); mask.push_back(0);
                    ++p;
                    if (*p == '?') ++p;
                }
                else {
                    auto hex = [](char c) -> int {
                        if (c >= '0' && c <= '9') return c - '0';
                        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
                        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
                        return -1;
                        };
                    const int hi = hex(p[0]);
                    const int lo = p[1] ? hex(p[1]) : -1;
                    if (hi < 0 || lo < 0) return false;
                    bytes.push_back(static_cast<std::uint8_t>((hi << 4) | lo));
                    mask.push_back(0xFF);
                    p += 2;
                }
            }
            return !bytes.empty();
        }

    } // namespace

    uintptr_t Scan(HMODULE module, const char* pattern) {
        std::vector<std::uint8_t> bytes, mask;
        if (!module || !pattern || !Parse(pattern, bytes, mask)) return 0;

        const auto* base = reinterpret_cast<const std::uint8_t*>(module);
        const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
        const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
        const auto* section = IMAGE_FIRST_SECTION(nt);

        for (WORD s = 0; s < nt->FileHeader.NumberOfSections; ++s, ++section) {
            if (!(section->Characteristics & IMAGE_SCN_MEM_EXECUTE)) continue;
            const std::size_t size = section->Misc.VirtualSize
                ? section->Misc.VirtualSize : section->SizeOfRawData;
            if (size < bytes.size()) continue;
            const auto* begin = base + section->VirtualAddress;
            const std::size_t last = size - bytes.size();
            for (std::size_t i = 0; i <= last; ++i) {
                std::size_t k = 0;
                for (; k < bytes.size(); ++k)
                    if (mask[k] && begin[i + k] != bytes[k]) break;
                if (k == bytes.size()) return reinterpret_cast<uintptr_t>(begin + i);
            }
        }
        return 0;
    }

    uintptr_t RipRelative(uintptr_t at, int dispOffset, int instrLen) {
        if (!at) return 0;
        std::int32_t disp = 0;
        __try {
            disp = *reinterpret_cast<const std::int32_t*>(at + dispOffset);
        }
        __except (EXCEPTION_EXECUTE_HANDLER) {
            return 0;
        }
        return at + instrLen + static_cast<std::intptr_t>(disp);
    }

    uintptr_t Global(HMODULE module, const char* pattern) {
        const uintptr_t at = Scan(module, pattern);
        const uintptr_t target = RipRelative(at);
        if (!target) return 0;
        __try {
            return *reinterpret_cast<const uintptr_t*>(target);
        }
        __except (EXCEPTION_EXECUTE_HANDLER) {
            return 0;
        }
    }

    bool Bind(const char* name, uintptr_t value, bool required) {
        if (!name) return false;
        for (auto& slot : g_slots) {
            if (slot.name == name) {
                slot = {name, value, required, value != 0};
                return slot.ok;
            }
        }
        g_slots.push_back({ name, value, required, value != 0 });
        return value != 0;
    }

    bool Ok(const char* name) {
        if (!name) return false;
        for (const auto& slot : g_slots)
            if (slot.name == name) return slot.ok;
        return false;
    }

    void Reset() { g_slots.clear(); }

    void Report(HMODULE module, int build) {
        wchar_t dir[MAX_PATH]{};
        if (!GetTempPathW(MAX_PATH, dir)) return;
        const std::wstring path = std::wstring(dir) + L"Arctic-offsets.txt";
        std::string report = "build=" + std::to_string(build) + " module=" +
            std::to_string(reinterpret_cast<uintptr_t>(module)) + "\n";
        for (const auto& slot : g_slots)
            report += std::string(slot.ok ? "RESOLVED " : "UNRESOLVED ") + slot.name +
                (slot.required ? " (required)\n" : " (optional)\n");
        auto& lastReport = arctic::lazyStatic<std::string>();
        if (report == lastReport) return;
        HANDLE f = CreateFileW(path.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ, nullptr,
            OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (f == INVALID_HANDLE_VALUE) return;

        DWORD w = 0;
        if (WriteFile(f, report.data(), static_cast<DWORD>(report.size()), &w, nullptr) && w == report.size())
            lastReport = std::move(report);
        CloseHandle(f);
    }
} // namespace resolver
