#include "src/runtime/Lazy_Static.h"
#include <exception>
#include <string>
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#pragma comment(lib, "mincore.lib")
#include <atomic>
#include <cstdarg>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <iterator>
#include "src/runtime/SessionTag.h"
#include "src/runtime/XorStr.hpp"
#include "src/runtime/HookMemory.h"

// --- MinHook, declared locally --------------------------------------------
using MH_STATUS = int;
constexpr void* MH_ALL_HOOKS = nullptr;
// MinHook.h is not included here (the functions are declared by hand), so the
// status values this file compares against are spelled out. Full enum, for
// reference: 0 OK, 1 ALREADY_INITIALIZED, 2 NOT_INITIALIZED, 3 ALREADY_CREATED,
// 4 NOT_CREATED, 5 ENABLED, 6 DISABLED.
constexpr MH_STATUS MH_OK = 0;
// RemoveHook returns NOT_CREATED when the record is already gone (someone else
// removed it) and DISABLED while a disable/remove is racing. The first is
// benign, the second is worth one more pass.
constexpr MH_STATUS kMhNotCreated = 4;
constexpr MH_STATUS kMhDisabled = 6;
extern "C" {
MH_STATUS WINAPI MH_DisableHook(void* pTarget);
MH_STATUS WINAPI MH_RemoveHook(void* pTarget);
MH_STATUS WINAPI MH_Uninitialize(void);

// CRT DLL init, normally called by dllmain_dispatch. We call it ourselves
// because the CRT startup is not the entry point any more. Statically linked
// under /MT.
}

// Take the entry point away from the CRT startup. dllmain_dispatch expects a
// properly-formed DllMain call, and injectors do not provide one: they call the
// entry with only the image base in RCX - sometimes with nothing at all - and junk
// in RDX/R8. Owning the entry means a junk `reason` is harmless, and the base is
// recovered and validated below if it never arrived or arrived wrong.
//
// Delete this if the project already sets /ENTRY in its properties.
// #pragma comment(linker, "/ENTRY:ArcticShim")

// CFG is handled at runtime in MarkImageValidTarget, not here: this toolset rejects
// a "/GUARD:NO" linker pragma, and the build system is left to own that flag.

// ---- build knobs ----------------------------------------------------------
#define ARCTIC_LOGGING 1 // compiled in; gated at runtime by ARCTIC_LOG
// Keep the log across unloads so a failed reinject can still be diagnosed.
#define ARCTIC_KEEP_LOG 1
// Self-release the mapping instead of returning to the injector. Off for a kernel
// mapper: it owns the section and unmaps after the thread exits. Turn on only for
// a usermode mapper that does not unmap on its own.
#define ARCTIC_SELF_UNMAP 1
// Erasing the headers removes the export directory, so a driver that resolves
// ArcticStop / ArcticWaitIdle / ArcticDetach by name after the entry point ran
// gets STATUS_PROCEDURE_NOT_FOUND and skips the wait. The mapper now caches
// those addresses before calling ArcticInit; set this to 0 if you are using a
// different loader that resolves late.
// 0: the PEB entry names a real path and the image is section-backed, so a valid
// DOS/NT header is consistent with the loader list. Erasing it left a MEM_IMAGE
// region that does not parse as a PE while the PEB still points at it.
#define ARCTIC_ERASE_HEADERS 1

extern std::atomic<bool> gArcticStopRequested;
bool RunArcticInternal(HMODULE instance);
extern "C" void ArcticShutdownUi();
bool ArcticRemoveHooks();
extern "C" int ArcticDetourDepth();

