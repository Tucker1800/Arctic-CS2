#pragma once
#include <windows.h>
#include <algorithm>
#include <cstdint>
#include <deque>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <mmsystem.h>
#include <string>
#include <utility>
#include <vector>
#include "src/memory/LocalMemory.hpp"
#include "src/misc/MiscOffsets.hpp"
#include "src/misc/HitSounds.hpp"
#include "src/visuals/esp/SoundEsp.hpp"
#include "src/memory/RuntimeOffsets.hpp"
#include "src/menu/Base_Menu.h"
#include "src/menu/Menu_State.hpp"
#include "imgui.h"
#include "src/misc/VelocityHud.hpp"
#include "src/menu/MenuTheme.hpp"

namespace misc_runtime {
    inline constexpr ULONGLONG EventLifetimeMs = 4000;
    struct Event { std::string text; ULONGLONG expires; bool hit; };
    inline std::deque<Event> events;
    inline uintptr_t trackedPawn = 0, trackedServices = 0;
    inline unsigned long long previousHitEvents = 0;
    inline bool trackingHitEvents = false;
    enum class HitSource { None, Event, Counter };
    inline HitSource previousHitSource = HitSource::None;
    inline ULONGLONG lastHitAt = 0;
    inline int previousHits = -1, previousHealth = -1;
    inline ULONGLONG idleSince = 0;
    inline LONG direction = 1;
    inline std::shared_ptr<const runtime_offsets::Snapshot> trackedOffsets;

    inline std::vector<char> hitSoundBuffer;
    // Two lines for the menu: where hits are coming from, and what the last play
    // attempt did. Without them a dead offset and a working one look identical.
    inline std::string hitSourceStatus = "Hit sound: idle";
    inline std::string hitPlayStatus;
    inline int hitPlays = 0;

    inline void EnsureHitSoundFolder() {
        static bool ensured = false;
        if (ensured) return;
        ensured = true;
        std::error_code ignored;
        std::filesystem::create_directories(hit_sounds::Folder(), ignored);
    }

    inline void StopHitSound() {
        if (!hitSoundBuffer.empty()) PlaySoundW(nullptr, nullptr, 0);
    }

    inline bool ScaleHitSound(std::vector<char>& bytes, float gain) {
        if (bytes.size() < 44 || std::memcmp(bytes.data(), "RIFF", 4) || std::memcmp(bytes.data() + 8, "WAVE", 4))return false;
        const auto read = [&](size_t at, size_t count) {
            std::uint32_t value = 0;
            for (size_t i = 0;i < count;++i)value |= std::uint32_t(static_cast<unsigned char>(bytes[at + i])) << (8 * i);
            return value;
            };
        const size_t end = 8ull + read(4, 4);
        if (end > bytes.size() || end < 44)return false;
        unsigned bits = 0, block = 0;
        size_t samples = 0, sampleBytes = 0;
        for (size_t at = 12;at + 8 <= end;) {
            const size_t count = read(at + 4, 4), start = at + 8;
            if (count > end - start)return false;
            if (!std::memcmp(bytes.data() + at, "fmt ", 4)) {
                if (count < 16 || read(start, 2) != 1)return false;
                bits = read(start + 14, 2);
                const auto channels = read(start + 2, 2), rate = read(start + 4, 4);
                block = read(start + 12, 2);
                if ((bits != 8 && bits != 16) || !channels || channels > 2 || rate < 8000 || rate > 192000 ||
                    block != channels * bits / 8 || read(start + 8, 4) != rate * block)return false;
            }
            else if (!std::memcmp(bytes.data() + at, "data", 4) && !samples) {
                samples = start;sampleBytes = count;
            }
            at = start + count + (count & 1u);
        }
        if (!bits || !samples || !sampleBytes || sampleBytes % block)return false;
        const auto write = [&](size_t at, std::uint16_t value) {
            bytes[at] = static_cast<char>(value & 255);
            bytes[at + 1] = static_cast<char>(value >> 8);
            };
        for (size_t at = samples;at < samples + sampleBytes;at += bits / 8) {
            if (bits == 8) {
                const int centered = static_cast<unsigned char>(bytes[at]) - 128;
                bytes[at] = static_cast<char>(128 + std::lround(centered * gain));
            }
            else {
                const auto raw = read(at, 2);
                const int sample = raw >= 32768 ? int(raw) - 65536 : int(raw);
                write(at, static_cast<std::uint16_t>(std::lround(sample * gain)));
            }
        }
        return true;
    }

