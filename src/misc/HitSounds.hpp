#pragma once
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <mutex>
#include <random>
#include <string>
#include <utility>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#include <mmsystem.h>
#pragma comment(lib, "winmm.lib")
#endif

namespace hit_sounds {

    inline bool IsWaveFile(const std::string& name) {
        if (name.size() < 5 || name.size() > 255 ||
            name.find_first_of("/\\:") != std::string::npos ||
            name.find('\0') != std::string::npos) return false;
        const auto end = name.size();
        const auto lower = [](char c) {return c >= 'A' && c <= 'Z' ? char(c - 'A' + 'a') : c;};
        return name[end - 4] == '.' && lower(name[end - 3]) == 'w' &&
            lower(name[end - 2]) == 'a' && lower(name[end - 1]) == 'v';
    }

#ifdef _WIN32
    namespace detail {

        // Serialises the cached list against the render thread.
        inline std::mutex& Lock() { static std::mutex m; return m; }

        inline std::filesystem::path ModuleFolder() {
            HMODULE module = nullptr;
            if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                reinterpret_cast<LPCWSTR>(&ModuleFolder), &module) || !module)
                return {};
            wchar_t path[32768]{};
            const DWORD length = GetModuleFileNameW(module, path, 32768);
            if (!length || length >= 32768) return {};
            return std::filesystem::path(path).parent_path();
        }

        // Environment override, then the folder next to the DLL, then the old
        // hardcoded location. The first that exists wins.
        inline std::filesystem::path Folder() {
            wchar_t overridePath[32768]{};
            const DWORD length = GetEnvironmentVariableW(L"ARCTIC_HITSOUNDS", overridePath, 32768);
            if (length && length < 32768) return std::filesystem::path(overridePath);
            const auto beside = ModuleFolder();
            if (!beside.empty()) {
                std::error_code ec;
                const auto local = beside / L"hitsounds";
                if (std::filesystem::is_directory(local, ec) && !ec) return local;
            }
            return L"C:\\Arctic\\Hitsounds";
        }

        // PlaySound reports success for a file it cannot decode and then plays
        // nothing, so the header has to be checked first. PCM and WAVE_FORMAT_EXTENSIBLE
        // only; anything else is skipped rather than silently swallowed.
        inline bool IsPlayableWave(const std::filesystem::path& file) {
            HANDLE handle = CreateFileW(file.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
            if (handle == INVALID_HANDLE_VALUE) return false;
            std::uint8_t header[1024]{};
            DWORD read = 0;
            const bool ok = ReadFile(handle, header, sizeof(header), &read, nullptr) != 0;
            CloseHandle(handle);
            if (!ok || read < 44) return false;
            if (std::memcmp(header, "RIFF", 4) != 0 || std::memcmp(header + 8, "WAVE", 4) != 0) return false;
            for (DWORD at = 12; at + 8 <= read;) {
                const DWORD size = *reinterpret_cast<const std::uint32_t*>(header + at + 4);
                if (std::memcmp(header + at, "fmt ", 4) == 0) {
                    if (at + 10 > read) return false;
                    const auto format = *reinterpret_cast<const std::uint16_t*>(header + at + 8);
                    return format == 1 || format == 0xFFFE;
                }
                if (std::memcmp(header + at, "data", 4) == 0) return false;
                if (size == 0) return false;
                at += 8 + size + (size & 1u);
            }
            return false;
        }

        struct Entry {
            std::filesystem::path path;
            bool playable = false;
        };

        struct State {
            std::filesystem::path folder;
            std::vector<Entry> files;
            std::string status = "Hit sounds: not scanned";
            std::size_t last = static_cast<std::size_t>(-1);
        };

        inline State* g_hitSoundState = nullptr;
        inline State& Current() { if (!g_hitSoundState) g_hitSoundState = new State(); return *g_hitSoundState; }

    } // namespace detail
#endif