namespace {

std::atomic<HANDLE> gThread{nullptr};
std::atomic<bool> gHooksRemoved{false};
// The one unambiguous "the mapping may be released" signal. Only a fully clean
// removal sets it, and both the self-unmap path and ArcticDetach read it.
std::atomic<bool> gCanRelease{false};

// Some loaders call the entry more than once per injection. A second _CRT_INIT
// against an already-initialised CRT, and a second worker thread, both misbehave.
// Reset before the self-unmap, so a reinject starts clean.
bool gAttached{false};

// Held only while the table is registered, so the self-unmap path can drop it
// before the .pdata it points at goes away.
PRUNTIME_FUNCTION gExcTable = nullptr;

// ---- hook registry --------------------------------------------------------
// Removal has to be driven by what we actually created, not by "is anything
// hooked right now". The runtime already removes its own set on the way out; a
// blind MH_ALL_HOOKS remove then answers NOT_CREATED, which the old code read as
// "still in use" and answered by leaking the image on every single detach. With
// a target list, already-gone is benign and the unmap stays valid.
constexpr int kMaxHooks = 128;
void* gHookTargets[kMaxHooks]{};
// Trampoline per target. Harden drops trampoline pages to execute-only and
// MinHook writes into the buffer it frees, so removal has to make them
// writable again first.
void* gHookTramps[kMaxHooks]{};
int gHookCount = 0;
volatile LONG gHookLock = 0;

void LockHooks() {
    while (InterlockedCompareExchange(&gHookLock, 1, 0) != 0)
        YieldProcessor();
}
void UnlockHooks() {
    InterlockedExchange(&gHookLock, 0);
}

// The worker never starts on the entry thread, so it races the CRT's
// per-thread-data publish and has to wait before touching it. The delay also
// covers the window while the entry thread is still unwinding out of _CRT_INIT.
constexpr DWORD kOverlayStartDelayMs = 300;
constexpr DWORD kOverlayPollMs = 25;
constexpr int kOverlayPollCount = 400; // 10 s; detach waits 5 s on top

// Unhook retry budget. NOT_CREATED no longer consumes it, so a real failure gets
// a short, sharp retry window instead of a two second stall.
constexpr int kUnhookRetries = 20;
constexpr DWORD kUnhookRetryMs = 10;   // 200 ms total
constexpr DWORD kUnhookSettleMs = 250; // after the last thread leaves a detour

DWORD WINAPI OverlayThread(LPVOID module);

// ---- string constants -----------------------------------------------------

// Narrow where the call takes char*, wide only where SessionName and the
// path comparison genuinely need wchar_t.
constexpr XorArr<sizeof("client.dll"), 'q'> kClientDll{"client.dll"};
constexpr XorArr<sizeof("tier0.dll"), 'r'> kTier0Dll{"tier0.dll"};
constexpr XorWArr<sizeof(L"cs2.exe") / sizeof(wchar_t), L's'> kCs2Exe{L"cs2.exe"};
constexpr XorWArr<sizeof(L"cl") / sizeof(wchar_t), L't'> kLogPrefix{L"cl"};
constexpr XorWArr<sizeof(L".tmp") / sizeof(wchar_t), L'u'> kLogSuffix{L".tmp"};
constexpr std::size_t kLogNameReserve = 15; // sizeof(L"cl00000000.tmp")

// ---- logging --------------------------------------------------------------
// Declared before every helper that logs, so ValidateBase and friends can use
// it. Uses the string constants above, hence the placement.

#if ARCTIC_LOGGING
HANDLE gLogFile = INVALID_HANDLE_VALUE;
wchar_t gLogPath[MAX_PATH];
bool gLogResolved = false;
// Set once the file has been closed and deleted. Without it the next Log after
// teardown reopens and recreates the file, leaving a stray per unload.
bool gLogClosed = false;

// Spinlock rather than SRWLOCK: the SRW calls are imported from the
// api-ms-win-core-synch-l1-2-0 apiset, which has no ordinal table and which
// some manual mappers cannot resolve. InterlockedCompareExchange and
// YieldProcessor are intrinsics, so this costs no import at all.
volatile LONG gLogLock = 0;
void LockLog() {
    while (InterlockedCompareExchange(&gLogLock, 1, 0) != 0)
        YieldProcessor();
}
void UnlockLog() {
    InterlockedExchange(&gLogLock, 0);
}

// Opened once and held. The per-call CreateFile/CloseHandle pair cost three
// syscalls per line, which matters once call sites sit on hot paths.
//
// FILE_APPEND_DATA only: no READ and no EXECUTE, so this open never carries
// the 0x21 that trips VAC's NtOpenFile catalog gate.
HANDLE LogFile() {
    if (gLogClosed)
        return INVALID_HANDLE_VALUE;
    if (gLogFile != INVALID_HANDLE_VALUE)
        return gLogFile;
    if (!gLogResolved) {
        wchar_t dir[MAX_PATH];
        const DWORD dlen = GetTempPathW(MAX_PATH, dir);
        if (!dlen || dlen > std::size(gLogPath) - kLogNameReserve)
            return INVALID_HANDLE_VALUE;
        std::wmemcpy(gLogPath, dir, dlen);
        wchar_t prefix[sizeof(kLogPrefix.d) / sizeof(wchar_t)];
        wchar_t suffix[sizeof(kLogSuffix.d) / sizeof(wchar_t)];
        Dec(kLogPrefix, prefix);
        Dec(kLogSuffix, suffix);
        SessionName(gLogPath + dlen, std::size(gLogPath) - dlen, prefix, suffix);
        gLogResolved = true;
    }
    gLogFile = CreateFileW(gLogPath, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                           OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    return gLogFile;
}

// Called with the lock held.
void CloseLogLocked() {
    if (gLogClosed)
        return;
    gLogClosed = true;
    if (gLogFile != INVALID_HANDLE_VALUE) {
        CloseHandle(gLogFile);
        gLogFile = INVALID_HANDLE_VALUE;
    }
#if !ARCTIC_KEEP_LOG
    if (gLogResolved)
        DeleteFileW(gLogPath);
#endif
}

// Fast path is lock-free so the terminate handler cannot deadlock on a log
// write that is already holding the spinlock. Only called once every logging
// site is behind us; teardown deliberately does not call it, because the
// detach diagnostics are the ones worth keeping.
void CloseLog() {
    if (gLogClosed)
        return;
    LockLog();
    CloseLogLocked();
    UnlockLog();
}

// Runtime logging: on when ARCTIC_LOG is set or %TEMP%\arctic-log.on exists.
// Both are reachable from outside the game process, which is where support
// has to turn this on. Off by default so a normal run writes nothing.
bool gLogEnabled = false;
bool LogEnabled() {
    if (GetEnvironmentVariableW(L"ARCTIC_LOG", nullptr, 0) > 1)
        return true;
    wchar_t dir[MAX_PATH]{};
    if (!GetTempPathW(MAX_PATH, dir))
        return false;
    const std::wstring marker = std::wstring(dir) + L"arctic-log.on";
    return GetFileAttributesW(marker.c_str()) != INVALID_FILE_ATTRIBUTES;
}
// Exclusive while writing: the entry and the overlay thread both log, and append
// data does not keep two lines from interleaving.
void Log(const char* fmt, ...) {
    if (!gLogEnabled)
        return;
    char buf[512];
    va_list a;
    va_start(a, fmt);
    const int n = _vsnprintf_s(buf, sizeof buf, _TRUNCATE, fmt, a);
    va_end(a);
    // _TRUNCATE returns -1 on truncation but the buffer still holds the text.
    const std::size_t length = n > 0 ? std::size_t(n) : strnlen_s(buf, sizeof buf);
    if (!length)
        return;

    LockLog();
    const HANDLE f = LogFile();
    if (f != INVALID_HANDLE_VALUE) {
        DWORD w = 0;
        WriteFile(f, buf, DWORD(length), &w, nullptr); // append-data handles EOF
    }
    UnlockLog();
}
#else
#define Log(...) ((void)0)
void CloseLog() {}
#endif

// ---- helpers --------------------------------------------------------------

bool EqualsNoCase(const wchar_t* a, const wchar_t* b) {
    return CompareStringOrdinal(a, -1, b, -1, TRUE) == CSTR_EQUAL;
}

// Returns the leaf itself rather than the separator, so no caller has to add
// one and get it wrong on a path with no separator.
const wchar_t* LeafOf(const wchar_t* path) {
    const wchar_t* leaf = path;
    for (const wchar_t* p = path; *p; ++p)
        if (*p == L'\\' || *p == L'/')
            leaf = p + 1;
    return leaf;
}

// CRT-free logging for the window before _CRT_INIT. Without it, a fault in the
// CRT or in the TLS directory produces no file at all and there is nothing to
// read. kernel32 only, no formatting.
void LogEarly(const char* text) {
    wchar_t path[MAX_PATH];
    const DWORD dlen = GetTempPathW(MAX_PATH, path);
    if (!dlen || dlen > MAX_PATH - 24)
        return;

    static const wchar_t leaf[] = L"arctic_early.log";
    for (std::size_t i = 0; leaf[i] && dlen + i < MAX_PATH - 1; ++i)
        path[dlen + i] = leaf[i];
    path[dlen + (sizeof(leaf) / sizeof(wchar_t)) - 1] = 0;

    std::size_t n = 0;
    while (text[n])
        ++n;

    const HANDLE f = CreateFileW(path, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                                 nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE)
        return;
    DWORD w = 0;
    WriteFile(f, text, DWORD(n), &w, nullptr);
    WriteFile(f, "\r\n", 2, &w, nullptr);
    CloseHandle(f);
}

// Hot-path diagnostic channel for code running long after the CRT is up.
// LogEarly costs an open/write/write/close per line; this holds the handle and
// emits one atomic write. Same file, same always-on guarantee.
static HANDLE gDiagFile = INVALID_HANDLE_VALUE;

static HANDLE DiagHandle() {
    if (gDiagFile != INVALID_HANDLE_VALUE)
        return gDiagFile;
    wchar_t path[MAX_PATH];
    const DWORD dlen = GetTempPathW(MAX_PATH, path);
    if (!dlen || dlen > MAX_PATH - 24)
        return INVALID_HANDLE_VALUE;
    static const wchar_t leaf[] = L"arctic_early.log";
    for (std::size_t i = 0; leaf[i] && dlen + i < MAX_PATH - 1; ++i)
        path[dlen + i] = leaf[i];
    path[dlen + (sizeof(leaf) / sizeof(wchar_t)) - 1] = 0;
    gDiagFile = CreateFileW(path, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                            nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    return gDiagFile;
}

extern "C" __declspec(dllexport) void WINAPI ArcticDiagStr(const char* text) {
    if (!text)
        return;
    const HANDLE f = DiagHandle();
    if (f == INVALID_HANDLE_VALUE)
        return;
    char buf[512];
    std::size_t len = 0;
    while (text[len] && len < sizeof buf - 2) {
        buf[len] = text[len];
        ++len;
    }
    buf[len++] = 0x0D;
    buf[len++] = 0x0A;
    DWORD w = 0;
    WriteFile(f, buf, DWORD(len), &w, nullptr);
}

extern "C" __declspec(dllexport) void WINAPI ArcticDiag(const char* fmt, ...) {
    const HANDLE f = DiagHandle();
    if (f == INVALID_HANDLE_VALUE)
        return;
    char buf[512];
    va_list args;
    va_start(args, fmt);
    const int n = _vsnprintf_s(buf, sizeof buf, _TRUNCATE, fmt, args);
    va_end(args);
    if (n <= 0)
        return;
    std::size_t len = static_cast<std::size_t>(n);
    if (len + 2 < sizeof buf) {
        buf[len++] = 0x0D;
        buf[len++] = 0x0A;
    }
    DWORD w = 0;
    WriteFile(f, buf, DWORD(len), &w, nullptr);
}
// True only when the loader owns the image: the loader must resolve an address
// inside our code back to exactly this base, and the region must be MEM_IMAGE.
// A manual map fails the first test because the image is not in the PEB.
bool IsLoaderMapped(HMODULE base) {
    if (!base)
        return false;

    HMODULE resolved = nullptr;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            reinterpret_cast<LPCWSTR>(&OverlayThread), &resolved))
        return false;
    if (resolved != base)
        return false;

    MEMORY_BASIC_INFORMATION mbi{};
    if (VirtualQuery(base, &mbi, sizeof mbi) != sizeof mbi)
        return false;
    return mbi.Type == MEM_IMAGE;
}

// Probe by code address, not by the module handle: under a manual map the
// handle is just the base the mapper handed us, and a base alone proves
// nothing about who owns the region.
[[maybe_unused]] HMODULE SelfByAddress() {
    return reinterpret_cast<HMODULE>(reinterpret_cast<void*>(&OverlayThread));
}

// Not every injector puts the base in RCX. If the hint is missing or not an MZ
// header, walk back from our own code to the header instead. Each page is
// probed with VirtualQuery first, because SEH is not registered yet and a fault
// in here would take the process down before anything can be logged.
HMODULE ResolveBase(HMODULE hint) {
    if (hint && reinterpret_cast<const IMAGE_DOS_HEADER*>(hint)->e_magic == IMAGE_DOS_SIGNATURE)
        return hint;

    const auto here = reinterpret_cast<uintptr_t>(&OverlayThread) & ~uintptr_t(0xFFF);
    for (uintptr_t p = here; p > here - 0x600000; p -= 0x1000) {
        MEMORY_BASIC_INFORMATION mbi{};
        if (VirtualQuery(reinterpret_cast<LPCVOID>(p), &mbi, sizeof mbi) != sizeof mbi)
            break;
        if (mbi.State != MEM_COMMIT)
            break;

        const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(p);
        if (dos->e_magic != IMAGE_DOS_SIGNATURE)
            continue;

        const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(reinterpret_cast<const BYTE*>(p) + dos->e_lfanew);
        if (nt->Signature == IMAGE_NT_SIGNATURE)
            return reinterpret_cast<HMODULE>(p);
        break;
    }
    return hint;
}

// The base a mapper passes is not always the allocation base: an off-by-one-page
// hint makes every RVA wrong by that much, and an unwind resume then lands past
// the end of the image - which is exactly what an RIP inside .rsrc looks like.
// Normalise to AllocationBase and prove the header and the committed range agree
// before any of it is used.
bool ValidateBase(HMODULE& self) {
    if (!self) {
        LogEarly("base: null");
        return false;
    }

    MEMORY_BASIC_INFORMATION mbi{};
    if (VirtualQuery(self, &mbi, sizeof mbi) != sizeof mbi) {
        LogEarly("base: unqueryable");
        return false;
    }
    if (mbi.State != MEM_COMMIT) {
        LogEarly("base: not committed");
        return false;
    }
    LogEarly("base: queried");

    if (mbi.AllocationBase != self) {
        LogEarly("base: reassigning to allocation base");
        self = static_cast<HMODULE>(mbi.AllocationBase);
    }
    LogEarly("base: allocation base settled");

    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(self);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) {
        LogEarly("base: no MZ");
        return false;
    }
    LogEarly("base: MZ ok");

