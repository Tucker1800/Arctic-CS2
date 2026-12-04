extern "C" void ArcticRegisterHook(void* target, void* trampoline); // shim registry
extern "C" void ArcticRegisterHook(void* target, void* trampoline); // shim registry
#include "src/misc/NameChanger.hpp"
#include "src/memory/RuntimeOffsets.hpp"
#include "third_party/minhook/include/MinHook.h"
#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string>
#include <vector>
#include <windows.h>

namespace name_changer {
    namespace {
        using SetInfo = void(__fastcall*)(void*, void*);
        SetInfo original = nullptr;
        void* hookAddress = nullptr;
        bool installedFlag = false;

        std::mutex mutex, logMutex;
        std::string baseTag, realName;
        std::atomic<bool> animate{ false }, enabled{ false };
        std::atomic<unsigned long long> rewrites{ 0 }, triggers{ 0 }, flagReapplies{ 0 }, bails{ 0 };
        std::atomic<std::uint64_t> lastTrigger{ 0 }, lastLog{ 0 };
        std::atomic<CommandSink> commandSink{ nullptr };

        static char composed[128];

        // Failure ladder. Every Install step sets one of these so the log names
        // the stage instead of just reporting "nothing happened".
        enum : int {
            stageIdle, stageModule, stageSignature, stageCvar, stageName,
            stageFlags, stageHookCreate, stageHookEnable, stageReady
        };
        std::atomic<int> stage{ stageIdle };

        const char* StageName(int value) {
            switch (value) {
            case stageModule: return "no engine2";
            case stageSignature: return "signature miss";
            case stageCvar: return "cvar not found";
            case stageName: return "cvar name mismatch";
            case stageFlags: return "flags refused";
            case stageHookCreate: return "hook create failed";
            case stageHookEnable: return "hook enable failed";
            case stageReady: return "ready";
            default: return "idle";
            }
        }