    inline std::vector<char> DefaultHitSound(float gain) {
        constexpr int rate = 24000, samples = 1680;
        std::vector<char> wav(44 + samples * 2);
        std::memcpy(wav.data(), "RIFF", 4);std::memcpy(wav.data() + 8, "WAVEfmt ", 8);
        std::memcpy(wav.data() + 36, "data", 4);
        const auto write = [&](size_t at, unsigned value, size_t count) {
            for (size_t i = 0;i < count;++i)wav[at + i] = static_cast<char>((value >> (8 * i)) & 255);
            };
        write(4, 36 + samples * 2, 4);write(16, 16, 4);write(20, 1, 2);write(22, 1, 2);
        write(24, rate, 4);write(28, rate * 2, 4);write(32, 2, 2);write(34, 16, 2);write(40, samples * 2, 4);
        for (int i = 0;i < samples;++i) {
            const float fade = 1.f - float(i) / samples;
            const auto sample = std::lround(std::sin(i * (6.2831853f * 900.f / rate)) * fade * fade * 10000.f * gain);
            write(44 + 2 * i, static_cast<std::uint16_t>(sample), 2);
        }
        return wav;
    }

    inline void PlayHitSound(const std::string& selected, float volume) {
        if (!std::isfinite(volume))return;
        // A slider left at 0 would otherwise scale every sample to zero and produce
        // perfect silence with no error anywhere in the chain.
        float gain = std::clamp(volume, 0.f, 100.f) * .01f;
        if (gain <= 0.f) gain = 1.f;

        EnsureHitSoundFolder();
        std::filesystem::path path;
        if (!selected.empty()) {
            const auto given = std::filesystem::u8path(selected);
            // Accept a bare file name or a full path straight from the menu.
            path = given.has_parent_path() ? given : hit_sounds::Folder() / given;
            if (!hit_sounds::IsWaveFile(path.filename().string())) path.clear();
        }

        static std::string cachedName;
        static float cachedVolume = -1.f;
        static std::filesystem::file_time_type cachedStamp{};
        std::error_code ec;
        const auto stamp = path.empty() ? std::filesystem::file_time_type{} : std::filesystem::last_write_time(path, ec);
        if (hitSoundBuffer.empty() || cachedName != selected || cachedVolume != gain || cachedStamp != stamp) {
            std::vector<char> next;
            if (!path.empty() && !ec) {
                const auto size = std::filesystem::file_size(path, ec);
                if (!ec && size >= 44 && size <= 4 * 1024 * 1024) {
                    next.resize(static_cast<size_t>(size));
                    std::ifstream input(path, std::ios::binary);
                    if (!input.read(next.data(), static_cast<std::streamsize>(next.size())) || !ScaleHitSound(next, gain))
                        next.clear();
                }
            }
            const bool fallback = next.empty();
            if (fallback) next = DefaultHitSound(gain);
            // The buffer must not move while it is being played from memory.
            StopHitSound();
            hitSoundBuffer = std::move(next);
            cachedName = selected;cachedVolume = gain;cachedStamp = stamp;
            hitPlayStatus = fallback
                ? (path.empty() ? "Hit sound: fallback beep (no file selected)"
                    : "Hit sound: fallback beep (" + path.filename().string() + " unusable)")
                : "Hit sound: " + path.filename().string();
        }
        if (PlaySoundW(reinterpret_cast<LPCWSTR>(hitSoundBuffer.data()), nullptr,
            SND_MEMORY | SND_ASYNC | SND_NODEFAULT))
            ++hitPlays;
        else
            hitPlayStatus = "Hit sound: PlaySound failed, error " + std::to_string(GetLastError());
    }