    if (dos->e_lfanew < 0 || dos->e_lfanew > 0x1000) {
        LogEarly("base: e_lfanew wild");
        return false;
    }

    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(reinterpret_cast<const BYTE*>(self) + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE) {
        LogEarly("base: no PE");
        return false;
    }
    if (nt->OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC) {
        LogEarly("base: not PE32+");
        return false;
    }
    LogEarly("base: headers ok");

    // VirtualQuery returns one region, not the whole allocation: protection is
    // set per section, so the image is split into many regions and the first one
    // is only the header page. Walk forward and require every page up to
    // SizeOfImage to be committed instead of comparing a single RegionSize.
    const DWORD size = nt->OptionalHeader.SizeOfImage;
    const auto imageBase = reinterpret_cast<uintptr_t>(self);
    std::size_t covered = 0;
    for (uintptr_t p = imageBase; covered < size;) {
        MEMORY_BASIC_INFORMATION probe{};
        if (VirtualQuery(reinterpret_cast<LPCVOID>(p), &probe, sizeof probe) != sizeof probe) {
            LogEarly("base: walk unqueryable");
            return false;
        }
        if (probe.State != MEM_COMMIT) {
            // A lazy mapper can leave the tail uncommitted. Commit the hole
            // rather than refusing an otherwise valid mapping.
            const std::size_t want = static_cast(imageBase + size) - p;
            const std::size_t span = probe.RegionSize < want ? probe.RegionSize : want;
            if (!VirtualAlloc(reinterpret_cast(p), span, MEM_COMMIT, PAGE_EXECUTE_READWRITE)) {
                LogEarly("base: hole in image");
                return false;
            }
        }
        covered = (p - imageBase) + probe.RegionSize;
        p += probe.RegionSize;
    }
    LogEarly("base: image fully committed");

    Log("base: %p image=%lX\r\n", self, size);
    return true;
}

// A manual map sits outside every registered module, so the kernel never walks
// .pdata for it. The first fault - a real one, or any C++ unwind - then finds
// no handler and takes the whole process down instead of landing in the
// __try/__except below. Register the table ourselves with the validated base.
// Unnecessary on a loader map, which is why it is only called on the manual path.
// Erasing the headers removes AddressOfEntryPoint, which ArcticDetach needs to
// find the entry again. Cache it on the way in.
ULONG_PTR gEntryPoint = 0;
ULONG gImageSize = 0;

// Single place that pulls the two header values out, so no call site has to
// repeat the e_lfanew arithmetic. Called before anything can erase the headers.
bool CacheImageHeaderValues(HMODULE self) {
    if (!self)
        return false;
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(self);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE)
        return false;
    if (dos->e_lfanew < 0 || dos->e_lfanew > 0x1000)
        return false;
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(reinterpret_cast<const BYTE*>(self) + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE)
        return false;
    gEntryPoint = nt->OptionalHeader.AddressOfEntryPoint;
    gImageSize = nt->OptionalHeader.SizeOfImage;
    return true;
}

