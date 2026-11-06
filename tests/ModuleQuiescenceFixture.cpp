#include "src/runtime/ModuleQuiescence.hpp"

namespace {
HANDLE releaseWorker = nullptr;
HANDLE ready = nullptr;
HANDLE worker = nullptr;
HMODULE self = nullptr;
DWORD WINAPI Worker(void*) {
    SetEvent(ready);
    WaitForSingleObject(releaseWorker, INFINITE);
    return 0;
}
}
extern "C" __declspec(dllexport) DWORD StartWorker() {
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
        reinterpret_cast<LPCWSTR>(&StartWorker), &self);
    releaseWorker = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    ready = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (!releaseWorker || !ready) return 0;
    worker = CreateThread(nullptr, 0, Worker, nullptr, 0, nullptr);
    if (!worker || WaitForSingleObject(ready, 5000) != WAIT_OBJECT_0) return 0;
    return GetThreadId(worker);
}
extern "C" __declspec(dllexport) BOOL Drain(DWORD timeout, ModuleDrainDiagnostic* diagnostic) {
    return WaitForModuleCallbacks(self, timeout, diagnostic);
}
extern "C" __declspec(dllexport) BOOL JoinWorker() {
    SetEvent(releaseWorker);
    if (WaitForSingleObject(worker, 5000) != WAIT_OBJECT_0) return FALSE;
    CloseHandle(worker); CloseHandle(ready); CloseHandle(releaseWorker);
    worker = ready = releaseWorker = nullptr;
    return TRUE;
}