    inline velocity_hud::History velocityHistory;

    inline void Reset() {
        velocityHistory.Clear();
        trackedPawn = trackedServices = 0;
        previousHits = previousHealth = -1;
        trackingHitEvents = false;
        // The event counter is not reset here, so a map change that zeroes it would
        // otherwise swallow every hit until it climbed back past the old value.
        previousHitEvents = 0;
        previousHitSource = HitSource::None;
        lastHitAt = 0;
        idleSince = 0;
        events.clear();
        trackedOffsets.reset();
    }
    inline void AddEvent(std::string text, ULONGLONG now, bool hit) {
        if (events.size() >= 6) events.pop_front();
        events.push_back({ std::move(text), now + EventLifetimeMs, hit });
    }
    inline void Update(HWND gameWindow, bool menuVisible) {
        const auto settings = base_ui::GetLiveMiscSettings();
        const ULONGLONG now = GetTickCount64();
        const auto drawVelocity = [&](bool editable) {
            if (velocityHistory.Draw(settings.speedCounter, settings.speedGraph,
                ImGui::GetColorU32(arctic_theme::Accent()),
                ImGui::GetColorU32(arctic_theme::Translucent(arctic_theme::Panel(), .92f)),
                ImGui::GetColorU32(arctic_theme::Border()), ImGui::GetColorU32(arctic_theme::Text()),
                arctic_menu::miscSpeedHudX, arctic_menu::miscSpeedHudY, editable))
                arctic_menu::profileSaved = false;
        };
        if (menuVisible) {
            // Keep the most recent samples visible for drag-to-position while editing.
            // A blank preview is shown if speed history was just enabled.
            if (settings.speedCounter || settings.speedGraph)
                drawVelocity(gameWindow && GetForegroundWindow() == gameWindow);
            return;
        }
        if ((!settings.preventAfk && !settings.hitSound && !settings.logHits && !settings.logDamage && !settings.crosshair && !settings.speedCounter && !settings.speedGraph) ||
            !gameWindow || GetForegroundWindow() != gameWindow) {
            Reset();
            return;
        }
        const auto client = reinterpret_cast<uintptr_t>(GetModuleHandleW(L"client.dll"));
        const auto engine = reinterpret_cast<uintptr_t>(GetModuleHandleW(L"engine2.dll"));
        auto resolved = runtime_offsets::Current();
        if (resolved && (resolved->client != client || resolved->engine != engine ||
            resolved->schema != reinterpret_cast<uintptr_t>(GetModuleHandleW(L"schemasystem.dll")))) resolved.reset();
        if (resolved != trackedOffsets) { Reset(); trackedOffsets = resolved; }
        const auto buildOffset = resolved ? resolved->Global("dwBuildNumber") : build_compatibility::buildNumberOffset;
        const auto pawnOffset = resolved ? resolved->Global("dwLocalPlayerPawn") : build_compatibility::localPawnOffset;
        const auto healthOffset = resolved ? resolved->OptionalField("C_BaseEntity::m_iHealth") : misc_offsets::health;
        const auto bulletOffset = resolved ? resolved->OptionalField("C_CSPlayerPawn::m_pBulletServices") : misc_offsets::bulletServices;
        const auto hitOffset = resolved ? resolved->OptionalField("CCSPlayer_BulletServices::m_totalHitsOnServer") : misc_offsets::totalHitsOnServer;
        int build = 0, health = 0;
        uintptr_t pawn = 0;
        if (!client || !engine || !buildOffset || !pawnOffset || !healthOffset ||
            !local_memory::Read(engine + buildOffset, &build, sizeof(build)) || build != (resolved ? resolved->build : build_compatibility::fixedLayoutBuild) ||
            !local_memory::Read(client + pawnOffset, &pawn, sizeof(pawn)) || !pawn ||
            !local_memory::Read(pawn + healthOffset, &health, sizeof(health)) || health < 0 || health > 100) {
            Reset();
            return;
        }
        if (pawn != trackedPawn) {
            Reset();
            trackedPawn = pawn;
            trackedOffsets = resolved;
        }
        if ((settings.speedCounter || settings.speedGraph) && health > 0 && resolved) {
            const auto velocityOffset = resolved->OptionalField("C_BaseEntity::m_vecAbsVelocity");
            struct Velocity { float x, y, z; } velocity{};
            if (velocityOffset && local_memory::Read(pawn + velocityOffset, &velocity, sizeof(velocity)) &&
                velocityHistory.Add(ImGui::GetTime(), velocity.x, velocity.y)) {
                drawVelocity(false);
            } else velocityHistory.Clear();
        } else velocityHistory.Clear();
        // Adapted from NOSENSE's enhancements.cpp (Licenses/NOSENSE-MIT.txt).
        if (settings.crosshair && health > 0 && resolved) {
            const auto scopedOffset = resolved->OptionalField("C_CSPlayerPawn::m_bIsScoped");
            bool scoped = false;
            if (scopedOffset && local_memory::Read(pawn + scopedOffset, &scoped, sizeof(scoped)) && !scoped) {
                const auto display = ImGui::GetIO().DisplaySize;
                const ImVec2 center(display.x * .5f, display.y * .5f);
                auto* draw = ImGui::GetForegroundDrawList();
                constexpr ImU32 colour = IM_COL32_WHITE;
                const float crossSize = std::clamp(settings.crosshairSize, 2.f, 16.f);
                const float crossWidth = std::clamp(settings.crosshairThickness, .5f, 4.f);
                switch (settings.crosshair) {
                case 1: draw->AddCircleFilled(center, crossSize * .6f, colour, 24); break;
                case 2:
                    draw->AddLine({center.x - crossSize,center.y}, {center.x + crossSize,center.y}, colour, crossWidth);
                    draw->AddLine({center.x,center.y - crossSize}, {center.x,center.y + crossSize}, colour, crossWidth);
                    break;
                case 3: draw->AddCircle(center, crossSize, colour, 48, crossWidth); break;
                }
            }
        }
        // Baseline on enable/respawn; never report old counter values as new hits.
        if (previousHealth > 0 && health < previousHealth && settings.logDamage)
            AddEvent("Lost " + std::to_string(previousHealth - health) + " health", now, false);
        const bool respawned = previousHealth == 0 && health > 0;
        previousHealth = health;
        if (respawned) { previousHits = -1; trackedServices = 0; }
        if (settings.hitSound || settings.logHits) {
            const auto currentEvents = sound_esp::HitCount();
            const bool eventsReady = sound_esp::HitEventsReady();
            if (currentEvents < previousHitEvents) previousHitEvents = currentEvents;
            const auto eventHits = eventsReady && trackingHitEvents && currentEvents > previousHitEvents
                ? currentEvents - previousHitEvents : 0;
            previousHitEvents = currentEvents;
            trackingHitEvents = eventsReady;

            unsigned counterHits = 0;
            uintptr_t services = 0;
            int hits = -1;
            if (bulletOffset && hitOffset &&
                local_memory::Read(pawn + bulletOffset, &services, sizeof(services)) && services &&
                local_memory::Read(services + hitOffset, &hits, sizeof(hits)) && hits >= 0) {
                if (trackedServices == services && previousHits >= 0 && hits > previousHits && health > 0)
                    counterHits = static_cast<unsigned>(hits - previousHits);
                trackedServices = services;
                previousHits = hits;
            }
            else {
                trackedServices = 0;
                previousHits = -1;
            }

            // Which source is alive, and whether the offsets even resolved, is the
            // difference between "broken" and "no hits yet".
            hitSourceStatus = "Hit: " + std::string(eventsReady ? "events ok" : "events off") +
                ", counter " + (hits >= 0 ? std::to_string(hits) : std::string("n/a")) +
                (bulletOffset && hitOffset ? "" : ", offsets missing") +
                ", plays " + std::to_string(hitPlays);

            // A registered listener can be silent. Always sample the counter too,
            // and coalesce reports from both sources for the same impact.
            const auto newHits = std::max(eventHits, static_cast<unsigned long long>(counterHits));
            if (newHits) {
                const auto source = eventHits ? HitSource::Event : HitSource::Counter;
                constexpr ULONGLONG duplicateWindowMs = 50;
                const bool duplicate = previousHitSource != HitSource::None && previousHitSource != source &&
                    now - lastHitAt <= duplicateWindowMs;
                if (!duplicate) {
                    if (settings.hitSound) PlayHitSound(settings.hitSoundFile, settings.hitSoundVolume);
                    if (settings.logHits) AddEvent("Hits +" + std::to_string(newHits), now, true);
                    previousHitSource = eventHits && counterHits ? HitSource::None : source;
                    lastHitAt = now;
                }
                else {
                    previousHitSource = HitSource::None;
                }
            }
        }
        else {
            trackingHitEvents = false;
            trackedServices = 0;
            previousHits = -1;
            previousHitSource = HitSource::None;
            hitSourceStatus = "Hit: disabled";
        }
        for (auto it = events.begin(); it != events.end();) {
            if (it->expires <= now || (it->hit ? !settings.logHits : !settings.logDamage)) it = events.erase(it);
            else ++it;
        }
        if (!events.empty()) {
            const auto* viewport = ImGui::GetMainViewport();
            auto* draw = ImGui::GetForegroundDrawList();
            const float inset = base_ui::WatermarkInset;
            const float height = ImGui::GetTextLineHeight() + 22.f;
            const float gap = 6.f;
            const float maxWidth = viewport->Size.x - 2.f * inset;
            float y = viewport->Pos.y + inset;
            if (arctic_menu::miscShowWatermark) y += height + gap;
            for (auto it = events.rbegin(); it != events.rend(); ++it) {
                if (maxWidth <= 38.f || y + height > viewport->Pos.y + viewport->Size.y - inset) break;
                const float ageMs = static_cast<float>(now - (it->expires - EventLifetimeMs));
                const float entering = 1.f - std::clamp(ageMs / 160.f, 0.f, 1.f);
                const ImVec2 at(viewport->Pos.x + inset - 8.f * entering * entering, y);
                const float width = std::min(maxWidth, ImGui::CalcTextSize(it->text.c_str()).x + 38.f);
                base_ui::DrawWatermarkPanel(draw, at, width, height);
                draw->PushClipRect(at, {at.x + width - 10.f, at.y + height}, true);
                draw->AddText({at.x + 23.f, at.y + 11.f}, ImGui::GetColorU32(arctic_theme::Text()), it->text.c_str());
                draw->PopClipRect();
                y += height + gap;
            }
        }
        if (!settings.preventAfk || health <= 0) { idleSince = now; return; }
        LASTINPUTINFO last{ sizeof(LASTINPUTINFO) };
        if (!GetLastInputInfo(&last)) { idleSince = now; return; }
        constexpr DWORD intervalMs = 30000;
        if (!idleSince) idleSince = now;
        // DWORD subtraction handles the last-input clock wrapping every 49 days.
        if (now - idleSince < intervalMs ||
            static_cast<DWORD>(now) - last.dwTime < intervalMs) return;
        INPUT input{};
        input.type = INPUT_MOUSE;
        input.mi.dx = direction;
        input.mi.dwFlags = MOUSEEVENTF_MOVE | MOUSEEVENTF_MOVE_NOCOALESCE;
        if (SendInput(1, &input, sizeof(input)) == 1) direction = -direction;
        idleSince = now;
    }
}