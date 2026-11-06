#include <windows.h>
#include <cstdio>
int main(int argc, char** argv) {
    if (argc != 2) return 1;
    const auto module = LoadLibraryA(argv[1]);
    if (!module) return 2;
    const auto arm = reinterpret_cast<void(*)(HANDLE)>(GetProcAddress(module, "ArmStop"));
    if (!arm) return 3;
    const auto event = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (!event) return 5;
    arm(event);
    // Signal from host code after leaving the exported DLL call completely.
    SetEvent(event);
    // Do not hold an extra loader reference: the production worker owns release.
    const auto until = GetTickCount64() + 5000;
    while (GetTickCount64() < until) {
        if (!GetModuleHandleA("WorkerExitFixture.dll")) {
            std::puts("Production shutdown worker released DLL and exited successfully");
            CloseHandle(event);
            return 0;
        }
        Sleep(10);
    }
    std::puts("DLL remained loaded after successful runtime return");
    CloseHandle(event);
    return 4;
}