        void LogLine(std::string text) {
            std::lock_guard<std::mutex> lock(logMutex);
            wchar_t temp[MAX_PATH]{};
            if (!GetTempPathW(MAX_PATH, temp)) return;
            const std::wstring path = std::wstring(temp) + L"name_changer.log";
            HANDLE file = CreateFileW(path.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ, nullptr,
                OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
            if (file == INVALID_HANDLE_VALUE) return;
            text += "\r\n";
            DWORD written = 0;
            WriteFile(file, text.data(), static_cast<DWORD>(text.size()), &written, nullptr);
            CloseHandle(file);
        }

        bool LogDue() {
            const auto now = GetTickCount64();
            if (now - lastLog.load() < 500) return false;
            lastLog = now;
            return true;
        }

        constexpr std::uintptr_t argCountOffset = 0x438;
        constexpr std::uintptr_t argKeyOffset = 0x448;
        constexpr std::uintptr_t argValueOffset = 0x450;
        constexpr std::uintptr_t conVarNameOffset = 0x10;
        constexpr std::uint32_t userInfoFlags = 1u << 9;
        constexpr std::uint32_t protectedFlag = 1u << 5;
        constexpr std::uint32_t cheatFlag = 1u << 14;
        constexpr std::uint32_t replacementFlags = 33408u;
        constexpr std::uint64_t triggerInterval = 400;
        constexpr std::uintptr_t dwExecuteClientCmdOffset = 0;
        constexpr std::uintptr_t dwClientCmdOffset = 0;

        std::uint32_t savedFlags = 0;
        std::uintptr_t flagsOffset = 0;
        void* nameCvar = nullptr;

        std::uintptr_t EngineGlobal(const char* name, std::uintptr_t fallback) {
            const auto offsets = runtime_offsets::Current();
            if (!offsets || !offsets->globals.contains(name)) return fallback;
            return offsets->Global(name);
        }

        std::uintptr_t FindSignature(std::uintptr_t module, const char* pattern) {
            if (!module) return 0;
            const auto dos = reinterpret_cast<IMAGE_DOS_HEADER*>(module);
            if (dos->e_magic != IMAGE_DOS_SIGNATURE) return 0;
            const auto nt = reinterpret_cast<IMAGE_NT_HEADERS64*>(module + dos->e_lfanew);
            if (nt->Signature != IMAGE_NT_SIGNATURE) return 0;

            std::vector<int> bytes;
            for (const char* p = pattern; *p;) {
                while (*p == ' ') ++p;
                if (!*p) break;
                if (*p == '?') { bytes.push_back(-1); ++p; if (*p == '?') ++p; }
                else {
                    char* end = nullptr;
                    const auto value = std::strtoul(p, &end, 16);
                    if (end == p) return 0;
                    bytes.push_back(static_cast<int>(value & 0xff));
                    p = end;
                }
            }
            if (bytes.empty()) return 0;

            const auto begin = module + nt->OptionalHeader.BaseOfCode;
            const auto size = nt->OptionalHeader.SizeOfImage - nt->OptionalHeader.BaseOfCode;
            for (std::size_t i = 0; i + bytes.size() <= size; ++i) {
                bool hit = true;
                for (std::size_t j = 0; j < bytes.size(); ++j) {
                    if (bytes[j] >= 0 && *reinterpret_cast<const unsigned char*>(begin + i + j) != bytes[j]) {
                        hit = false;
                        break;
                    }
                }
                if (hit) return begin + i;
            }
            return 0;
        }

        using CreateInterfaceFn = void* (__fastcall*)(const char*, int*);
        using FindFn = void* (__fastcall*)(void*, const char*);

        void* EngineCvarInterface() {
            static void* cached = nullptr;
            if (cached) return cached;
            const auto engine = GetModuleHandleW(L"engine2.dll");
            if (!engine) return nullptr;
            const auto create = reinterpret_cast<CreateInterfaceFn>(
                reinterpret_cast<void*>(GetProcAddress(engine, "CreateInterface")));
            if (!create) return nullptr;
            for (int version = 0; version < 10 && !cached; ++version) {
                char name[32];
                std::snprintf(name, sizeof(name), "VEngineCvar%03d", version);
                cached = create(name, nullptr);
                if (cached) LogLine("interface " + std::string(name));
            }
            return cached;
        }

        void* FindCvar(const char* name) {
            static FindFn find = nullptr;
            static bool resolved = false;
            const auto iface = EngineCvarInterface();
            if (!iface) return nullptr;
            if (!resolved) {
                resolved = true;
                auto** vtable = *reinterpret_cast<void***>(iface);
                if (!vtable) return nullptr;
                for (int slot = 3; slot <= 10 && !find; ++slot) {
                    void* result = nullptr;
                    const char* stored = nullptr;
                    __try {
                        result = reinterpret_cast<FindFn>(vtable[slot])(iface, "name");
                        stored = result ? *reinterpret_cast<const char**>(
                            reinterpret_cast<std::uintptr_t>(result) + conVarNameOffset) : nullptr;
                    }
                    __except (EXCEPTION_EXECUTE_HANDLER) { result = nullptr; stored = nullptr; }
                    LogLine("slot " + std::to_string(slot) + " -> " + (stored ? stored : "(null)"));
                    if (stored && std::strcmp(stored, "name") == 0)
                        find = reinterpret_cast<FindFn>(vtable[slot]);
                }
            }
            return find ? find(iface, name) : nullptr;
        }

        bool ResolveFlagsOffset() {
            if (!nameCvar) return false;
            const auto base = reinterpret_cast<std::uintptr_t>(nameCvar);
            std::uintptr_t best = 0;
            for (std::uintptr_t at = 0x20; at <= 0x80; at += 4) {
                const auto flags = *reinterpret_cast<std::uint32_t*>(base + at);
                if (!(flags & protectedFlag)) continue;
                LogLine("flags candidate +0x" + std::to_string(at) + " = " + std::to_string(flags));
                if (!best || (flags & cheatFlag)) best = at;
            }
            flagsOffset = best;
            return best != 0;
        }

        bool ApplyFlags() {
            if (!nameCvar || !flagsOffset) return false;
            const auto flags = reinterpret_cast<std::uint32_t*>(
                reinterpret_cast<std::uintptr_t>(nameCvar) + flagsOffset);
            *flags = (*flags & ~protectedFlag) | userInfoFlags;
            const bool ok = (*flags & userInfoFlags) && !(*flags & protectedFlag);
            LogLine("apply flags -> " + std::to_string(*flags) + (ok ? " ok" : " refused"));
            return ok;
        }

        bool FlagsApplied() {
            if (!nameCvar || !flagsOffset) return false;
            const auto flags = *reinterpret_cast<std::uint32_t*>(
                reinterpret_cast<std::uintptr_t>(nameCvar) + flagsOffset);
            return (flags & userInfoFlags) && !(flags & protectedFlag);
        }

        void ExecuteCommand(const char* command) {
            if (const auto sink = commandSink.load()) { sink(command); return; }
            const auto engine = reinterpret_cast<std::uintptr_t>(GetModuleHandleW(L"engine2.dll"));
            const auto executeOffset = EngineGlobal("dwExecuteClientCmd", dwExecuteClientCmdOffset);
            const auto clientOffset = EngineGlobal("dwClientCmd", dwClientCmdOffset);
            if (!engine || !executeOffset || !clientOffset) return;
            using ExecuteFn = void(__fastcall*)(void*, const char*, int, int);
            const auto execute = reinterpret_cast<ExecuteFn>(engine + executeOffset);
            const auto iface = *reinterpret_cast<std::uintptr_t*>(engine + clientOffset);
            if (execute && iface) execute(reinterpret_cast<void*>(iface), command, 0, 0);
        }

        std::string Compose() {
            std::lock_guard<std::mutex> lock(mutex);
            if (baseTag.empty()) return realName;
            if (!animate.load()) return "[" + baseTag + "] " + realName;

            std::vector<std::size_t> ends;
            ends.reserve(baseTag.size() + 2);
            ends.push_back(0);
            for (std::size_t i = 1; i < baseTag.size(); ++i)
                if ((static_cast<unsigned char>(baseTag[i]) & 0xc0) != 0x80)
                    ends.push_back(i);
            ends.push_back(baseTag.size());

            const std::size_t cycle = 2 * ends.size() - 2;
            const std::size_t step = static_cast<std::size_t>(GetTickCount64() / triggerInterval) % cycle;
            const std::size_t visible = step < ends.size() ? step : cycle - step;
            if (visible == 0) return realName;
            return "[" + baseTag.substr(0, ends[visible]) + "] " + realName;
        }

        void __fastcall OnSetInfo(void* rcx, void* a2) {
            if (!original) return;
            if (!rcx || !a2 || !enabled.load() || !nameCvar) { original(rcx, a2); return; }
            const auto base = reinterpret_cast<std::uintptr_t>(a2);
            const auto count = *reinterpret_cast<int*>(base + argCountOffset);
            if (count != 3) {
                ++bails;
                if (LogDue()) LogLine("bail count " + std::to_string(count));
                original(rcx, a2);
                return;
            }
            const auto key = *reinterpret_cast<const char**>(base + argKeyOffset);
            auto value = *reinterpret_cast<char**>(base + argValueOffset);
            if (!key || !value || std::strcmp(key, "name") != 0) {
                ++bails;
                if (LogDue()) LogLine("bail key " + std::string(key ? key : "(null)"));
                original(rcx, a2);
                return;
            }
            std::string text = Compose();
            if (text.empty()) { original(rcx, a2); return; }
            if (text.size() >= sizeof(composed)) text.resize(sizeof(composed) - 1);
            std::memcpy(composed, text.c_str(), text.size() + 1);
            *reinterpret_cast<char**>(base + argValueOffset) = composed;
            ++rewrites;
            if (LogDue()) LogLine("rewrite " + text + " (n " + std::to_string(rewrites.load()) + ")");
            original(rcx, a2);
        }
    }