// Re-scan the folder. Cheap enough to call from a menu refresh, not per hit.
    inline void Refresh() {
#ifdef _WIN32
        std::lock_guard<std::mutex> guard(detail::Lock());
        auto& state = detail::Current();
        state.folder = detail::Folder();
        state.files.clear();
        state.last = static_cast<std::size_t>(-1);

        std::error_code ec;
        if (!std::filesystem::is_directory(state.folder, ec) || ec) {
            state.status = "Hit sounds: folder missing (" + state.folder.string() + ")";
            return;
        }

        std::size_t skipped = 0;
        for (auto it = std::filesystem::directory_iterator(state.folder, ec);
            !ec && it != std::filesystem::directory_iterator(); it.increment(ec)) {
            std::error_code typeError;
            if (!it->is_regular_file(typeError) || typeError) continue;
            const auto name = it->path().filename().string();
            if (!IsWaveFile(name)) continue;
            const bool playable = detail::IsPlayableWave(it->path());
            if (!playable) ++skipped;
            state.files.push_back({ it->path(), playable });
        }

        // Unplayable files stay in the list so the menu can show them greyed out.
        std::sort(state.files.begin(), state.files.end(), [](const detail::Entry& a, const detail::Entry& b) {
            return a.path.filename().string() < b.path.filename().string();
            });

        if (state.files.empty()) {
            state.status = "Hit sounds: no .wav files in " + state.folder.string();
        }
        else {
            state.status = "Hit sounds: " + std::to_string(state.files.size() - skipped) + " playable";
            if (skipped) state.status += ", " + std::to_string(skipped) + " not PCM";
        }
#endif
    }

    // Plays one random playable file. Returns false when nothing could be started,
    // which is the only way to notice a broken path or an empty folder.
    inline bool Play() {
#ifdef _WIN32
        std::lock_guard<std::mutex> guard(detail::Lock());
        auto& state = detail::Current();

        std::vector<std::size_t> playable;
        playable.reserve(state.files.size());
        for (std::size_t i = 0; i < state.files.size(); ++i)
            if (state.files[i].playable) playable.push_back(i);
        if (playable.empty()) {
            state.status = "Hit sounds: nothing playable in " + state.folder.string();
            return false;
        }

        // Constant-initialised pointer: the guard on a function-local mt19937 can
        // report constructed while its 624-word state is still zeroed, which yields
        // a fixed sequence. The heap indirection removes the initialiser dependency.
        static std::mt19937* rngPtr = nullptr;
        if (!rngPtr) rngPtr = new std::mt19937(std::random_device{}());
        std::mt19937& rng = *rngPtr;
        std::uniform_int_distribution<std::size_t> pick(0, playable.size() - 1);
        std::size_t chosen = playable[pick(rng)];
        // Avoid the same sample twice in a row when there is a choice.
        if (playable.size() > 1 && chosen == state.last) chosen = playable[(pick(rng) + 1) % playable.size()];
        state.last = chosen;

        // Async so a slow read never stalls the render thread. PlaySound is a single
        // channel, so a second hit restarts rather than layers.
        if (PlaySoundW(state.files[chosen].path.c_str(), nullptr,
            SND_FILENAME | SND_ASYNC | SND_NODEFAULT))
            return true;

        state.status = "Hit sounds: PlaySound failed, error " + std::to_string(GetLastError());
        return false;
#else
        return false;
#endif
    }

    // What the menu should show. Never empty after a Refresh.
    inline std::string Status() {
#ifdef _WIN32
        std::lock_guard<std::mutex> guard(detail::Lock());
        return detail::Current().status;
#else
        return "Hit sounds: unsupported platform";
#endif
    }

    // For the menu list; the playable flag is the second field.
    inline std::vector<std::pair<std::string, bool>> ListFiles() {
        std::vector<std::pair<std::string, bool>> files;
#ifdef _WIN32
        std::lock_guard<std::mutex> guard(detail::Lock());
        for (const auto& entry : detail::Current().files)
            files.emplace_back(entry.path.filename().string(), entry.playable);
#endif
        return files;
    }

    inline std::filesystem::path Folder() {
#ifdef _WIN32
        return detail::Folder();
#else
        return {};
#endif
    }

} // namespace hit_sounds