bool RegisterExceptionTable(HMODULE self) {
    if (!self)
        return false;

    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(self);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE)
        return false;

    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(reinterpret_cast<const BYTE*>(self) + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE)
        return false;

    const auto& dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXCEPTION];
    if (!dir.VirtualAddress || !dir.Size)
        return false;

    const auto table = reinterpret_cast<PRUNTIME_FUNCTION>(reinterpret_cast<BYTE*>(self) + dir.VirtualAddress);
    const unsigned long entries = dir.Size / sizeof(RUNTIME_FUNCTION);
    if (!RtlAddFunctionTable(table, entries, reinterpret_cast<DWORD64>(self)))
        return false;

    gExcTable = table;

    // Self-test: if the dispatcher cannot find a known entry the table is
    // registered but unusable, and every catch in the image is dead.
    DWORD64 owner = 0;
    const auto probe = RtlLookupFunctionEntry(reinterpret_cast<DWORD64>(self) + table[0].BeginAddress, &owner, nullptr);
    Log("shim: pdata rva=0x%lX entries=%lu first=0x%lX probe=%p owner=%p\r\n", dir.VirtualAddress, entries,
        table[0].BeginAddress, probe, (void*)owner);
    return true;
}

// CFG is a loader-managed bitmap and a manual map never gets one registered, so
// the first indirect call through a function pointer inside the image fast-fails
// the process. An overlay is nothing but indirect calls. Mark the whole image
// valid, region by region.
//
// Skipped entirely when the process is not instrumented: without a bitmap the
// call fails and indirect calls work anyway, so the failure is noise. CS2
// currently reports CFG off, so this is dormant, not dead: a mitigation flip
// would otherwise appear as an unexplained fast-fail after a game update.
void MarkImageValidTarget(HMODULE self) {
    if (!self)
        return;

    PROCESS_MITIGATION_CONTROL_FLOW_GUARD_POLICY policy{};
    if (!GetProcessMitigationPolicy(GetCurrentProcess(), ProcessControlFlowGuardPolicy, &policy, sizeof policy)) {
        Log("shim: cfg policy unavailable\r\n");
        return;
    }
    if (!policy.EnableControlFlowGuard) {
        Log("shim: cfg off\r\n");
        return;
    }

    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(self);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE)
        return;

    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(reinterpret_cast<const BYTE*>(self) + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE)
        return;

    // The call takes one region at a time and needs page-aligned boundaries, so
    // walk the image and mark each region as it is found. Every span here starts
    // on a page because RegionSize is page-granular.
    const std::size_t imageSize = nt->OptionalHeader.SizeOfImage;
    const auto base = reinterpret_cast<ULONG_PTR>(self);
    std::size_t offset = 0;
    while (offset < imageSize) {
        MEMORY_BASIC_INFORMATION mbi{};
        if (VirtualQuery(reinterpret_cast<LPCVOID>(base + offset), &mbi, sizeof mbi) != sizeof mbi)
            break;

        const std::size_t span = mbi.RegionSize < imageSize - offset ? mbi.RegionSize : imageSize - offset;
        CFG_CALL_TARGET_INFO info{0, span}; // Offset is relative to VirtualAddress
        if (!SetProcessValidCallTargets(GetCurrentProcess(), reinterpret_cast<PVOID>(base + offset), span, 1, &info))
            Log("shim: cfg mark failed at +%zX error=%lu\r\n", offset, GetLastError());

        offset += span;
    }
}

// The export directory dies with the headers, and a mapper has to resolve these
// names before ArcticInit. Log them so a failed resolution is diagnosable.
void LogExports(HMODULE self) {
    if (!self)
        return;
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(self);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE)
        return;
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(reinterpret_cast<const BYTE*>(self) + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE)
        return;
    const auto& dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXPORT];
    if (!dir.VirtualAddress || dir.Size < sizeof(IMAGE_EXPORT_DIRECTORY))
        return;
    const auto* exp = reinterpret_cast<const IMAGE_EXPORT_DIRECTORY*>(reinterpret_cast<const BYTE*>(self) + dir.VirtualAddress);
    const auto* names = reinterpret_cast<const DWORD*>(reinterpret_cast<const BYTE*>(self) + exp->AddressOfNames);
    const auto* funcs = reinterpret_cast<const DWORD*>(reinterpret_cast<const BYTE*>(self) + exp->AddressOfFunctions);
    Log("exports count=%lu - cache these before ArcticInit\r\n", exp->NumberOfNames);
    for (DWORD i = 0; i < exp->NumberOfNames && i < 32; ++i) {
        const auto* name = reinterpret_cast<const char*>(reinterpret_cast<const BYTE*>(self) + names[i]);
        Log("export %s rva=0x%lX\r\n", name, funcs[i]);
    }
}

// The export directory dies with the headers, and a mapper has to resolve these
// names before ArcticInit. Log them so a failed resolution is diagnosable.
void LogExports(HMODULE self) {
    if (!self)
        return;
    const auto* dos = reinterpret_cast(self);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE)
        return;
    const auto* nt = reinterpret_cast(reinterpret_cast(self) + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE)
        return;
    const auto& dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXPORT];
    if (!dir.VirtualAddress || dir.Size < sizeof(IMAGE_EXPORT_DIRECTORY))
        return;
    const auto* exp = reinterpret_cast(reinterpret_cast(self) + dir.VirtualAddress);
    const auto* names = reinterpret_cast(reinterpret_cast(self) + exp->AddressOfNames);
    const auto* funcs = reinterpret_cast(reinterpret_cast(self) + exp->AddressOfFunctions);
    Log("exports count=%lu - cache these before ArcticInit\r\n", exp->NumberOfNames);
    for (DWORD i = 0; i < exp->NumberOfNames && i < 32; ++i) {
        const auto* name = reinterpret_cast(reinterpret_cast(self) + names[i]);
        Log("export %s rva=0x%lX\r\n", name, funcs[i]);
    }
}

// The export directory dies with the headers, and a mapper has to resolve these
// names before ArcticInit. Log them so a failed resolution is diagnosable.
void LogExports(HMODULE self) {
    if (!self)
        return;
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(self);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE)
        return;
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(reinterpret_cast<const BYTE*>(self) + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE)
        return;
    const auto& dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXPORT];
    if (!dir.VirtualAddress || dir.Size < sizeof(IMAGE_EXPORT_DIRECTORY))
        return;
    const auto* exp = reinterpret_cast<const IMAGE_EXPORT_DIRECTORY*>(reinterpret_cast<const BYTE*>(self) + dir.VirtualAddress);
    const auto* names = reinterpret_cast<const DWORD*>(reinterpret_cast<const BYTE*>(self) + exp->AddressOfNames);
    const auto* funcs = reinterpret_cast<const DWORD*>(reinterpret_cast<const BYTE*>(self) + exp->AddressOfFunctions);
    Log("exports count=%lu - cache these before ArcticInit\r\n", exp->NumberOfNames);
    for (DWORD i = 0; i < exp->NumberOfNames && i < 32; ++i) {
        const auto* name = reinterpret_cast<const char*>(reinterpret_cast<const BYTE*>(self) + names[i]);
        Log("export %s rva=0x%lX\r\n", name, funcs[i]);
    }
}

// The export directory dies with the headers, and a mapper has to resolve these
// names before ArcticInit. Log them so a failed resolution is diagnosable.
void LogExports(HMODULE self) {
    if (!self)
        return;
    const auto* dos = reinterpret_cast(self);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE)
        return;
    const auto* nt = reinterpret_cast(reinterpret_cast(self) + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE)
        return;
    const auto& dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXPORT];
    if (!dir.VirtualAddress || dir.Size < sizeof(IMAGE_EXPORT_DIRECTORY))
        return;
    const auto* exp = reinterpret_cast(reinterpret_cast(self) + dir.VirtualAddress);
    const auto* names = reinterpret_cast(reinterpret_cast(self) + exp->AddressOfNames);
    const auto* funcs = reinterpret_cast(reinterpret_cast(self) + exp->AddressOfFunctions);
    Log("exports count=%lu - cache these before ArcticInit\r\n", exp->NumberOfNames);
    for (DWORD i = 0; i < exp->NumberOfNames && i < 32; ++i) {
        const auto* name = reinterpret_cast(reinterpret_cast(self) + names[i]);
        Log("export %s rva=0x%lX\r\n", name, funcs[i]);
    }
}

