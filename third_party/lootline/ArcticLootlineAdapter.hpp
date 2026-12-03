#pragma once
#include "patterns.hpp"
#include "../../src/memory/LocalMemory.hpp"
#include "../../src/memory/PatternCache.hpp"
#include <vector>
#include <sstream>
#include <cstdint>
#include <memory>
#include <mutex>

namespace M {
    namespace detail {

        struct SectionCopy {
            std::uint32_t rva = 0;
            std::vector<std::uint8_t> bytes;
        };

        struct ModuleImage {
            std::uintptr_t base = 0;
            std::uint32_t  timestamp = 0;
            std::size_t    imageSize = 0;
            std::vector<SectionCopy> sections;
        };

        inline std::mutex g_imageMutex;
        inline std::shared_ptr<const ModuleImage> g_image;

        inline bool ParseHeaders(std::uintptr_t base, IMAGE_DOS_HEADER& dos, IMAGE_NT_HEADERS64& nt)
        {
            if (!local_memory::Read(base, &dos, sizeof(dos)) || dos.e_magic != IMAGE_DOS_SIGNATURE)
                return false;
            if (dos.e_lfanew <= 0 || dos.e_lfanew > 4096)
                return false;
            if (!local_memory::Read(base + dos.e_lfanew, &nt, sizeof(nt)) || nt.Signature != IMAGE_NT_SIGNATURE)
                return false;
            return true;
        }

        // One copy of a module's executable sections, rebuilt only when the module key changes.
        inline std::shared_ptr<const ModuleImage> AcquireImage(std::uintptr_t base, const IMAGE_DOS_HEADER& dos, const IMAGE_NT_HEADERS64& nt)
        {
            const std::uint32_t stamp = nt.FileHeader.TimeDateStamp;
            const std::size_t   size = nt.OptionalHeader.SizeOfImage;

            {
                std::lock_guard<std::mutex> lock(g_imageMutex);
                if (g_image && g_image->base == base && g_image->timestamp == stamp && g_image->imageSize == size)
                    return g_image;
            }

            auto fresh = std::make_shared<ModuleImage>();
            fresh->base = base;
            fresh->timestamp = stamp;
            fresh->imageSize = size;

            constexpr std::size_t kCopyCap = 512u * 1024u * 1024u;
            std::size_t copied = 0;

            const auto sectionBase = base + dos.e_lfanew + 24 + nt.FileHeader.SizeOfOptionalHeader;
            for (unsigned i = 0; i < nt.FileHeader.NumberOfSections; ++i) {
                IMAGE_SECTION_HEADER section{};
                if (!local_memory::Read(sectionBase + i * sizeof(section), &section, sizeof(section)))
                    break;
                if (!(section.Characteristics & IMAGE_SCN_MEM_EXECUTE))
                    continue;
                if (section.VirtualAddress >= nt.OptionalHeader.SizeOfImage)
                    continue;

                const std::size_t sectionSize = std::min<std::size_t>(
                    section.Misc.VirtualSize, nt.OptionalHeader.SizeOfImage - section.VirtualAddress);
                if (sectionSize == 0 || copied + sectionSize > kCopyCap)
                    continue;

                SectionCopy copy;
                copy.rva = section.VirtualAddress;
                copy.bytes.resize(sectionSize);
                if (!local_memory::Read(base + section.VirtualAddress, copy.bytes.data(), sectionSize)) {
                    copy.bytes.clear();
                    continue;
                }
                copied += sectionSize;
                fresh->sections.push_back(std::move(copy));
            }

            if (fresh->sections.empty())
                return nullptr;

            std::shared_ptr<const ModuleImage> out = fresh;
            {
                std::lock_guard<std::mutex> lock(g_imageMutex);
                g_image = out;
            }
            return out;
        }

    } // namespace detail

    // Unique matches only, restricted to committed PE executable sections.
    inline std::uint8_t* ScanPattern(const char* module, const char* pattern)
    {
        if (!module || !pattern)
            return nullptr;

        const auto base = reinterpret_cast<std::uintptr_t>(GetModuleHandleA(module));
        if (!base)
            return nullptr;

        IMAGE_DOS_HEADER dos{};
        IMAGE_NT_HEADERS64 nt{};
        if (!detail::ParseHeaders(base, dos, nt))
            return nullptr;

        std::vector<int> bytes;
        std::istringstream stream(pattern);
        std::string token;
        while (stream >> token)
            bytes.push_back(token.find('?') != std::string::npos ? -1 : std::stoi(token, nullptr, 16));
        if (bytes.empty())
            return nullptr;

        const auto image = detail::AcquireImage(base, dos, nt);
        if (!image)
            return nullptr;

        std::uint8_t* found = nullptr;
        for (const auto& section : image->sections) {
            if (section.bytes.size() < bytes.size())
                continue;
            const auto* data = section.bytes.data();
            const std::size_t last = section.bytes.size() - bytes.size();
            for (std::size_t at = 0; at <= last; ++at) {
                std::size_t j = 0;
                while (j < bytes.size() && (bytes[j] < 0 || data[at + j] == static_cast<std::uint8_t>(bytes[j])))
                    ++j;
                if (j != bytes.size())
                    continue;
                if (found)
                    return nullptr;
                found = reinterpret_cast<std::uint8_t*>(base + section.rva + at);
            }
        }
        return found;
    }

    inline std::uint8_t* FindPattern(const char* module, const char* pattern)
    {
        if (!module || !pattern) return nullptr;
        const auto base = reinterpret_cast<std::uintptr_t>(GetModuleHandleA(module));
        IMAGE_DOS_HEADER dos{}; IMAGE_NT_HEADERS64 nt{};
        if (!base || !local_memory::Read(base, &dos, sizeof(dos)) || dos.e_magic != IMAGE_DOS_SIGNATURE ||
            dos.e_lfanew <= 0 || dos.e_lfanew > 4096 || !local_memory::Read(base + dos.e_lfanew, &nt, sizeof(nt)) ||
            nt.Signature != IMAGE_NT_SIGNATURE) return nullptr;
        static pattern_cache::Cache* cache;
        if (!cache) cache = new pattern_cache::Cache();
        const auto value = cache->Resolve(base, nt.FileHeader.TimeDateStamp, nt.OptionalHeader.SizeOfImage, pattern, [&] {
            return reinterpret_cast<uintptr_t>(ScanPattern(module, pattern));
            });
        return reinterpret_cast<std::uint8_t*>(value);
    }
}

class CEconItemSystem {
public:
    void* GetEconItemSchema() { uintptr_t schema = 0; local_memory::Read(reinterpret_cast<uintptr_t>(this) + 8, &schema, 8); return reinterpret_cast<void*>(schema); }
};

class CSource2Client {
public:
    CEconItemSystem* GetEconItemSystem() {
        using Fn = CEconItemSystem * (__fastcall*)(void*);
        return reinterpret_cast<Fn>((*reinterpret_cast<void***>(this))[129])(this);
    }
};

namespace I { inline CSource2Client* Source2Client = nullptr; }
namespace Offsets { inline void MarkCovered(const char*) {} }