    std::string Preview() { return Compose(); }

    void Set(std::string name, std::string tag, bool animateTag) {
        std::lock_guard<std::mutex> lock(mutex);
        realName = std::move(name);
        baseTag = std::move(tag);
        animate = animateTag;
    }

    void SetCommandSink(CommandSink sink) { commandSink = sink; }

    bool installed() { return installedFlag; }

    std::string Status() {
        return std::string(StageName(stage.load()))
            + " | sink " + (commandSink.load() ? "set" : "missing")
            + " | triggers " + std::to_string(triggers.load())
            + " | rewrites " + std::to_string(rewrites.load())
            + " | bails " + std::to_string(bails.load())
            + " | flagfix " + std::to_string(flagReapplies.load())
            + " | flags@0x" + std::to_string(flagsOffset);
    }

    bool Install() {
        if (installedFlag) return true;
        stage = stageModule;
        const auto engine = reinterpret_cast<std::uintptr_t>(GetModuleHandleW(L"engine2.dll"));
        LogLine("install: engine2 " + std::to_string(engine));
        if (!engine) return false;

        stage = stageSignature;
        const auto target = FindSignature(engine, "40 55 41 57 48 8D 6C 24 ? 48 81 EC ? ? ? ? 45 33 FF");
        LogLine("install: signature " + std::to_string(target - engine));
        if (!target) return false;

        stage = stageCvar;
        nameCvar = FindCvar("name");
        LogLine("install: cvar " + std::to_string(reinterpret_cast<std::uintptr_t>(nameCvar)));
        if (!nameCvar) return false;

        stage = stageName;
        const auto storedName = *reinterpret_cast<const char**>(
            reinterpret_cast<std::uintptr_t>(nameCvar) + conVarNameOffset);
        if (!storedName || std::strcmp(storedName, "name") != 0) {
            LogLine("install: name field " + std::string(storedName ? storedName : "(null)"));
            nameCvar = nullptr;
            return false;
        }

        stage = stageFlags;
        if (!ResolveFlagsOffset()) { nameCvar = nullptr; return false; }
        savedFlags = *reinterpret_cast<std::uint32_t*>(
            reinterpret_cast<std::uintptr_t>(nameCvar) + flagsOffset);
        LogLine("install: saved flags " + std::to_string(savedFlags));
        if (!ApplyFlags()) { nameCvar = nullptr; flagsOffset = 0; return false; }

        stage = stageHookCreate;
        hookAddress = reinterpret_cast<void*>(target);
        const MH_STATUS ncSt = MH_CreateHook(hookAddress, reinterpret_cast<void*>(OnSetInfo),
            reinterpret_cast<void**>(&original));
        ArcticRegisterHook(hookAddress, reinterpret_cast<void*>(original));
        if (ncSt != MH_OK) {
            LogLine("install: create failed");
            hookAddress = nullptr;
            nameCvar = nullptr;
            flagsOffset = 0;
            return false;
        }
        stage = stageHookEnable;
        if (MH_EnableHook(hookAddress) != MH_OK) {
            LogLine("install: enable failed");
            MH_RemoveHook(hookAddress);
            hookAddress = nullptr;
            original = nullptr;
            nameCvar = nullptr;
            flagsOffset = 0;
            return false;
        }
        stage = stageReady;
        LogLine("install: ready");
        enabled = true;
        installedFlag = true;
        return true;
    }

    void Uninstall() {
        enabled = false;
        if (hookAddress) {
            MH_DisableHook(hookAddress);
            MH_RemoveHook(hookAddress);
            hookAddress = nullptr;
        }
        original = nullptr;
        installedFlag = false;
        if (nameCvar && flagsOffset) {
            const auto flags = reinterpret_cast<std::uint32_t*>(
                reinterpret_cast<std::uintptr_t>(nameCvar) + flagsOffset);
            *flags = (*flags & ~(protectedFlag | replacementFlags | userInfoFlags)) | savedFlags;
        }
        LogLine("uninstall");
        nameCvar = nullptr;
        flagsOffset = 0;
        savedFlags = 0;
        stage = stageIdle;
    }

    void Tick() {
        if (!enabled.load()) return;
        if (!FlagsApplied() && ApplyFlags()) ++flagReapplies;
        const auto now = GetTickCount64();
        if (now - lastTrigger.load() < triggerInterval) return;
        lastTrigger = now;
        ExecuteCommand("setinfo name x");
        ++triggers;
        if (LogDue()) LogLine("tick: " + Status());
    }
}