// The debug directory carries the PDB GUID/age and normally an absolute build
// path, so a scanner that finds the image also fingerprints the exact binary
// and the author's folder layout. Clear the CodeView payload.
void StripDebugDirectory(HMODULE self) {
    if (!self)
        return;
    auto* dos = reinterpret_cast<IMAGE_DOS_HEADER*>(self);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE)
        return;
    auto* nt = reinterpret_cast<IMAGE_NT_HEADERS64*>(reinterpret_cast<BYTE*>(self) + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE)
        return;
    const auto& dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_DEBUG];
    if (!dir.VirtualAddress || dir.Size < sizeof(IMAGE_DEBUG_DIRECTORY))
        return;
    auto* entries = reinterpret_cast<IMAGE_DEBUG_DIRECTORY*>(reinterpret_cast<BYTE*>(self) + dir.VirtualAddress);
    const std::size_t count = dir.Size / sizeof(IMAGE_DEBUG_DIRECTORY);
    for (std::size_t i = 0; i < count; ++i) {
        if (entries[i].Type != IMAGE_DEBUG_TYPE_CODEVIEW)
            continue;
        if (!entries[i].AddressOfRawData || entries[i].SizeOfData < 4)
            continue;
        auto* blob = reinterpret_cast<BYTE*>(self) + entries[i].AddressOfRawData;
        DWORD old = 0;
        if (!VirtualProtect(blob, entries[i].SizeOfData, PAGE_READWRITE, &old))
            continue;
        SecureZeroMemory(blob, entries[i].SizeOfData);
        VirtualProtect(blob, entries[i].SizeOfData, old, &old);
        LogEarly("shim: codeview stripped");
    }
}

// A manual map leaves a valid MZ/PE image in memory with no file behind it,
// which is the cheapest thing for a scanner to find. The headers are only
// needed during this attach, so erase them once everything above is done.
void EraseHeaders(HMODULE self) {
    if (!self)
        return;
    auto* dos = reinterpret_cast<IMAGE_DOS_HEADER*>(self);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE)
        return;
    auto* nt = reinterpret_cast<IMAGE_NT_HEADERS64*>(reinterpret_cast<BYTE*>(self) + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE)
        return;
    const std::size_t headerSize = nt->OptionalHeader.SizeOfHeaders;
    if (!headerSize || headerSize > 0x4000)
        return;
    DWORD old = 0;
    if (!VirtualProtect(self, headerSize, PAGE_READWRITE, &old))
        return;
    SecureZeroMemory(self, headerSize);
    VirtualProtect(self, headerSize, old, &old);
    LogEarly("shim: headers erased");
}

// A manual map skips the loader, so the image CFG check-function pointer is never
// filled in. Point it at the process validator before marking targets: with
// /guard:cf and a null slot, every indirect call fast-fails.
int InstallCfgCheck(HMODULE self) {
    if (!self)
        return 1;
    const auto* dos = reinterpret_cast(self);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE)
        return 1;
    const auto* nt = reinterpret_cast(reinterpret_cast(self) + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE)
        return 1;
    const auto& dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_LOAD_CONFIG];
    if (!dir.VirtualAddress || dir.Size < 0x80)
        return 1;
    auto* cfg = reinterpret_cast(reinterpret_cast(self) + dir.VirtualAddress);
    auto* slot = reinterpret_cast(cfg->GuardCFCheckFunctionPointer);
    if (!slot)
        return 1;
    PROCESS_MITIGATION_CONTROL_FLOW_GUARD_POLICY policy{};
    const bool policyOn =
        GetProcessMitigationPolicy(GetCurrentProcess(), ProcessControlFlowGuardPolicy, &policy, sizeof policy) &&
        policy.EnableControlFlowGuard;
    if (*slot && !policyOn)
        return 1;
    const auto ntdll = GetModuleHandleW(L"ntdll.dll");
    void* check = ntdll ? reinterpret_cast(GetProcAddress(ntdll, "LdrpValidateUserCallTarget")) : nullptr;
    if (!check && ntdll) {
        const auto* ndos = reinterpret_cast(ntdll);
        const auto* nnt =
            reinterpret_cast(reinterpret_cast(ntdll) + ndos->e_lfanew);
        const auto& ndir = nnt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_LOAD_CONFIG];
        if (ndir.VirtualAddress && ndir.Size >= sizeof(IMAGE_LOAD_CONFIG_DIRECTORY64)) {
            auto* ncfg =
                reinterpret_cast(reinterpret_cast(ntdll) + ndir.VirtualAddress);
            if (ncfg->GuardCFCheckFunctionPointer)
                check = *reinterpret_cast(ncfg->GuardCFCheckFunctionPointer);
        }
    }
    if (!check) {
        Log("shim: cfg check unresolved\r\n");
        return policyOn ? 0 : 1;
    }
    DWORD old = 0;
    if (!VirtualProtect(slot, sizeof(void*), PAGE_READWRITE, &old)) {
        Log("shim: cfg slot not writable\r\n");
        return policyOn ? 0 : 1;
    }
    *slot = check;
    VirtualProtect(slot, sizeof(void*), old, &old);
    Log("shim: cfg check installed\r\n");
    return 1;
}

// An uncaught throw inside a mapped image aborts the process. Log it and park the
// thread so the game survives a dead menu instead of dying outright.
void InstallTerminateHandler() {
    std::set_terminate([] {
        Log("shim: std::terminate\r\n");
        CloseLog();
        ExitThread(0);
    });
}

bool IsHostProcess() {
    char client[sizeof(kClientDll.d)], tier0[sizeof(kTier0Dll.d)];
    Dec(kClientDll, client);
    Dec(kTier0Dll, tier0);

    const HMODULE clientModule = GetModuleHandleA(client);
    const HMODULE tier0Module = GetModuleHandleA(tier0);
    Log("host: client.dll=%p tier0.dll=%p\r\n", clientModule, tier0Module);
    if (clientModule && tier0Module)
        return true;

    wchar_t path[1024];
    const DWORD len = GetModuleFileNameW(nullptr, path, DWORD(std::size(path)));
    Log("host: exe path len=%lu\r\n", len);
    if (!len || len >= DWORD(std::size(path)))
        return false;
    path[std::size(path) - 1] = 0;

    const wchar_t* leaf = LeafOf(path);
    wchar_t exe[sizeof(kCs2Exe.d) / sizeof(wchar_t)];
    Dec(kCs2Exe, exe);
    const bool match = EqualsNoCase(leaf, exe);
    Log("host: exe match=%d\r\n", static_cast<int>(match));
    return match;
}

// ---- teardown -------------------------------------------------------------

// Loader-mapped only. Never returns.
//
// Exactly one decrement is issued, by FreeLibraryAndExitThread, because that is
// the only form that is safe when it takes the count to zero: the loader holds
// the image across the call and the thread never returns into unmapped code.
[[noreturn]] void ReleaseLoaderModuleAndExit(HMODULE self) {
    Log("releasing loader-mapped module\r\n");
    CloseLog();
    FreeLibraryAndExitThread(self, 0);
}

