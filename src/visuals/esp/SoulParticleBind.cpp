#define _CRT_SECURE_NO_WARNINGS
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
enum : int { kCreateEffect = 10, kSetControlPoint = 11, kSetEntityBinding = 12 };

template <class T> T Vt(void* instance, int index) {
    if (!instance || index < 0 || index > 200)
        return nullptr;
    void** vtable = nullptr;
    if (!local_memory::Read(reinterpret_cast<uintptr_t>(instance), &vtable, sizeof(vtable)) || !vtable)
        return nullptr;
    void* fn = nullptr;
    if (!local_memory::Read(reinterpret_cast<uintptr_t>(vtable) + index * sizeof(void*), &fn, sizeof(fn)) || !fn)
        return nullptr;
    const auto snapV = runtime_offsets::Current();
    if (!snapV || !snapV->particles) return nullptr;
    const auto fnAddr = reinterpret_cast<uintptr_t>(fn);
    if (fnAddr < snapV->particles || fnAddr >= snapV->particles + 0x4000000) return nullptr;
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
uintptr_t CallNoThrow8(uintptr_t fn, uintptr_t a, uintptr_t b, uintptr_t c, uintptr_t d,
                       uintptr_t e, uintptr_t f, uintptr_t g, uintptr_t h) {
    using Fn = uintptr_t(__fastcall*)(uintptr_t, uintptr_t, uintptr_t, uintptr_t, uintptr_t,
                                      uintptr_t, uintptr_t, uintptr_t);
    __try { return reinterpret_cast<Fn>(fn)(a, b, c, d, e, f, g, h); }
    __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
}
void ProbeCreate(uintptr_t mgr, const char* path) {
    (void)mgr;
    const auto snapP = runtime_offsets::Current();
    if (!snapP || !snapP->particles || !path) return;
    FILE* f = nullptr;
    if (fopen_s(&f, "C:/Users/Owner/Documents/Cheating/soul.log", "a") != 0 || !f) return;
    const uintptr_t candsP[] = {0x5FD8A0, 0x5FD8B0, 0x5FD8B8, 0x5FD8C0, 0x5FD8C8, 0x5FD8D0, 0x5FD928};
    for (uintptr_t c : candsP) {
        uintptr_t obj = 0, vt = 0;
        if (!local_memory::Read(snapP->particles + c, &obj, sizeof obj) || !obj) continue;
        if (!local_memory::Read(obj, &vt, sizeof vt) || !vt) continue;
        for (int i = 6; i <= 18; ++i) {
            uintptr_t fn = 0;
            if (!local_memory::Read(vt + i * 8, &fn, sizeof fn) || !fn) continue;
            unsigned hh = 0;
            const uintptr_t r = CallNoThrow8(fn, obj, reinterpret_cast<uintptr_t>(&hh), reinterpret_cast<uintptr_t>(path), 2, 0, 0, 0, 0);
            if (r || hh) std::fprintf(f, "o%05llx i%d r=0x%llx h=%u\n", (unsigned long long)c, i, (unsigned long long)r, hh);
        }
    }
    std::fclose(f);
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
    {
        static uintptr_t lastMgrSlot = 1;
        uintptr_t curSlot = 0;
        const auto s3 = runtime_offsets::Current();
        if (s3 && s3->particles && local_memory::Read(s3->particles + 0x5FD8A8, &curSlot, sizeof curSlot) && curSlot != lastMgrSlot) {
            lastMgrSlot = curSlot;
            wchar_t p3[MAX_PATH]{}; GetTempPathW(MAX_PATH, p3); wcscat_s(p3, L"arctic_vt3.log");
            FILE* f3 = nullptr;
            if (_wfopen_s(&f3, p3, L"a") == 0 && f3) { std::fprintf(f3, "5fd8a8=0x%llx mgr=0x%llx\n", (unsigned long long)curSlot, (unsigned long long)mgr); std::fclose(f3); }
        }
    }
    if (!mgr) {
        const auto snF = runtime_offsets::Current();
        uintptr_t slot = 0;
        if (snF && snF->particles && local_memory::Read(snF->particles + 0x5FD8C0, &slot, sizeof slot))
            mgr = slot;
    }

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
                    for (uintptr_t a = 0x5FD880; a < 0x5FD9C0; a += 8) {
                        uintptr_t value = 0;
                        if (!sn || !sn->particles || !local_memory::Read(sn->particles + a, &value, sizeof value) || !value) {
                            std::fprintf(f, "%05llx: -\n", (unsigned long long)a);
                            continue;
                        }
                        uintptr_t vt = 0;
                        local_memory::Read(value, &vt, sizeof vt);
                        std::wstring mod;
                        const wchar_t* modName = L"none";
                        MEMORY_BASIC_INFORMATION mbi{};
                        if (vt && VirtualQuery(reinterpret_cast<void*>(vt), &mbi, sizeof mbi) && mbi.AllocationBase) {
                            wchar_t buf[MAX_PATH]{};
                            if (GetModuleFileNameW(reinterpret_cast<HMODULE>(mbi.AllocationBase), buf, MAX_PATH)) {
                                const wchar_t* slash = wcsrchr(buf, L'\\');
                                mod.assign(slash ? slash + 1 : buf);
                                modName = mod.c_str();
                            }
                        }
                        std::fprintf(f, "%05llx: obj=0x%llx vt=0x%llx %ls\n",
                            (unsigned long long)a, (unsigned long long)value, (unsigned long long)vt, modName);
                    }
                    const auto sn2 = runtime_offsets::Current();
                    const uintptr_t cands[] = {0x5FD8A0, 0x5FD8B0, 0x5FD8B8, 0x5FD8C0, 0x5FD8C8, 0x5FD8D0, 0x5FD928};
                    for (uintptr_t a2 : cands) {
                        uintptr_t obj = 0, vt2 = 0;
                        if (!sn || !sn->particles || !local_memory::Read(sn->particles + a2, &obj, sizeof obj) || !obj) continue;
                        if (!local_memory::Read(obj, &vt2, sizeof vt2) || !vt2) continue;
                        std::fprintf(f, "== %05llx vt=0x%llx\n", (unsigned long long)a2, (unsigned long long)vt2);
                        for (int i = 0; i < 24; ++i) {
                            uintptr_t fn = 0;
                            if (!local_memory::Read(vt2 + i * 8, &fn, sizeof fn) || !fn) { std::fprintf(f, "  [%2d] -\n", i); continue; }
                            const bool inp = fn >= (uintptr_t)sn->particles && fn < (uintptr_t)sn->particles + 0x4000000;
                            std::fprintf(f, "  [%2d] %s+0x%llx\n", i, inp ? "particles" : "other",
                                (unsigned long long)(inp ? fn - (uintptr_t)sn->particles : fn));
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
                    const auto sn = runtime_offsets::Current();
                    const auto sn2 = runtime_offsets::Current();
                    const uintptr_t cands2[] = {0x5FD8A0, 0x5FD8B0, 0x5FD8B8, 0x5FD8C0, 0x5FD8C8, 0x5FD8D0, 0x5FD928};
                    for (uintptr_t a2 : cands2) {
                        uintptr_t obj = 0, vt2 = 0;
                        if (!sn2 || !sn2->particles || !local_memory::Read(sn2->particles + a2, &obj, sizeof obj) || !obj) continue;
                        if (!local_memory::Read(obj, &vt2, sizeof vt2) || !vt2) continue;
                        std::fprintf(f, "== %05llx vt=0x%llx\n", (unsigned long long)a2, (unsigned long long)vt2);
                        for (int i = 0; i < 24; ++i) {
                            uintptr_t fn = 0;
                            if (!local_memory::Read(vt2 + i * 8, &fn, sizeof fn) || !fn) { std::fprintf(f, "  [%2d] -\n", i); continue; }
                            const bool inp = fn >= (uintptr_t)sn2->particles && fn < (uintptr_t)sn2->particles + 0x4000000;
                            std::fprintf(f, "  [%2d] %s+0x%llx\n", i, inp ? "particles" : "other",
                                (unsigned long long)(inp ? fn - (uintptr_t)sn2->particles : fn));
                        }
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
    { FILE* f=fopen("C:/Users/Owner/Documents/Cheating/soul.log","a"); if(f){ std::fprintf(f,"install mgr=0x%llx c=0x%llx s=0x%llx b=0x%llx\n",(unsigned long long)mgr,(unsigned long long)(uintptr_t)api.createEffect,(unsigned long long)(uintptr_t)api.setControlPoint,(unsigned long long)(uintptr_t)api.setEntityBinding); std::fclose(f);} }
    { void** vd=nullptr; uintptr_t fd=0; const bool r1=local_memory::Read(mgr,&vd,sizeof vd); const bool r2=(vd && local_memory::Read(reinterpret_cast<uintptr_t>(vd)+10*8,&fd,sizeof fd)); const auto s9=runtime_offsets::Current(); FILE* f=fopen("C:/Users/Owner/Documents/Cheating/soul.log","a"); if(f){ std::fprintf(f,"diag r1=%d r2=%d vt=0x%llx fn=0x%llx base=0x%llx\n",r1?1:0,r2?1:0,(unsigned long long)(uintptr_t)vd,(unsigned long long)fd,(unsigned long long)(s9?s9->particles:0)); std::fclose(f);} }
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
