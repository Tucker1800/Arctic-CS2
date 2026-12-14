#include "SoulEffect.hpp"
#include "src/memory/LocalMemory.hpp"
#include "src/memory/RuntimeOffsets.hpp"
#include <cstdint>
#include <cstdio>
#include <string>
#include <windows.h>

namespace arctic::souls {
namespace {

uintptr_t SafeGlobalOffset(const runtime_offsets::Snapshot& snap, const char* name) {
    const auto it = snap.globals.find(name);
    return it == snap.globals.end() ? 0 : it->second;
}

uintptr_t GlobalDeref(const char* name) {
    const auto snap = runtime_offsets::Current();
    if (!snap || !snap->client)
        return 0;
    const uintptr_t off = SafeGlobalOffset(*snap, name);
    if (!off)
        return 0;
    void* value = nullptr;
    if (snap->particles && local_memory::Read(snap->particles + off, &value, sizeof(value)) && value)
        return reinterpret_cast<uintptr_t>(value);
    if (!local_memory::Read(snap->client + off, &value, sizeof(value)) || !value)
        return 0;
    return reinterpret_cast<uintptr_t>(value);
}

// ARCTIC-SOUL-VT: indices are build-dependent. Confirm with DumpParticleVtable().
enum : int { kCreateEffect = 12, kSetControlPoint = 14, kSetEntityBinding = 15 };

template <class T> T Vt(void* instance, int index) {
    if (!instance || index < 0 || index > 200)
        return nullptr;
    void** vtable = nullptr;
    if (!local_memory::Read(reinterpret_cast<uintptr_t>(instance), &vtable, sizeof(vtable)) || !vtable)
        return nullptr;
    void* fn = nullptr;
    if (!local_memory::Read(reinterpret_cast<uintptr_t>(vtable) + index * sizeof(void*), &fn, sizeof(fn)) || !fn)
        return nullptr;
    return reinterpret_cast<T>(fn);
}

bool Contains(const std::string& haystack, const char* needle) {
    return haystack.find(needle) != std::string::npos;
}

} // namespace

uintptr_t CallNoThrow(uintptr_t fn) {
    using Fn = uintptr_t(__fastcall*)();
    __try { return reinterpret_cast<Fn>(fn)(); } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
}
uintptr_t ParticleManagerCall() {
    const auto snap = runtime_offsets::Current();
    if (!snap || !snap->particles) return 0;
    const auto it = snap->globals.find("dwParticleSystemMgr");
    if (it == snap->globals.end() || !it->second) return 0;
    return CallNoThrow(snap->particles + it->second);
}
void InstallParticleApi() {
    uintptr_t mgr = ParticleManagerCall();
    if (!mgr)
        mgr = GlobalDeref("dwParticleManager");
    if (!mgr)
        mgr = GlobalDeref("particle_manager");

    ParticleApi api{};
        {
            static bool d2 = false;
            if (!d2) {
                d2 = true;
                const auto sn = runtime_offsets::Current();
                uintptr_t off = 0;
                if (sn) { const auto it = sn->globals.find("dwParticleSystemMgr"); if (it != sn->globals.end()) off = it->second; }
                wchar_t path[MAX_PATH]{}; GetTempPathW(MAX_PATH, path); wcscat_s(path, L"arctic_vt2.log");
                FILE* f = nullptr;
                if (_wfopen_s(&f, path, L"w") == 0 && f) {
                    std::fprintf(f, "mgr=0x%llx particles=0x%llx client=0x%llx off=0x%llx\n",
                        (unsigned long long)mgr, (unsigned long long)(sn ? sn->particles : 0), (unsigned long long)(sn ? sn->client : 0), (unsigned long long)off);
                    for (int base2 = 0; base2 < 2; ++base2) {
                        const uintptr_t start = base2 ? 0x3A8260 : 0x5FD880;
                        std::fprintf(f, "bytes@%x:\n", static_cast<unsigned>(start));
                        for (int r = 0; r < 5; ++r) {
                            unsigned char bb[16]{};
                            if (!sn || !sn->particles || !local_memory::Read(sn->particles + start + r * 16, bb, 16)) break;
                            std::fprintf(f, "%04x:", static_cast<unsigned>(start + r * 16));
                            for (int k = 0; k < 16; ++k) std::fprintf(f, " %02x", bb[k]);
                            std::fprintf(f, "\n");
                        }
                    }
                    std::fclose(f);
                }
            }
        }
        static bool dumped = false;
        if (!dumped && mgr) {
            dumped = true;
            void** vt = nullptr;
            if (local_memory::Read(mgr, &vt, sizeof(vt)) && vt) {
                wchar_t path[MAX_PATH]{};
                GetTempPathW(MAX_PATH, path);
                wcscat_s(path, L"arctic_vt.log");
                FILE* f = nullptr;
                if (_wfopen_s(&f, path, L"w") == 0 && f) {
                    for (int i = 0; i < 48; ++i) {
                        void* fn = nullptr;
                        if (!local_memory::Read(reinterpret_cast<uintptr_t>(vt) + i * 8, &fn, sizeof(fn)) || !fn) { std::fprintf(f, "%d: -\n", i); continue; }
                        MEMORY_BASIC_INFORMATION mbi{};
                        std::wstring mod; const wchar_t* modName = L"?"; uintptr_t rva = 0;
                        if (VirtualQuery(fn, &mbi, sizeof(mbi)) && mbi.AllocationBase) {
                            wchar_t buf[MAX_PATH]{};
                            if (GetModuleFileNameW(reinterpret_cast<HMODULE>(mbi.AllocationBase), buf, MAX_PATH)) {
                                const wchar_t* slash = wcsrchr(buf, L'\\');
                                mod.assign(slash ? slash + 1 : buf);
                                modName = mod.c_str();
                                rva = reinterpret_cast<uintptr_t>(fn) - reinterpret_cast<uintptr_t>(mbi.AllocationBase);
                            }
                        }
                        std::fprintf(f, "%d: %ls+0x%llx\n", i, modName, static_cast<unsigned long long>(rva));
                    }
                    std::fclose(f);
                }
            }
        }
    if (mgr) {
        api.createEffect = Vt<decltype(api.createEffect)>(reinterpret_cast<void*>(mgr), kCreateEffect);
        api.setControlPoint = Vt<decltype(api.setControlPoint)>(reinterpret_cast<void*>(mgr), kSetControlPoint);
        api.setEntityBinding = Vt<decltype(api.setEntityBinding)>(reinterpret_cast<void*>(mgr), kSetEntityBinding);
    }
    SetParticleApi(api);

    char line[192];
    std::snprintf(line, sizeof(line), "souls: mgr=%p create=%p cp=%p bind=%p\n", reinterpret_cast<void*>(mgr),
                  reinterpret_cast<void*>(api.createEffect), reinterpret_cast<void*>(api.setControlPoint),
                  reinterpret_cast<void*>(api.setEntityBinding));
    OutputDebugStringA(line);
}

#include <cstring>

namespace {
bool SafeRead(uintptr_t address, void* out, size_t bytes) {
    if (!address)
        return false;
    __try {
        std::memcpy(out, reinterpret_cast<const void*>(address), bytes);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
} // namespace

void ScanParticleManager() {
    const uintptr_t client = reinterpret_cast<uintptr_t>(GetModuleHandleW(L"client.dll"));
    const uintptr_t particles = reinterpret_cast<uintptr_t>(GetModuleHandleW(L"particles.dll"));
    char line[256];
    std::snprintf(line, sizeof(line), "scan: client=%p particles=%p\n", reinterpret_cast<void*>(client),
                  reinterpret_cast<void*>(particles));
    OutputDebugStringA(line);
    if (!client || !particles)
        return;

    auto dos = reinterpret_cast<IMAGE_DOS_HEADER*>(client);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE)
        return;
    auto nt = reinterpret_cast<IMAGE_NT_HEADERS64*>(client + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE)
        return;

    auto pDos = reinterpret_cast<IMAGE_DOS_HEADER*>(particles);
    if (pDos->e_magic != IMAGE_DOS_SIGNATURE)
        return;
    auto pNt = reinterpret_cast<IMAGE_NT_HEADERS64*>(particles + pDos->e_lfanew);
    const uintptr_t pEnd = particles + pNt->OptionalHeader.SizeOfImage;

    auto section = IMAGE_FIRST_SECTION(nt);
    for (int s = 0; s < nt->FileHeader.NumberOfSections; ++s, ++section) {
        const DWORD ch = section->Characteristics;
        if (!(ch & IMAGE_SCN_MEM_WRITE) || (ch & IMAGE_SCN_MEM_EXECUTE))
            continue;
        const uintptr_t begin = client + section->VirtualAddress;
        const uintptr_t end = begin + section->Misc.VirtualSize;
        for (uintptr_t at = begin; at + sizeof(uintptr_t) <= end; at += sizeof(uintptr_t)) {
            uintptr_t value = 0;
            if (!SafeRead(at, &value, sizeof(value)))
                continue;
            if (value < particles || value >= pEnd)
                continue;
            uintptr_t vt = 0;
            if (!SafeRead(value, &vt, sizeof(vt)))
                continue;
            if (vt < particles || vt >= pEnd)
                continue;
            int inside = 0;
            for (int i = 0; i < 24; ++i) {
                uintptr_t fn = 0;
                if (!SafeRead(vt + i * sizeof(uintptr_t), &fn, sizeof(fn)))
                    break;
                if (fn >= particles && fn < pEnd)
                    ++inside;
            }
            if (inside < 12)
                continue;
            std::snprintf(line, sizeof(line), "scan: CANDIDATE client+0x%llX obj=%p vt=%p inside=%d/24\n",
                          static_cast<unsigned long long>(at - client), reinterpret_cast<void*>(value),
                          reinterpret_cast<void*>(vt), inside);
            OutputDebugStringA(line);
        }
    }
    OutputDebugStringA("scan: done\n");
}


// Lists every global/field whose name mentions particles or resources, so a
// differently-named key is found instead of guessed.
void DumpOffsetKeys() {
    const auto snap = runtime_offsets::Current();
    if (!snap) {
        OutputDebugStringA("souls keys: no snapshot\n");
        return;
    }

    char line[224];
    std::snprintf(line, sizeof(line), "souls keys: %zu globals, %zu fields\n", snap->globals.size(),
                  snap->fields.size());
    OutputDebugStringA(line);

    for (const auto& kv : snap->globals) {
        if (!Contains(kv.first, "artic") && !Contains(kv.first, "esourc") && !Contains(kv.first, "recache") &&
            !Contains(kv.first, "ffect"))
            continue;
        std::snprintf(line, sizeof(line), "  G %-46s 0x%llX\n", kv.first.c_str(),
                      static_cast<unsigned long long>(kv.second));
        OutputDebugStringA(line);
    }
    for (const auto& kv : snap->fields) {
        if (!Contains(kv.first, "artic") && !Contains(kv.first, "esourc") && !Contains(kv.first, "recache"))
            continue;
        std::snprintf(line, sizeof(line), "  F %-46s 0x%llX\n", kv.first.c_str(),
                      static_cast<unsigned long long>(kv.second));
        OutputDebugStringA(line);
    }
}

void DumpParticleVtable() {
    const uintptr_t mgr = GlobalDeref("dwParticleSystemMgr");
    char line[192];
    std::snprintf(line, sizeof(line), "souls dump: mgr=%p\n", reinterpret_cast<void*>(mgr));
    OutputDebugStringA(line);
    if (!mgr)
        return;

    void** vtable = nullptr;
    if (!local_memory::Read(mgr, &vtable, sizeof(vtable)) || !vtable) {
        OutputDebugStringA("souls dump: no vtable\n");
        return;
    }
    HMODULE particles = GetModuleHandleW(L"particles.dll");
    const auto base = reinterpret_cast<uintptr_t>(particles);
    for (int i = 0; i < 24; ++i) {
        void* fn = nullptr;
        if (!local_memory::Read(reinterpret_cast<uintptr_t>(vtable) + i * sizeof(void*), &fn, sizeof(fn)) || !fn)
            break;
        const bool inParticles =
            base && reinterpret_cast<uintptr_t>(fn) >= base && reinterpret_cast<uintptr_t>(fn) < base + 0x4000000;
        std::snprintf(line, sizeof(line), "souls dump: [%2d] %p%s\n", i, fn, inParticles ? "  <particles.dll" : "");
        OutputDebugStringA(line);
    }
}
} // namespace arctic::souls