// Manual and kernel paths only, and only with ARCTIC_SELF_UNMAP. Releases the
// mapping from the thread that is about to stop executing in it.
[[maybe_unused]] void ReleaseMappingAndExit(HMODULE self) {
    // The table has to go first: it points into the .pdata of the region we are
    // about to release, and the dispatcher would walk it for the fault raised by
    // returning into a dead page. Clear the attach guard too, so a reinject runs
    // _CRT_INIT again instead of short-circuiting against a dead CRT.
    if (gExcTable) {
        RtlDeleteFunctionTable(gExcTable);
        gExcTable = nullptr;
    }
    gAttached = false;

    MEMORY_BASIC_INFORMATION mbi{};
    if (VirtualQuery(self, &mbi, sizeof mbi) == sizeof mbi && mbi.Type == MEM_IMAGE)
        UnmapViewOfFile(self);
    else
        VirtualFree(self, 0, MEM_RELEASE);

    // Nothing after this point can be logged: the log is closed and the code
    // page is gone. kernel32 stays mapped, so ExitThread is callable from here.
    ExitThread(0);
}

// ---- overlay --------------------------------------------------------------

// Shared by both modes. Returns on the manual path; on the loader path it does
// not return.
// Always-on crash channel: not gated by ARCTIC_LOG, so a fault that kills the
// process still lands in %TEMP%\arctic_early.log.
extern "C" __declspec(dllexport) void WINAPI ArcticCrashText(const char* text) {
    LogEarly(text);
}
void RunOverlay(HMODULE self, bool loaderMapped, bool crtReady) {
    if (!crtReady)
        Sleep(kOverlayStartDelayMs);
    LogEarly("worker: slept");

    Log("overlay start pid=%lu loader=%d\r\n", GetCurrentProcessId(), static_cast<int>(loaderMapped));
    volatile DWORD code = 0;
    volatile bool retainModule = true;
    __try {
        retainModule = RunArcticInternal(self);
        Log("overlay returned\r\n");
    } __except (code = GetExceptionCode(), EXCEPTION_EXECUTE_HANDLER) {
        char crash[96];
        _snprintf_s(crash, sizeof crash, _TRUNCATE, "overlay crashed code=0x%08lX", code);
        LogEarly(crash);
        Log("overlay crashed code=0x%08lX\r\n", code);
    }

    if (retainModule) {
        // Short sleeps and the stop flag is polled: a one-second sleep parks the
        // thread in ntdll, where nothing can see it is still in the image. 25 ms
        // lets the thread exit on its own instead of being unmapped from under.
        // The loop is bounded so a stalled runtime reports a stop instead of
        // holding the mapper for its whole budget; the bound is deliberately
        // shorter than any sane detach wait so the stop wins.
        bool stopped = false;
        for (int i = 0; i < kOverlayPollCount; ++i) {
            if (gArcticStopRequested.load(std::memory_order_acquire)) {
                stopped = true;
                break;
            }
            Sleep(kOverlayPollMs);
        }
        Log("overlay loop exited (%s)\r\n", stopped ? "stop requested" : "bounded");
    } else {
        // Teardown is idempotent, so call it rather than trusting the runtime to
        // have unhooked: false may also mean "failed after installing hooks".
        Log("worker stopped (early exit)\r\n");
    }

    // Unhook while the image is still guaranteed mapped.
    ArcticRemoveHooks();

    if (loaderMapped)
        ReleaseLoaderModuleAndExit(self);

    // Manual and kernel paths: this thread owns the module, and it is the only
    // one that can release the mapping safely because it is about to stop
    // executing in it. A kernel driver owns the section and unmaps after this
    // thread exits, which is what ARCTIC_SELF_UNMAP covers.
    Log("worker: exiting\r\n");
    CloseLog();

    // Manual and kernel paths never see DLL_PROCESS_DETACH, so the handle would
    // leak on every injection.
    if (const HANDLE thread = gThread.exchange(nullptr, std::memory_order_acq_rel))
        CloseHandle(thread);

    // Manual and kernel paths never see DLL_PROCESS_DETACH, so the handle would
    // leak on every injection.
    if (const HANDLE thread = gThread.exchange(nullptr, std::memory_order_acq_rel))
        CloseHandle(thread);

#if ARCTIC_SELF_UNMAP
    // gCanRelease, not the local: the removal may have been a no-op because a
    // previous caller already ran the pass and leaked.
    if (gCanRelease.load(std::memory_order_acquire))
        ReleaseMappingAndExit(self);
#endif
}

// Shared by both paths. The delay inside RunOverlay covers the CRT race, so this
// thread always starts cold.
DWORD WINAPI OverlayThread(LPVOID module) {
    LogEarly("worker: entered");
    const auto self = static_cast<HMODULE>(module);
    LogEarly("worker: calling overlay");
    RunOverlay(self, IsLoaderMapped(self), /*crtReady=*/false);
    return 0;
}

} // namespace

// Called after every successful MH_CreateHook, and on ALREADY_CREATED: a record
// exists either way and we own its removal. Idempotent, so a double register is
// free. Lives outside the anonymous namespace because the runtime TU links to it
// by name.
extern "C" void WINAPI ArcticRegisterHook(void* target, void* trampoline) {
    Log("reg: enter`r`n");
    if (!target)
        return;
    Log("reg: locking`r`n");
    LockHooks();
    Log("reg: locked`r`n");
    Log("reg: count=%d`r`n", gHookCount);
    for (int i = 0; i < gHookCount; ++i)
        if (gHookTargets[i] == target) {
            gHookTramps[i] = trampoline; // a late register still captures it
            Log("reg: dupe at %d`r`n", i);
            UnlockHooks();
            return;
        }
    Log("reg: scanned`r`n");
    if (gHookCount < kMaxHooks) {
        gHookTargets[gHookCount] = target;
        gHookTramps[gHookCount] = trampoline;
        ++gHookCount;
        ArcticHookPoolMakeExecutable(); // harden everything but the live page
    } else
        Log("hook registry full\r\n");
    UnlockHooks();
    Log("reg: done`r`n");
}

extern "C" int WINAPI ArcticHookCount() {
    LockHooks();
    const int n = gHookCount;
    UnlockHooks();
    return n;
}

