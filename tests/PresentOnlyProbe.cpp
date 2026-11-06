// Diagnostic target only. No UI, input/window subclass, GSI, scans or game writes.
#include <windows.h>
#include <d3d11.h>
#include <dxgi.h>
#include <wrl/client.h>
#include <atomic>
#include <fstream>
#include <filesystem>
#include "third_party/minhook/include/MinHook.h"
#include "src/runtime/ModuleQuiescence.hpp"

std::atomic<bool> gArcticStopRequested{false};
namespace {
using Present = HRESULT(STDMETHODCALLTYPE*)(IDXGISwapChain*, UINT, UINT);
Present original = nullptr;
std::atomic<unsigned long long> calls{0};
HRESULT STDMETHODCALLTYPE Forward(IDXGISwapChain* chain, UINT sync, UINT flags) {
    calls.fetch_add(1, std::memory_order_relaxed);
    return original(chain, sync, flags);
}
void Report(const char* state, unsigned long long frames, ULONGLONG elapsed,
    const ModuleDrainDiagnostic& diagnostic = {}) {
    wchar_t temp[MAX_PATH]{};
    if (!GetTempPathW(MAX_PATH, temp)) return;
    std::ofstream out(std::filesystem::path(temp) / L"Arctic-present-probe.txt", std::ios::trunc);
    out << "Present-only probe: " << state << "\n"
        << "Present calls=" << frames << " elapsed_ms=" << elapsed
        << " rate=" << (elapsed ? 1000.0 * frames / elapsed : 0.0) << "\n"
        << "Drain: " << diagnostic.reason << " thread=" << diagnostic.threadId
        << " RIP=0x" << std::hex << diagnostic.instruction << std::dec << "\n"
        << "Press End in CS2 to stop. No menu or F10 handler is installed.\n";
}
}
extern "C" __declspec(dllexport) void Dx11Refl() {}
bool RunArcticInternal(HMODULE module) {
    using Microsoft::WRL::ComPtr;
    const wchar_t* name = L"ArcticPresentProbeWindow";
    WNDCLASSW cls{};
    cls.hInstance = module; cls.lpfnWndProc = DefWindowProcW; cls.lpszClassName = name;
    if (!RegisterClassW(&cls)) return false;
    const auto window = CreateWindowW(name, L"", WS_OVERLAPPEDWINDOW, 0, 0, 32, 32,
        nullptr, nullptr, module, nullptr);
    DXGI_SWAP_CHAIN_DESC desc{};
    desc.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.SampleDesc.Count = 1; desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    desc.BufferCount = 1; desc.OutputWindow = window; desc.Windowed = TRUE;
    ComPtr<IDXGISwapChain> chain;
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    const auto hr = window ? D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_HARDWARE,
        nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, &desc, chain.GetAddressOf(),
        device.GetAddressOf(), nullptr, context.GetAddressOf()) : E_FAIL;
    void* target = SUCCEEDED(hr) ? (*reinterpret_cast<void***>(chain.Get()))[8] : nullptr;
    context.Reset(); device.Reset(); chain.Reset();
    if (window) DestroyWindow(window);
    UnregisterClassW(name, module);
    if (!target || MH_Initialize() != MH_OK) { Report("probe setup failed", 0, 0);return false; }
    if (MH_CreateHook(target, reinterpret_cast<void*>(Forward), reinterpret_cast<void**>(&original)) != MH_OK) {
        MH_Uninitialize();Report("hook creation failed", 0, 0);return false;
    }
    if (MH_EnableHook(target) != MH_OK) {
        const auto disabled = MH_DisableHook(target);
        if (disabled != MH_OK && disabled != MH_ERROR_DISABLED) return true;
        ModuleDrainDiagnostic diagnostic;
        if (!WaitForModuleCallbacks(module, 10000, &diagnostic)) return true;
        return MH_Uninitialize() != MH_OK;
    }
    auto previous = GetTickCount64();
    while (!gArcticStopRequested.load()) {
        DWORD foregroundPid = 0;
        GetWindowThreadProcessId(GetForegroundWindow(), &foregroundPid);
        if (foregroundPid == GetCurrentProcessId() && (GetAsyncKeyState(VK_END) & 0x8000))
            gArcticStopRequested = true;
        const auto now = GetTickCount64();
        if (now - previous >= 1000) {
            Report("running", calls.exchange(0), now - previous);
            previous = now;
        }
        Sleep(20);
    }
    const auto disabled = MH_DisableHook(target);
    ModuleDrainDiagnostic diagnostic;
    const bool safe = (disabled == MH_OK || disabled == MH_ERROR_DISABLED) &&
        WaitForModuleCallbacks(module, 10000, &diagnostic);
    const bool stopped = safe && MH_Uninitialize() == MH_OK;
    Report(stopped ? "stopped safely" : "retained for safety", 0, 0, diagnostic);
    return !stopped; // Production DllMain pins on failure, atomically unloads on success.
}
