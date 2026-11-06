#include "src/runtime/ModuleQuiescence.hpp"
#include <cstdio>
#include <cstring>

int main(int argc, char** argv) {
    if (argc != 2) return 1;
    const auto fixture = LoadLibraryA(argv[1]);
    if (!fixture) return 2;
    const auto start = reinterpret_cast<DWORD(*)()>(GetProcAddress(fixture, "StartWorker"));
    const auto drain = reinterpret_cast<BOOL(*)(DWORD, ModuleDrainDiagnostic*)>(GetProcAddress(fixture, "Drain"));
    const auto join = reinterpret_cast<BOOL(*)()>(GetProcAddress(fixture, "JoinWorker"));
    if (!start || !drain || !join) return 3;
    const auto workerId = start();
    if (!workerId) return 4;
    ModuleDrainDiagnostic blocked;
    const bool rejected = !drain(100, &blocked);
    // Reason strings belong to the DLL, so consume them before FreeLibrary.
    const bool identified = blocked.threadId == workerId &&
        std::strcmp(blocked.reason, "DLL frame remains") == 0 && blocked.instruction != 0;
    std::printf("Before join: rejected=%d identified=%d reason=%s thread=%lu depth=%lu\n",
        rejected, identified, blocked.reason, blocked.threadId, blocked.depth);
    if (!join()) return 5;
    ModuleDrainDiagnostic clear;
    const bool drained = drain(1000, &clear) != FALSE;
    std::printf("After join: drained=%d reason=%s (caller still inside fixture)\n", drained, clear.reason);
    const bool unloaded = FreeLibrary(fixture) != FALSE;
    return rejected && identified && drained && unloaded ? 0 : 6;
}