// Called by the runtime teardown on the overlay thread, immediately before the
// thread exits. Also called by the worker on the early-exit path, and by DETACH as
// a backstop. Exactly one caller performs the teardown; the rest return at once.
//
// True means every hook is gone, MinHook is uninitialised and the mapping may be
// released. False means at least one hook is still installed and the image has to
// stay mapped - a leak beats a thread returning into a freed trampoline.
bool ArcticRemoveHooks() {
    if (gHooksRemoved.exchange(true, std::memory_order_acq_rel))
        return gCanRelease.load(std::memory_order_acquire);

    // Nothing new can enter a trampoline once every hook is disabled. Disable-all
    // also covers hooks created before the registry existed.
    Log("MH_DisableHook -> %d\r\n", MH_DisableHook(MH_ALL_HOOKS));

    // Snapshot and clear up front: a reentrant caller then sees an empty list
    // instead of re-removing targets this pass is already holding.
    void* targets[kMaxHooks];
    void* tramps[kMaxHooks];
    int count = 0;
    LockHooks();
    count = gHookCount;
    for (int i = 0; i < count; ++i) {
        targets[i] = gHookTargets[i];
        tramps[i] = gHookTramps[i];
    }
    gHookCount = 0;
    UnlockHooks();
    Log("hooks registered=%d\r\n", count);

    // The trampoline pages are execute-only after hardening and MinHook writes
    // into the buffer it frees, so the first removal faults inside FreeBuffer.
    // Make them writable first; they are freed afterwards so this is not undone.
    for (int i = 0; i < count; ++i) {
        if (!tramps[i])
            continue;
        DWORD oldProtect = 0;
        if (VirtualProtect(tramps[i], 1, PAGE_EXECUTE_READWRITE, &oldProtect))
            Log("tramp %p unprotected\r\n", tramps[i]);
        else
            Log("tramp %p unprotect failed %lu\r\n", tramps[i], GetLastError());
    }

    // Drain the detours before freeing anything. The slot restores have already
    // run, so no new frame can enter; this waits for the ones already inside.
    for (int i = 0; i < 60; ++i) {
        if (ArcticDetourDepth() == 0)
            break;
        Sleep(5);
    }
    if (ArcticDetourDepth() != 0) {
        Log("detour frames still live (%d), leaving image mapped\r\n", ArcticDetourDepth());
        gHooksRemoved.store(false, std::memory_order_release);
        return false;
    }

    int removed = 0, alreadyGone = 0, failed = 0;    for (int pass = 0; pass < kUnhookRetries; ++pass) {
        failed = 0;
        for (int i = 0; i < count; ++i) {
            if (!targets[i])
                continue;
            const MH_STATUS status = MH_RemoveHook(targets[i]);
            if (status == MH_OK) {
                ++removed;
                targets[i] = nullptr;
            } else if (status == kMhNotCreated) {
                ++alreadyGone; // someone else unhooked it; nothing is patched
                targets[i] = nullptr;
            } else {
                ++failed;
                if (status != kMhDisabled)
                    Log("MH_RemoveHook(%p) -> %d\r\n", targets[i], status);
            }
        }
        if (!failed)
            break;
        Sleep(kUnhookRetryMs);
    }

    // Sweep for anything created without registering - a create site still calling
    // MH_CreateHook directly. NOT_CREATED here is the healthy case: the list is
    // empty.
    const MH_STATUS sweep = MH_RemoveHook(MH_ALL_HOOKS);
    if (sweep == MH_OK) {
        Log("sweep: removed unregistered hooks\r\n");
        ++removed;
    } else if (sweep != kMhNotCreated) {
        ++failed;
        Log("sweep -> %d\r\n", sweep);
    }

    if (failed) {
        // Keep the failures registered so a later pass can retry them.
        LockHooks();
        for (int i = 0; i < count; ++i)
            if (targets[i] && gHookCount < kMaxHooks) {
                gHookTargets[gHookCount] = targets[i];
                gHookTramps[gHookCount] = tramps[i];
                ++gHookCount;
            }
        UnlockHooks();
        // The trampolines stay live, so the image stays mapped and MinHook stays
        // initialised. The hooks are disabled, which is why a reinject can patch
        // the same bytes again.
        Log("hooks still in use (failed=%d removed=%d gone=%d), leaving image mapped\r\n", failed, removed,
            alreadyGone);
        gHooksRemoved.store(false, std::memory_order_release);
        return false;
    }

    // Let the last thread that was inside a detour finish returning.
    Sleep(kUnhookSettleMs);

    if (MH_Uninitialize() != MH_OK)
        Log("MH_Uninitialize failed\r\n");
    ArcticHookPoolRelease();
    gCanRelease.store(true, std::memory_order_release);
    Log("hooks removed (removed=%d gone=%d)\r\n", removed, alreadyGone);
    return true;
}

// Sets the stop flag from a thread the mapper controls. Used instead of DETACH,
// which never fires when there is no loader record.
extern "C" __declspec(dllexport) DWORD WINAPI ArcticStop() {
    gArcticStopRequested.store(true, std::memory_order_release);
    return TRUE;
}

// Sets the flag and waits for the worker to leave the image. Returns TRUE when the
// thread is gone. Used by a kernel driver, which cannot see our thread handle and
// must know when it is safe to unmap.
extern "C" __declspec(dllexport) BOOL WINAPI ArcticWaitIdle() {
    gArcticStopRequested.store(true, std::memory_order_release);
    const HANDLE thread = gThread.load(std::memory_order_acquire);
    if (!thread)
        return TRUE;
    // A timeout must not look like success: FALSE is exit code 0, which NT_SUCCESS
    // accepts, and the driver would unmap under a live thread.
    return WaitForSingleObject(thread, 25000u) == WAIT_OBJECT_0 ? TRUE : (BOOL)0xC00000B5;
}

// Lets other translation units use the shim's log. The runtime lives in a different
// TU and cannot reach the anonymous-namespace Log.
extern "C" __declspec(dllexport) void WINAPI ArcticLogText(const char* text) {
    Log("%s\r\n", text);
}

// Same bridge for wide paths: the asset root and every font file it probes. The
// runtime builds these as std::wstring already, so it should not have to convert
// them itself just to reach the log.
extern "C" __declspec(dllexport) void WINAPI ArcticLogPath(const char* label, const wchar_t* path) {
    char narrow[MAX_PATH * 2] = {};
    int n = 0;
    if (path)
        n = WideCharToMultiByte(CP_UTF8, 0, path, -1, narrow, int(std::size(narrow)) - 1, nullptr, nullptr);
    Log("%s: %s\r\n", label ? label : "?", n > 0 ? narrow : "(null)");
}

// ---- entry ----------------------------------------------------------------
// Three parameters so a real loader's DETACH still arrives, but nothing depends on
// `reason` being valid on the way in, and nothing depends on `module` being present
// or correct either - see ResolveBase and ValidateBase.
//
// The return value is a BOOL, because this is the DLL entry point. TRUE on every
// success path, or the loader unloads the module immediately after attach.
namespace glow {
namespace engine {
void diag(const char* text);
}
} // namespace glow
extern "C" BOOL WINAPI DllMain(HMODULE module, DWORD reason, LPVOID reserved) {
    gLogEnabled = LogEnabled();
    {
        auto& crtProbe = arctic::lazyStatic<std::string>();
        crtProbe.reserve(31);
        crtProbe.resize(20);
        Log("crtprobe data=%p size=%zu cap=%zu\r\n", (void*)crtProbe.data(), crtProbe.size(), crtProbe.capacity());
    }

    if (reason == DLL_PROCESS_DETACH) {
        glow::engine::diag("det: enter\n");
        if (reserved)
            return TRUE; // process is terminating
        gArcticStopRequested.store(true, std::memory_order_release);

        // Exchange, so the handle cannot be closed under a second detach and the
        // local copy stays valid for the whole teardown.
        const HANDLE thread = gThread.exchange(nullptr, std::memory_order_acq_rel);
        if (thread) {
            if (GetThreadId(thread) != GetCurrentThreadId())
                Log(WaitForSingleObject(thread, 5000u) == WAIT_OBJECT_0
                        ? "detach: thread exited\r\n"
                        : "detach: TIMEOUT, unmapping under a live thread\r\n");
            CloseHandle(thread);
        }
        glow::engine::diag("det: thread\n");

        // Restore the window procedure first: it is the one thing that keeps being
        // called after the view is gone.
        glow::engine::diag("det: ui\n");
        ArcticShutdownUi();
        glow::engine::diag("det: ui done\n");

        // Backstop: the teardown may have faulted, or the runtime may never have
        // reached it. Idempotent, so a normal path gets a no-op here.
        const bool unhooked = ArcticRemoveHooks();
        glow::engine::diag(unhooked ? "det: unhooked\n" : "det: leaked\n");

        if (unhooked) {
            // The registered function table points into our .pdata. The driver
            // unmaps the view as soon as this returns, so the dispatcher must not
            // still be able to reach it.
            if (gExcTable) {
                RtlDeleteFunctionTable(gExcTable);
                gExcTable = nullptr;
            }
        } else {
            // The image stays mapped, so the table has to stay with it or every
            // unwind inside the leaked image dies. Cleared on the next attach of a
            // fresh image, not here.
            Log("detach: function table left registered for the leaked image\r\n");
        }
        gAttached = false;

        CloseLog();
        return TRUE;
    }

    // First line in the image, before anything touches the CRT. If arctic_early.log
    // exists but holds only this, the fault is _CRT_INIT or the TLS directory, not
    // the runtime.
    LogEarly("shim: reached");

    if (gAttached) {
        LogEarly("shim: already attached");
        return TRUE;
    }
    gAttached = true;

    // Recover the base if the injector did not pass one, then normalise and check
    // it. Everything below uses the validated value, never the raw parameter.
    auto self = ResolveBase(module);
    LogEarly(self ? "shim: base resolved" : "shim: NO BASE");
    if (!self)
        return FALSE;

    LogEarly("shim: validating");
    if (!ValidateBase(self)) {
        LogEarly("shim: validate failed");
        Log("shim: base invalid, aborting\r\n");
        CloseLog();
        gAttached = false;
        return FALSE;
    }
    LogEarly("shim: validated");

    // Must happen before anything can erase the headers: ArcticEntry needs
    // AddressOfEntryPoint to find the entry again, and gImageSize feeds the hook
    // pool placement.
    if (!CacheImageHeaderValues(self)) {
        Log("shim: header cache failed\r\n");
        CloseLog();
        gAttached = false;
        return FALSE;
    }

    Log("shim: module=%p reason=%lu\r\n", self, reason);

    // self is the base, so this is the comparison that actually means something:
    // the loader must resolve our code address back to exactly this base.
    const bool loaderMapped = IsLoaderMapped(self);
    Log("shim: loader=%d\r\n", static_cast<int>(loaderMapped));

    // Before anything erases the headers, so a mis-inject leaves a valid image.
    if (!IsHostProcess()) {
        Log("shim: foreign host, unloading\r\n");
        CloseLog();
        gAttached = false;
        return FALSE;
    }

    // Before anything erases the headers, so a mis-inject leaves a valid image.
    if (!IsHostProcess()) {
        Log("shim: foreign host, unloading\r\n");
        CloseLog();
        gAttached = false;
        return FALSE;
    }

    if (!loaderMapped) {
        InstallTerminateHandler();
        const bool registered = RegisterExceptionTable(self);
        Log("shim: RtlAddFunctionTable=%d\r\n", static_cast<int>(registered));
        if (!registered) {
            // Without a table the first unwind kills the process. Refuse instead.
            Log("shim: no exception table, aborting attach\r\n");
            CloseLog();
            gAttached = false;
            return FALSE;
        }

        // Runs whether or not the table registered: a CFG fast-fail is independent
        // of unwind support.
        if (!InstallCfgCheck(self)) {
            Log("shim: cfg check unresolved while instrumented, aborting attach\r\n");
            CloseLog();
            gAttached = false;
            return FALSE;
        }
        MarkImageValidTarget(self);
        StripDebugDirectory(self);
        LogExports(self);
#if ARCTIC_ERASE_HEADERS
        // The shim exports are already cached by the driver at this point, which is
        // what makes erasing the export directory safe.
        EraseHeaders(self);
#endif
    }

    gArcticStopRequested.store(false, std::memory_order_relaxed);
    gHooksRemoved.store(false, std::memory_order_relaxed);
    gCanRelease.store(false, std::memory_order_relaxed);

    // MinHook memory: bookkeeping and every trampoline come from here instead of the
    // process heap. The pool sits immediately after the image and is now only the
    // fallback, since the block allocator prefers a free region within rel32 range of
    // each target. Failure is not fatal - MinHook's own allocator still works.
    if (!ArcticHookPoolReserve(self, gImageSize))
        Log("shim: hook pool reserve failed\r\n");

    // Both paths get their own thread. The loader path has to return so LoadLibrary
    // does not block, and the manual and kernel paths need the entry thread to exit
    // so the mapper can join it and unmap. Nothing runs inline on the mapper's
    // thread, so an injector that waits on it sees a return instead of a timeout.
    const HANDLE thread = CreateThread(nullptr, 8u * 1024u * 1024u, OverlayThread, self, STACK_SIZE_PARAM_IS_A_RESERVATION, nullptr);
    gThread.store(thread, std::memory_order_release);
    Log("shim: thread=%p\r\n", thread);
    Log("mods d3d11=%p dxgi=%p\r\n", GetModuleHandleW(L"d3d11.dll"), GetModuleHandleW(L"dxgi.dll"));
    if (!thread) {
        CloseLog();
        gAttached = false;
        return FALSE;
    }

    return TRUE;
}

// ---- kernel map entry -----------------------------------------------------
// A kernel mapper maps with SEC_IMAGE and never runs an entry point, so there is no
// loader to call ArcticShim. The driver resolves this by name and calls it on a
// fresh thread with the image base as the argument. Forwards straight into the
// attach path; the gAttached guard above makes a second call harmless.
static BOOL ArcticEntry(HMODULE module, DWORD reason) {
    if (!module)
        return FALSE;

    // gEntryPoint is cached in DllMain, before any header erasure. The header read
    // below is only the fallback for a caller that never went through DllMain.
    DWORD rva = static_cast<DWORD>(gEntryPoint);
    if (!rva) {
        const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(module);
        if (!dos || dos->e_magic != IMAGE_DOS_SIGNATURE)
            return FALSE;
        if (dos->e_lfanew < 0 || dos->e_lfanew > 0x1000)
            return FALSE;
        const auto* nt =
            reinterpret_cast<const IMAGE_NT_HEADERS64*>(reinterpret_cast<const BYTE*>(module) + dos->e_lfanew);
        if (!nt || nt->Signature != IMAGE_NT_SIGNATURE)
            return FALSE;
        rva = nt->OptionalHeader.AddressOfEntryPoint;
        gEntryPoint = rva;
        gImageSize = nt->OptionalHeader.SizeOfImage;
    }
    if (!rva)
        return FALSE;

    using PFN = BOOL(WINAPI*)(HMODULE, DWORD, LPVOID);
    return reinterpret_cast<PFN>(reinterpret_cast<const BYTE*>(module) + rva)(module, reason, nullptr);
}

extern "C" __declspec(dllexport) DWORD WINAPI ArcticInit(HMODULE module) {
    return ArcticEntry(module, DLL_PROCESS_ATTACH) ? TRUE : 0xC0000001u;
}

extern "C" __declspec(dllexport) DWORD WINAPI ArcticDetach(HMODULE module) {
    if (!ArcticEntry(module, DLL_PROCESS_DETACH))
        return 0xC0000001u;
    // TRUE = safe to release. 0 = the image was leaked on purpose; the driver has
    // to skip the unmap or it frees live trampolines. With ARCTIC_SELF_UNMAP the
    // decision is applied here instead and the return value is informational.
    return gCanRelease.load(std::memory_order_acquire) ? TRUE : 0u;
}