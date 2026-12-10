#include <dxgi1_2.h>
#include "src/visuals/esp/SoundEsp.hpp"

#include "src/misc/AutoAccept.hpp"
#include "src/misc/NativeUtilityEffects.hpp"
#include "src/menu/Watermark.h"
#include "src/menu/EspVisualStyle.hpp"
#include <windows.h>
#include <d3d11.h>
#include <dxgi.h>
#include <wrl/client.h>
#include <atomic>
#include <cstdio>
#include <filesystem>
#include <mutex>
#include "third_party/minhook/include/MinHook.h"
#include "imgui.h"
#include "imgui_internal.h"
#include "imgui_impl_win32.h"
#include "imgui_impl_dx11.h"
#include "src/menu/CArcticMenu.hpp"
#include "src/visuals/esp/EspOverlay.hpp"
#include "src/visuals/esp/Glow.h"
#include "src/visuals/esp/PlayerListState.hpp"
#include "src/settings/AppConfig.hpp"
#include "src/runtime/AppActions.hpp"
#include "src/legacy-host/WindowTracker.hpp"
#include "src/catalogue/Catalogue_Images_Dx11.h"
#include "src/runtime/SdlMenuInput.hpp"
#include "src/visuals/chams/Chams.hpp"
#include "src/skins/SkinRuntime.hpp"
#include <algorithm>
#include <cmath>
#include "src/visuals/environment/Sky.hpp"
#include "src/menu/Menu_State.hpp"
#include "src/misc/MiscRuntime.hpp"
#include "src/memory/RuntimeOffsets.hpp"
#include "src/movement/BunnyHop.hpp"
#include "src/visuals/environment/CameraRuntime.hpp"
#include "src/game-state/GsiServer.hpp"
#include "src/menu/Skin_Changer.h"
#include "src/resources/CsgoWeaponIcons.h"
#include "src/runtime/ModuleQuiescence.hpp"
#include "src/runtime/Performance.hpp"
#include "src/runtime/XorStr.hpp"
#include "src/runtime/HookMemory.h"
#include "src/resources/EmbeddedResource.h"
#include "src/resources/resource.h"
#include <fstream>
#include "src/catalogue/Catalogue_Data.h"
#include "src/rage/RageBot.hpp"

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND, UINT, WPARAM, LPARAM);
extern "C" void WINAPI ArcticLogText(const char* text);
extern "C" void WINAPI ArcticDiagStr(const char* text);
extern "C" void WINAPI ArcticCrashText(const char* text);
// Wide variant for paths: the asset root and each font file. Kept separate from
// ArcticLogText so the runtime does not have to narrow anything itself.
extern "C" void WINAPI ArcticLogPath(const char* label, const wchar_t* path);
// Hook registry, owned by the shim. Every MH_CreateHook site registers its
// target so removal is driven by what we actually created instead of by "is
// anything hooked right now". Without it a second removal pass answered
// MH_ERROR_NOT_CREATED and the shim read that as "still in use" and leaked.
extern "C" void WINAPI ArcticRegisterHook(void* target, void* trampoline);
extern "C" int WINAPI ArcticHookCount();
bool SaveInternalScreenshot(IDXGISwapChain*, ID3D11Device*, ID3D11DeviceContext*, std::wstring&);
std::atomic<bool> gArcticStopRequested{false};
namespace {
using Microsoft::WRL::ComPtr;

constexpr XorWArr<sizeof(L"client.dll") / sizeof(wchar_t), L'a'> kClientDllW{L"client.dll"};
constexpr XorWArr<sizeof(L"engine2.dll") / sizeof(wchar_t), L'b'> kEngineDllW{L"engine2.dll"};
constexpr XorWArr<sizeof(L"schemasystem.dll") / sizeof(wchar_t), L'c'> kSchemaDllW{L"schemasystem.dll"};
constexpr XorWArr<sizeof(L"Arctic-performance.txt") / sizeof(wchar_t), L'd'> kPerfFile{L"Arctic-performance.txt"};
constexpr XorWArr<sizeof(L"internal-stop.txt") / sizeof(wchar_t), L'e'> kStopFile{L"internal-stop.txt"};
constexpr XorWArr<sizeof(L"p%llx") / sizeof(wchar_t), L'f'> kClassFormat{L"p%llx"};
constexpr XorArr<sizeof("Fonts"), 'g'> kFontsDir{"Fonts"};
constexpr XorArr<sizeof("Ubuntu-Regular.ttf"), 'h'> kFontRegular{"Ubuntu-Regular.ttf"};
constexpr XorArr<sizeof("Ubuntu-Bold.ttf"), 'i'> kFontBold{"Ubuntu-Bold.ttf"};

template <class A> const char* Lit(const A& a) {
    static char buffer[sizeof(a.d)];
    Dec(a, buffer);
    return buffer;
}
template <class A> const wchar_t* LitW(const A& a) {
    static wchar_t buffer[sizeof(a.d) / sizeof(wchar_t)];
    Dec(a, buffer);
    return buffer;
}

using Present = HRESULT(STDMETHODCALLTYPE*)(IDXGISwapChain*, UINT, UINT);
using Resize = HRESULT(STDMETHODCALLTYPE*)(IDXGISwapChain*, UINT, UINT, UINT, DXGI_FORMAT, UINT);
Present originalPresent = nullptr;
Present realPresent = nullptr;
Resize originalResize = nullptr;
void* presentAddress = nullptr;
void* resizeAddress = nullptr;
bool presentFromVtable = false;
// The vtable slot is outside our image, so it has to be put back before the
// module can be released or the next frame jumps into freed code.
void** presentSlot = nullptr;
HMODULE moduleHandle = nullptr;
std::recursive_mutex renderMutex;
std::atomic<unsigned> runtimeState{0}; // starting, waiting, rendering, stopped, failed
std::atomic<unsigned> workerStage{0};
std::atomic<unsigned> frames{0};
std::atomic<unsigned> vertices{0};
std::atomic<int> requestedMenu{-1};
// Live detour frames on the two hot d3d11 detours. Removal waits for this to
// reach zero instead of betting a fixed sleep, so a thread parked inside a
// detour cannot return into a freed trampoline.
std::atomic<int> gDetourDepth{0};
IDXGISwapChain* activeChain = nullptr; // borrowed, no backbuffer lifetime extension
HWND gameWindow = nullptr;
WNDPROC oldWindowProc = nullptr;
ImGuiContext* menuContext = nullptr;
ComPtr<ID3D11Device> device;
ComPtr<ID3D11DeviceContext> context;
ComPtr<ID3D11RenderTargetView> target;
bool menuVisible = false;

// The scene DSV is only bound while the game renders, never at Present, so
// the glow pass has to record it from here.
using OMSetTargets = void(STDMETHODCALLTYPE*)(ID3D11DeviceContext*, UINT, ID3D11RenderTargetView* const*,
                                              ID3D11DepthStencilView*);
OMSetTargets originalOMSetTargets = nullptr;
OMSetTargets realOMSetTargets = nullptr;
void** omSlot = nullptr;

bool gTornDown = false;
// Set when the single teardown pass has finished. A second caller waits for it
// instead of re-running a half-destroyed path.
std::atomic<bool> gCleanupDone{false};
void STDMETHODCALLTYPE OnOMSetTargets(ID3D11DeviceContext* ctx, UINT count, ID3D11RenderTargetView* const* rtvs,
                                      ID3D11DepthStencilView* dsv) {
    gDetourDepth.fetch_add(1, std::memory_order_acq_rel);
    if (gTornDown || !originalOMSetTargets) {
        // The slot restore runs before removal, so only a thread already inside
        // the detour can get here with the trampoline pointer cleared.
        if (originalOMSetTargets)
            originalOMSetTargets(ctx, count, rtvs, dsv);
        else if (realOMSetTargets)
            realOMSetTargets(ctx, count, rtvs, dsv);
        gDetourDepth.fetch_sub(1, std::memory_order_acq_rel);
        return;
    }
    __try {
        glow::on_depth_bound(ctx, dsv);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    originalOMSetTargets(ctx, count, rtvs, dsv);
    gDetourDepth.fetch_sub(1, std::memory_order_acq_rel);
}

void InstallDepthHook() {
    if (omSlot || !context)
        return;
    auto* vt = *reinterpret_cast<void***>(context.Get());
    if (!vt || !vt[33] || vt[33] == reinterpret_cast<void*>(OnOMSetTargets))
        return;
    realOMSetTargets = reinterpret_cast<OMSetTargets>(vt[33]);
    if (MH_CreateHook(vt[33], reinterpret_cast<void*>(OnOMSetTargets),
                      reinterpret_cast<void**>(&originalOMSetTargets)) == MH_OK &&
        MH_EnableHook(vt[33]) == MH_OK) {
        omSlot = &vt[33];
        ArcticRegisterHook(vt[33], reinterpret_cast<void*>(originalOMSetTargets));
        ArcticLogText("hook: depth capture installed");
    } else
        ArcticLogText("hook: depth capture failed");
}

std::atomic<bool> g_loadoutUnlock{false};
using IsLoadoutEnabledFn = bool(__fastcall*)(void*);
IsLoadoutEnabledFn g_origLoadoutEnabled = nullptr;
void* g_loadoutAddr = nullptr;
bool __fastcall OnIsLoadoutEnabled(void* self) {
    if (g_loadoutUnlock.load(std::memory_order_relaxed))
        return true;
    return g_origLoadoutEnabled ? g_origLoadoutEnabled(self) : false;
}
void InstallLoadoutUnlock() {
    HMODULE client = GetModuleHandleW(L"client.dll");
    if (!client) {
        glow::engine::diag("loadout: no client.dll\n");
        return;
    }
    auto* base = reinterpret_cast<uint8_t*>(client);
    auto* nt = reinterpret_cast<IMAGE_NT_HEADERS*>(base + reinterpret_cast<IMAGE_DOS_HEADER*>(base)->e_lfanew);
    const size_t size = nt->OptionalHeader.SizeOfImage;
    const char* sig = "48 89 5C 24 ? 48 89 6C 24 ? 48 89 74 24 ? 57 48 83 EC ? 48 8B E9 48 8B 0D ? ? ? ? FF 50";
    uint8_t pat[40] = {};
    bool wild[40] = {};
    int len = 0;
    for (const char* p = sig; *p && len < 40;) {
        if (*p == 0x20) {
            ++p;
            continue;
        }
        if (*p == 0x3F) {
            pat[len] = 0;
            wild[len] = true;
            ++len;
            ++p;
            continue;
        }
        unsigned v = 0;
        for (int n = 0; n < 2 && *p; ++n) {
            const char c = *p++;
            v = v * 16 + (c <= 0x39 ? c - 0x30 : (c | 0x20) - 0x61 + 10);
        }
        pat[len] = uint8_t(v);
        wild[len] = false;
        ++len;
    }
    void* hit = nullptr;
    for (size_t b = 0; b + size_t(len) < size && !hit; ++b) {
        size_t k = 0;
        for (; k < size_t(len); ++k)
            if (!wild[k] && base[b + k] != pat[k])
                break;
        if (k == size_t(len))
            hit = base + b;
    }
    char buf[96];
    if (!hit) {
        glow::engine::diag("loadout: sig not found\n");
        return;
    }
    wsprintfA(buf, "loadout: found %X\n", (unsigned)(reinterpret_cast<uint8_t*>(hit) - base));
    glow::engine::diag(buf);
    const MH_STATUS loSt = MH_CreateHook(hit, reinterpret_cast<void*>(OnIsLoadoutEnabled),
                                         reinterpret_cast<void**>(&g_origLoadoutEnabled));
    ArcticLogText("loadout: created");
    if (loSt != MH_OK) {
        glow::engine::diag("loadout: create failed\n");
        return;
    }
    g_loadoutAddr = hit;
    ArcticLogText("loadout: registering");
    ArcticRegisterHook(hit, reinterpret_cast<void*>(g_origLoadoutEnabled));
    ArcticLogText("loadout: registered");
    MH_EnableHook(hit);
    ArcticLogText("loadout: enabled");
    glow::engine::diag("loadout: hooked\n");
}

// RemoveDepthHook was written but never called in Cleanup, so the context
// ComPtr could drop while the vtable slot still pointed at our detour. That
// is a delayed crash on unmap and on second injection.
void RemoveDepthHook() {
    if (!omSlot || !originalOMSetTargets)
        return;
    // The vtable slot is restored here; the MinHook record itself is removed by
    // the registry pass, which also restores the same original bytes.
    if (omSlot) {
        DWORD previous = 0;
        if (VirtualProtect(omSlot, sizeof(void*), PAGE_EXECUTE_READWRITE, &previous)) {
            if (realOMSetTargets)
                *omSlot = reinterpret_cast<void*>(realOMSetTargets);
            VirtualProtect(omSlot, sizeof(void*), previous, &previous);
        }
    }
    // omSlot only: a thread already inside the detour still needs the trampoline,
    // which stays valid until the registry removes the hook.
    omSlot = nullptr;
}
bool win32Ready = false, dxReady = false, texturesReady = false;
bool windowCallbackRetained = false;
std::atomic<bool> menuShown{false};
std::atomic<bool> saveOnClose{false};
bool lastScreenshot = false;
bool stopBegun = false;
std::string screenshotStatus;

struct ContextScope {
    ImGuiContext* previous = ImGui::GetCurrentContext();
    explicit ContextScope(ImGuiContext* current) {
        ImGui::SetCurrentContext(current);
    }
    ~ContextScope() {
        ImGui::SetCurrentContext(previous);
    }
};
bool HasGameFocus() {
    DWORD foregroundPid = 0;
    const auto foreground = GetForegroundWindow();
    if (foreground)
        GetWindowThreadProcessId(foreground, &foregroundPid);
    return foregroundPid == GetCurrentProcessId();
}
int CaptureException(EXCEPTION_POINTERS* ep) {
    const auto& record = *ep->ExceptionRecord;
    char buf[224];
    if (record.ExceptionCode == EXCEPTION_ACCESS_VIOLATION && record.NumberParameters >= 2) {
        _snprintf_s(buf, sizeof buf, _TRUNCATE,
                    "runtime: access violation rip=%p operation=%llu address=%p rsp=%p menu=%d tab=%d stage=%u",
                    record.ExceptionAddress, static_cast<unsigned long long>(record.ExceptionInformation[0]),
                    reinterpret_cast<void*>(record.ExceptionInformation[1]),
                    reinterpret_cast<void*>(ep->ContextRecord->Rsp), menuVisible ? 1 : 0, arctic_menu::activeTab,
                    workerStage.load());
    } else {
        _snprintf_s(buf, sizeof buf, _TRUNCATE, "runtime: exception code=0x%08lX rip=%p rsp=%p menu=%d tab=%d stage=%u",
                    record.ExceptionCode, record.ExceptionAddress, reinterpret_cast<void*>(ep->ContextRecord->Rsp),
                    menuVisible ? 1 : 0, arctic_menu::activeTab, workerStage.load());
    }
    ArcticLogText(buf);
    ArcticCrashText(buf); // always-on copy: survives with ARCTIC_LOG off
    if (record.ExceptionCode == 0xE06D7363 && record.NumberParameters >= 2) {
        // MSVC C++ throw: ExceptionInformation[1] is the thrown object, and a
        // std::exception keeps its what() pointer right behind the vtable.
        const auto* object = reinterpret_cast<const std::uintptr_t*>(record.ExceptionInformation[1]);
        const char* message = object ? reinterpret_cast<const char*>(object[1]) : nullptr;
        if (message) {
            char text[200]{};
            for (int i = 0; i < 199 && message[i]; ++i)
                text[i] = message[i];
            if (text[0])
                ArcticLogText(text);
        }
    }
    // The exception context is still live inside the filter, so the faulting
    // frame can be read straight off RSP. RtlCaptureStackBackTrace would start
    // from this filter's own frame and depends on the unwind tables resolving
    // under a manual map; raw qwords are enough to fix up with `ln`.
    const auto* stack = reinterpret_cast<const uintptr_t*>(ep->ContextRecord->Rsp);
    char line[400];
    int used = _snprintf_s(line, sizeof line, _TRUNCATE, "runtime: bt");
    if (used > 0) {
        for (unsigned i = 0; i < 20 && used + 20 < static_cast<int>(sizeof line); ++i) {
            const int wrote =
                _snprintf_s(line + used, sizeof line - used, _TRUNCATE, " %p", reinterpret_cast<void*>(stack[i]));
            if (wrote <= 0)
                break;
            used += wrote;
        }
        ArcticLogText(line);
    }
    return EXCEPTION_EXECUTE_HANDLER;
}
__declspec(noinline) LRESULT CALLBACK WindowProcInner(HWND window, UINT msg, WPARAM wp, LPARAM lp) {
    try {
        if (!menuContext) {
            const auto fw = oldWindowProc;
            return fw ? CallWindowProcW(fw, window, msg, wp, lp) : DefWindowProcW(window, msg, wp, lp);
        }
        runtime_perf::Scope messageTimer(runtime_perf::WindowMessages);
        // SDL mouse-mode changes may synchronize with rendering. Never perform
        // them while holding the lock needed by Present.
        if (msg != WM_INPUT && menu_input::HandleMessage(msg))
            return 0;
        WNDPROC forward = nullptr;
        bool consume = false;
        {
            std::lock_guard<std::recursive_mutex> lock(renderMutex);
            forward = oldWindowProc;
            // WM_INPUT must always reach DefWindowProc so raw-input registration is
            // cleaned up, so the SDL menu layer is not allowed to swallow it.
            if (menuContext && win32Ready && !gArcticStopRequested.load() && !runtime_diagnostics::Bypassed()) {
                ContextScope current(menuContext);
                ImGui_ImplWin32_WndProcHandler(window, msg, wp, lp);
                if (menuVisible) {
                    consume = (msg >= WM_MOUSEFIRST && msg <= WM_MOUSELAST) ||
                              (msg >= WM_KEYFIRST && msg <= WM_KEYLAST && wp != VK_INSERT);
                    if (msg == WM_INPUT)
                        return DefWindowProcW(window, msg, wp, lp);
                }
            }
        }
        if (consume)
            return 0;
        return forward ? CallWindowProcW(forward, window, msg, wp, lp) : DefWindowProcW(window, msg, wp, lp);
    } catch (const std::exception& e) {
        char buf[320];
        _snprintf_s(buf, sizeof buf, _TRUNCATE, "wnd: cxx msg=0x%X %s", msg, e.what());
        ArcticLogText(buf);
        ArcticCrashText(buf); // always-on copy: survives with ARCTIC_LOG off
    } catch (...) {
        ArcticLogText("wnd: cxx unknown");
    }
    return DefWindowProcW(window, msg, wp, lp);
}

// The window thread has no handler either. Anything that faults here takes
// the process down with no record, so capture the address and fall back.
LRESULT CALLBACK WindowProc(HWND window, UINT msg, WPARAM wp, LPARAM lp) {
    __try {
        return WindowProcInner(window, msg, wp, lp);
    } __except (CaptureException(GetExceptionInformation())) {
    }
    return DefWindowProcW(window, msg, wp, lp);
}
void Cleanup() {
    if (gTornDown) {
        // Another thread owns the teardown (the render thread owns it on the stop
        // path). Wait for it rather than repeating glow/chams/overlay shutdown on
        // state that is already gone, and so the caller does not race its tail.
        for (int i = 0; i < 250 && !gCleanupDone.load(std::memory_order_acquire); ++i)
            Sleep(20);
        return;
    }
    gTornDown = true;
    // Both vtable detours go first, before the ComPtrs drop: the slot would
    // otherwise point at our detour while the object dies.
    if (g_loadoutAddr) {
        // Disable only. The MinHook record is removed by the registry pass, so a
        // raw MH_RemoveHook here would leave the registry holding a target that
        // is already gone and turn the removal result into NOT_CREATED.
        MH_DisableHook(g_loadoutAddr);
        g_loadoutAddr = nullptr;
    }
    RemoveDepthHook();
    glow::engine::stopTicker();
    if (presentSlot && realPresent) {
        DWORD previousProtect = 0;
        if (VirtualProtect(presentSlot, sizeof(void*), PAGE_EXECUTE_READWRITE, &previousProtect)) {
            *presentSlot = reinterpret_cast<void*>(realPresent);
            VirtualProtect(presentSlot, sizeof(void*), previousProtect, &previousProtect);
        } else
            ArcticLogText("cleanup: vtable restore failed");
        presentSlot = nullptr;
        presentFromVtable = false;
        ArcticLogText("cleanup: present restored");
    }
    if (gameWindow && oldWindowProc && IsWindow(gameWindow)) {
        const auto current = GetWindowLongPtrW(gameWindow, GWLP_WNDPROC);
        if (current == reinterpret_cast<LONG_PTR>(WindowProc)) {
            if (!SetWindowLongPtrW(gameWindow, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(oldWindowProc)))
                windowCallbackRetained = true;
        } else if (current != reinterpret_cast<LONG_PTR>(oldWindowProc))
            windowCallbackRetained = true;
    }
    // Keep the forwarding address valid until already-dispatched calls drain.
    bunny_hop::SetContext(nullptr, false, true);
    camera_runtime::SetOptions(false, 90.f, false);
    misc_runtime::Reset();
    glow::shutdown();
    esp_overlay::Shutdown();
    chams::Clear();
    if (menuContext) {
        ImGuiContext* const retiring = menuContext;
        ImGuiContext* const previous = ImGui::GetCurrentContext();
        ImGui::SetCurrentContext(retiring);
        if (texturesReady)
            catalogue_images::ShutdownDX11();
        // Backend user data is authoritative, including partial initialization.
        if (ImGui::GetIO().BackendRendererUserData)
            ImGui_ImplDX11_Shutdown();
        if (ImGui::GetIO().BackendPlatformUserData)
            ImGui_ImplWin32_Shutdown();
        csgo_icons::Reset();
        ImGui::DestroyContext(retiring);
        menuContext = nullptr;
        ImGui::SetCurrentContext(previous == retiring ? nullptr : previous);
    }
    texturesReady = dxReady = win32Ready = false;
    target.Reset();
    context.Reset();
    device.Reset();
    activeChain = nullptr;
    menuVisible = false;
    gCleanupDone.store(true, std::memory_order_release);
}
bool Initialize(IDXGISwapChain* chain, HWND window) {
    ArcticCrashText("iso6: init enter");
    ArcticCrashText("iso5: Initialize entered");
    if (FAILED(chain->GetDevice(IID_PPV_ARGS(device.GetAddressOf())))) {
        ArcticLogText("init: GetDevice failed");
        return false;
    }
    device->GetImmediateContext(context.GetAddressOf());
    ArcticCrashText("iso6: got ctx");
    ArcticCrashText("iso5: got device");
    glow::set_accent(arctic_theme::Accent());
    if (!glow::init(device.Get(), chain))
        ArcticLogText("init: glow unavailable");
    ArcticCrashText("iso6: pre depth");
    InstallDepthHook();
    {
        const int hs = 0; // glow::engine::installHook(); // isolation test
        char hb[64];
        wsprintfA(hb, "glow: installHook -> %d\n", hs);
        glow::engine::diag(hb);
    }
    ArcticCrashText("iso6: pre loadout");
    // InstallLoadoutUnlock(); // isolation test
    ArcticLogText("init: loadout done");
    ArcticCrashText("iso6: pre imgui");
    gameWindow = window;
    ArcticLogText("init: window set");
    auto previous = ImGui::GetCurrentContext();
    ArcticLogText("init: creating ctx");
    menuContext = ImGui::CreateContext();
    ArcticCrashText("iso6: ctx created");
    ArcticLogText("init: ctx created");
    ImGui::SetCurrentContext(previous);
    ContextScope current(menuContext);
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_NoMouseCursorChange;

    // GetModuleFileNameW only resolves a loader-registered module. Under a manual
    // map the handle is just a base, so fall back to the host executable's folder
    // instead of failing the whole initialise and retrying every frame.
    wchar_t path[1024]{};
    std::filesystem::path root;
    const auto length = GetModuleFileNameW(moduleHandle, path, 1024);
    ArcticLogText("init: resolving root");
    if (length && length < 1024) {
        root = std::filesystem::path(path).parent_path();
        ArcticLogPath("init: module dir", root.c_str());
    } else {
        ArcticLogText("init: module path unavailable, using exe dir");
        if (GetModuleFileNameW(nullptr, path, 1024)) {
            root = std::filesystem::path(path).parent_path();
            ArcticLogPath("init: exe dir", root.c_str());
        } else {
            ArcticLogText("init: exe path unavailable too, root empty");
        }
    }

    // One root is a guess, and a guess that is wrong is indistinguishable from a
    // missing file. Build a candidate list from the root and every parent above
    // it and let the font probe decide; whichever base works becomes the asset
    // root, so the catalogue follows the same directory.
    std::vector<std::filesystem::path> roots;
    {
        auto probe = root;
        for (int i = 0; i < 5 && !probe.empty(); ++i) {
            roots.push_back(probe);
            if (!probe.has_parent_path())
                break;
            const auto parent = probe.parent_path();
            if (parent == probe)
                break;
            probe = parent;
        }
    }
    ArcticLogText("init: probing roots");

    auto loadFont = [&](const char* name, float size) -> ImFont* {
        for (const auto& base : roots) {
            auto font = base / Lit(kFontsDir) / name;
            ArcticLogPath("init: font try", font.c_str());
            std::error_code error;
            if (!std::filesystem::exists(font, error) || error)
                continue;
            // Hold the narrow form once: an empty path yields an empty string,
            // and the TTF loader measures whatever pointer it is handed.
            const std::string fontText = font.string();
            if (fontText.empty())
                continue;
            if (auto* loaded = io.Fonts->AddFontFromFileTTF(fontText.c_str(), size)) {
                ArcticLogPath("init: font ok", font.c_str());
                root = base; // first hit wins for every later load
                return loaded;
            }
            ArcticLogPath("init: font exists but load failed", font.c_str());
        }
        ArcticLogText("init: font MISSING in every root");
        return nullptr;
    };
    auto regular = loadFont(Lit(kFontRegular), 18.f);
    auto bold = loadFont(Lit(kFontBold), 20.f);
    esp_style::mediumFont = loadFont("BarlowSemiCondensed-Medium.ttf", 20.f);
    esp_style::semiBoldFont = loadFont("BarlowSemiCondensed-SemiBold.ttf", 20.f);

    // Set after the fonts, because loadFont may have corrected the root.
    ArcticLogPath("init: root", root.c_str());
    const std::string rootText = root.string();
    if (!rootText.empty())
        catalogue_images::SetAssetRoot(rootText.c_str());
    if (!rootText.empty())
        cs2_catalogue::SetDirectory(rootText + "/catalogue");
    else
        ArcticLogText("init: root empty, asset root unchanged");

    if (!regular)
        ArcticLogText("init: regular font missing, using default");
    ConfigureArcticMenuFonts(regular ? regular : io.Fonts->AddFontDefault(), bold);
    if (!csgo_icons::LoadFromResource(moduleHandle))
        ArcticLogText("init: weapon icon font unavailable");
    win32Ready = ImGui_ImplWin32_Init(window);
    if (!win32Ready) {
        ArcticLogText("init: win32 backend failed");
        Cleanup();
        return false;
    }
    dxReady = ImGui_ImplDX11_Init(device.Get(), context.Get());
    if (!dxReady) {
        ArcticLogText("init: dx11 backend failed");
        Cleanup();
        return false;
    }
    texturesReady = catalogue_images::InitializeDX11(device.Get(), rootText.empty() ? nullptr : rootText.c_str());
    // Not fatal: a menu with blank catalogue icons beats no menu at all.
    if (!texturesReady)
        ArcticLogText("init: catalogue textures unavailable");
    SetLastError(0);
    oldWindowProc =
        reinterpret_cast<WNDPROC>(SetWindowLongPtrW(window, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(WindowProc)));
    if (!oldWindowProc) {
        ArcticLogText("init: subclass failed");
        Cleanup();
        return false;
    }
    activeChain = chain;
    menuVisible = true;
    runtimeState = 2;
    ArcticCrashText("iso6: init ok");
    ArcticLogText("init: ok");
    return true;
}
// `focused` is computed once per Present by the caller; re-deriving it here
// cost two more foreground-window syscalls every frame.
void Draw(IDXGISwapChain* chain, bool focused) {
    runtime_perf::Scope frameTimer(runtime_perf::Draw);
    if (!menuContext || !dxReady || !win32Ready || !device || !context) {
        ArcticCrashText("iso6: draw incomplete");
        gArcticStopRequested = true;
        return;
    }
    ContextScope current(menuContext);
    if (!ImGui::GetIO().BackendRendererUserData || !ImGui::GetIO().BackendPlatformUserData) {
        ArcticCrashText("iso6: draw no backend");
        gArcticStopRequested = true;
        return;
    }
    // Flip-model swapchains rotate the back buffer every frame, so the view has
    // to be rebuilt against the current one instead of cached once.
    target.Reset();
    {
        ComPtr<ID3D11Texture2D> buffer;
        if (FAILED(chain->GetBuffer(0, IID_PPV_ARGS(buffer.GetAddressOf()))) ||
            FAILED(device->CreateRenderTargetView(buffer.Get(), nullptr, target.GetAddressOf())))
            return;
    }
    const int show = requestedMenu.exchange(-1);
    if (show >= 0)
        menuVisible = show != 0;
    if (focused)
        ++runtime_perf::foregroundFrames;
    else
        ++runtime_perf::backgroundFrames;
    menuShown.store(menuVisible, std::memory_order_relaxed);
    if (saveOnClose.exchange(false))
        SaveConfig();
    menu_input::Request(gameWindow, menuVisible && focused);
    if (menuVisible && focused)
        ClipCursor(nullptr);
    ImGui::GetIO().MouseDrawCursor = menuVisible && focused;
    ImGui_ImplDX11_NewFrame();
    ImGui_ImplWin32_NewFrame();
    ImGui::NewFrame();

    if (arctic_menu::nightModeEnabled && !gArcticStopRequested.load()) {
        const auto* viewport = ImGui::GetMainViewport();
        const float exposure = std::clamp(arctic_menu::nightExposure, .05f, .8f);
        const ImU32 shade = ImGui::ColorConvertFloat4ToU32({0.f, 0.f, 0.f, 1.f - std::sqrt(exposure)});
        ImGui::GetBackgroundDrawList()->AddRectFilled(
            viewport->Pos, {viewport->Pos.x + viewport->Size.x, viewport->Pos.y + viewport->Size.y}, shade);
    }
    glow::new_frame();
    if (arctic_menu::miscShowWatermark)
        base_ui::RenderWatermark(arctic_menu::miscShowFps, arctic_theme::Accent(), arctic_theme::rgbEnabled,
                                 arctic_menu::miscShowClock);
    if (menuVisible) {
        // A null here would fault on the call rather than inside the tab body,
        // and the log would then point at Draw instead of the real culprit.
        if (auto* menu = GetArcticMenu())
            runtime_perf::Measure(runtime_perf::Menu, [&] { menu->OnRenderMenu(&menuVisible); });
        else
            ArcticLogText("draw: menu object null");
    }
    // Explicitly clear roster polling when the menu is hidden.
    player_list::SetPageVisible(menuVisible && arctic_menu::activeTab == 6);
    sound_esp::Configure(base_ui::GetLiveSoundSettings());
    const auto misc = base_ui::GetLiveMiscSettings();
    sound_esp::ConfigureHitEvents(misc.hitSound || misc.logHits);
    sound_esp::ConfigureSmokeEvents(base_ui::GrenadePredictionEnabled());
    native_utilities::Configure(misc.preserveKillfeed && !gArcticStopRequested.load(),
                                misc.dynamicLight && !gArcticStopRequested.load());
    Gsi().EnableRadar(misc.browserRadar && !gArcticStopRequested.load());
    auto_accept::Configure(misc.autoAccept && !gArcticStopRequested.load());
    const bool active = focused && !gArcticStopRequested.load();
    bunny_hop::SetContext(gameWindow, misc.bunnyHop && !gArcticStopRequested.load(), menuVisible || !focused,
                          misc.airStrafe && !gArcticStopRequested.load());
    static bool camKeyHeld = false, camInvert = false, scopeKeyHeld = false;
    {
        const int camCode = camera_runtime::ToggleKey();
        const bool camNow = camCode && (GetAsyncKeyState(camCode) & 0x8000) != 0;
        if (camNow && !camKeyHeld)
            camInvert = !camInvert;
        camKeyHeld = camNow;
    }
    {
        const int scCode = camera_runtime::ScopeKey();
        const bool scNow = scCode && (GetAsyncKeyState(scCode) & 0x8000) != 0;
        if (scNow && !scopeKeyHeld)
            camera_runtime::SetOverrideScope(!camera_runtime::OverrideScope());
        scopeKeyHeld = scNow;
    }
    camera_runtime::SetOptions(active && misc.fovEnabled, misc.cameraFov, active && (misc.thirdPerson != camInvert));

    // Rage is NOT ticked here. It polls GetAsyncKeyState and walks the entity
    // list - worker-loop work, not 300 fps present work - and running it on the
    // render thread raced OnResize's target.Reset(). It now runs in WorkerBody
    // next to bunny_hop and camera_runtime.

    g_loadoutUnlock.store(misc.unlockLoadout && !gArcticStopRequested.load(), std::memory_order_relaxed);
    if (!gArcticStopRequested.load())
        runtime_perf::Measure(runtime_perf::Misc, [&] { misc_runtime::Update(gameWindow, menuVisible); });
    sky::Tick(arctic_menu::skyboxEnabled && !gArcticStopRequested.load());
    if (arctic_menu::skyboxEnabled) {
        char sb[192];
        wsprintfA(sb, "sky: %s\n", sky::Status());
        glow::engine::diag(sb);
    }
    if (base_ui::GrenadePredictionEnabled()) {
        char tb[256];
        wsprintfA(tb, "traj: %s\n", esp_overlay::TrajectoryStatus().c_str());
        glow::engine::diag(tb);
    }
    runtime_perf::Measure(runtime_perf::Esp, [&] { esp_overlay::Render(gameWindow); });

    const bool inputBlocked = menuVisible || !focused || gArcticStopRequested.load();
    rage::SetInputAllowed(!inputBlocked);
    runtime_perf::Measure(runtime_perf::Trigger, [&] { esp_overlay::UpdateTrigger(gameWindow, inputBlocked); });
    runtime_perf::Measure(runtime_perf::Aim, [&] { esp_overlay::UpdateAim(gameWindow, inputBlocked); });
    if (!inputBlocked)
        esp_overlay::DrawRecoilVisual(gameWindow);
    runtime_perf::Measure(runtime_perf::Chams, [] { chams::Update(); });
    {
        static unsigned cf = 0;
        if ((++cf % 90) == 0) {
            char cb[320];
            wsprintfA(cb, "chams: %s\n", chams::Status());
            glow::engine::diag(cb);
        }
    }
    skin_runtime::BindCallbacks();
    runtime_perf::Measure(runtime_perf::SkinSync, [] { skin_changer::SyncLiveSelections(); });
    ImGui::Render();
    vertices = static_cast<unsigned>(ImGui::GetDrawData()->TotalVtxCount);
    // ImGui backs up shaders and pipeline state, but neither output attachments
    // nor the viewport, so both are preserved here.
    ID3D11RenderTargetView* oldTargets[D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT]{};
    ID3D11DepthStencilView* oldDepth = nullptr;
    context->OMGetRenderTargets(D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT, oldTargets, &oldDepth);
    D3D11_VIEWPORT oldViewport{};
    UINT viewportCount = 1;
    context->RSGetViewports(&viewportCount, &oldViewport);
    // The bundled ImGui backend clears these three shader stages but does not
    // restore them. Preserve them here as well as its normal pipeline backup.
    ComPtr<ID3D11HullShader> hs;
    ComPtr<ID3D11DomainShader> ds;
    ComPtr<ID3D11ComputeShader> cs;
    ID3D11ClassInstance *hsInstances[256]{}, *dsInstances[256]{}, *csInstances[256]{};
    UINT hsCount = 256, dsCount = 256, csCount = 256;
    context->HSGetShader(hs.GetAddressOf(), hsInstances, &hsCount);
    context->DSGetShader(ds.GetAddressOf(), dsInstances, &dsCount);
    context->CSGetShader(cs.GetAddressOf(), csInstances, &csCount);
    auto output = target.Get();
    context->OMSetRenderTargets(1, &output, nullptr);
    glow::draw(context.Get(), chain);
    // glow draws its own pass and does not restore the output merge stage.
    context->OMSetRenderTargets(1, &output, nullptr);

    ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
    context->HSSetShader(hs.Get(), hsInstances, hsCount);
    context->DSSetShader(ds.Get(), dsInstances, dsCount);
    context->CSSetShader(cs.Get(), csInstances, csCount);
    for (UINT i = 0; i < hsCount; ++i)
        if (hsInstances[i])
            hsInstances[i]->Release();
    for (UINT i = 0; i < dsCount; ++i)
        if (dsInstances[i])
            dsInstances[i]->Release();
    for (UINT i = 0; i < csCount; ++i)
        if (csInstances[i])
            csInstances[i]->Release();
    if (viewportCount)
        context->RSSetViewports(1, &oldViewport);
    context->OMSetRenderTargets(D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT, oldTargets, oldDepth);
    for (auto item : oldTargets)
        if (item)
            item->Release();
    if (oldDepth)
        oldDepth->Release();
    const bool screenshot = (GetAsyncKeyState(VK_F9) & 0x8000) != 0;
    if (focused && menuVisible && screenshot && !lastScreenshot) {
        std::wstring saved;
        screenshotStatus = SaveInternalScreenshot(chain, device.Get(), context.Get(), saved)
                               ? "Screenshot saved"
                               : "Screenshot failed or backbuffer format unsupported";
    }
    lastScreenshot = screenshot;
    ++frames;
    if (ExitRequested())
        gArcticStopRequested = true;
}
// The render thread has no handler of its own: try/catch only catches C++
// exceptions, so an access violation in the menu takes the whole process
// down with no record. Guard it and log the fault address instead.
// C++ exceptions are separate from access violations and carry a message.
// Split so the try/catch does not force C2712 on the __try wrapper.
// noinline: inlined into the __try wrapper the C++ handler gets lost and the
// catch never runs, so destructors are skipped and mutexes stay locked.
__declspec(noinline) void DrawInner(IDXGISwapChain* chain, HWND window, bool focused) {
    try {
        if (gTornDown)
            return;
        if (!menuContext && !Initialize(chain, window))
            return;
        Draw(chain, focused);
    } catch (const std::exception& e) {
        char buf[320];
        _snprintf_s(buf, sizeof buf, _TRUNCATE, "present: cxx %s", e.what());
        ArcticLogText(buf);
        ArcticCrashText(buf); // always-on copy: survives with ARCTIC_LOG off
        gArcticStopRequested = true;
    } catch (...) {
        ArcticLogText("present: cxx unknown");
        gArcticStopRequested = true;
    }
}
// RAII context binding must live outside an SEH function: MSVC rejects
// C++ object unwinding within the same function as __try/__except (C2712).
__declspec(noinline) void EndFaultedImGuiFrame() {
    if (!menuContext)
        return;
    ContextScope current(menuContext);
    if (ImGui::GetCurrentContext() && ImGui::GetCurrentContext()->WithinFrameScope)
        ImGui::EndFrame();
}
bool GuardedDraw(IDXGISwapChain* chain, HWND window, bool focused) {
    __try {
        DrawInner(chain, window, focused);
        return true;
    } __except (CaptureException(GetExceptionInformation())) {
        // Close the interrupted ImGui frame without mixing RAII and SEH.
        EndFaultedImGuiFrame();
        return false;
    }
}
static thread_local bool gPresentCalled = false;
static HRESULT STDMETHODCALLTYPE OnPresentInner(IDXGISwapChain* chain, UINT sync, UINT flags);

__declspec(noinline) void PresentFrameBody(IDXGISwapChain* chain, HWND window, bool focused, UINT flags) {
    std::unique_lock<std::recursive_mutex> lock(renderMutex, std::defer_lock);
    try {
        runtime_perf::Measure(runtime_perf::PresentLock, [&] { lock.lock(); });
        if (gArcticStopRequested.load()) {
            // Save once, then wait for the SDL input layer to release before
            // tearing down ImGui and COM state on this thread.
            if (!stopBegun) {
                stopBegun = true;
                // Issue the SDL release first, then leave the config write to
                // the worker: a slow disk must not stall Present under renderMutex.
                menu_input::Request(gameWindow, false);
            }
            if (menu_input::Released()) {
                if (menuContext)
                    Cleanup();
                runtimeState = 3;
            }
        } else if (runtime_diagnostics::Bypassed()) {
            menu_input::Request(gameWindow, false);
            if (focused)
                ++runtime_perf::foregroundFrames;
            else
                ++runtime_perf::backgroundFrames;
        } else if (!(flags & DXGI_PRESENT_TEST)) {
            // The swapchain description is only needed until the chain is
            // identified; GetDesc is a COM call, so it leaves the steady path.
            if (activeChain == chain) {
                GuardedDraw(chain, gameWindow, focused);
            } else if (!activeChain) {
                DXGI_SWAP_CHAIN_DESC desc{};
                if (SUCCEEDED(chain->GetDesc(&desc)) && desc.OutputWindow && desc.OutputWindow == LocateGame()) {
                    GuardedDraw(chain, desc.OutputWindow, focused);
                }
            }
        }
    } catch (...) {
        gArcticStopRequested = true;
        runtimeState = 4;
    }
}

__declspec(noinline) void PresentFrameWork(IDXGISwapChain* chain, HWND window, bool focused, UINT flags) {
    __try {
        PresentFrameBody(chain, window, focused, flags);
    } __except (CaptureException(GetExceptionInformation())) {
        ArcticCrashText("iso6: frame fault");
    }
}

static bool gUsingPresent1 = false;
using Present1Fn = HRESULT(STDMETHODCALLTYPE*)(IDXGISwapChain*, UINT, UINT, const DXGI_PRESENT_PARAMETERS*);
static Present1Fn originalPresent1 = nullptr;

HRESULT STDMETHODCALLTYPE OnPresent1(IDXGISwapChain* chain, UINT sync, UINT flags,
                                     const DXGI_PRESENT_PARAMETERS* params) {
    if (!originalPresent1)
        return E_FAIL;
    __try {
        PresentFrameWork(chain, gameWindow, GetForegroundWindow() == gameWindow, flags);
    } __except (CaptureException(GetExceptionInformation())) {
    }
    return originalPresent1(chain, sync, flags, params);
}
HRESULT STDMETHODCALLTYPE OnPresent(IDXGISwapChain* chain, UINT sync, UINT flags) {
    gPresentCalled = false;
    __try {
        return OnPresentInner(chain, sync, flags);
    } __except (CaptureException(GetExceptionInformation())) {
        return gPresentCalled ? S_OK : originalPresent(chain, sync, flags);
    }
}
static HRESULT STDMETHODCALLTYPE OnPresentInner(IDXGISwapChain* chain, UINT sync, UINT flags) {
    gDetourDepth.fetch_add(1, std::memory_order_acq_rel);
    static bool firstPresent = false;
    if (gTornDown) {
        gDetourDepth.fetch_sub(1, std::memory_order_acq_rel);
        return originalPresent(chain, sync, flags);
    }
    if (!firstPresent) {
        firstPresent = true;
        ArcticLogText("present: first frame");
    }
    runtime_perf::Scope presentTimer(runtime_perf::PresentHook);
    runtime_perf::presentSync = sync;
    runtime_perf::presentFlags = flags;
    static std::atomic<long long> previousPresent{0};
    const auto now =
        std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch())
            .count();
    const auto previous = previousPresent.exchange(now);
    if (previous && now > previous)
        runtime_perf::Record(runtime_perf::FrameInterval, static_cast<unsigned long long>(now - previous));
    static std::atomic<bool> lastF10{false};
    const bool focused = HasGameFocus();
    const bool f10 = focused && (GetAsyncKeyState(VK_F10) & 0x8000) != 0;
    if (f10 && !lastF10.exchange(f10)) {
        runtime_diagnostics::bypass = !runtime_diagnostics::Bypassed();
        if (runtime_diagnostics::Bypassed())
            bunny_hop::SetContext(nullptr, false, true);
    } else if (!f10)
        lastF10 = false;
    PresentFrameWork(chain, gameWindow, focused, flags);
    // Never hold our UI lock while Present waits on the game's message thread.
    gPresentCalled = true;
    const HRESULT result =
        runtime_perf::Measure(runtime_perf::GamePresent, [&] { return originalPresent(chain, sync, flags); });
    if (result == DXGI_ERROR_DEVICE_REMOVED || result == DXGI_ERROR_DEVICE_RESET) {
        std::lock_guard<std::recursive_mutex> lock(renderMutex);
        if (chain == activeChain) {
            menu_input::Request(gameWindow, false);
            if (menu_input::Released()) {
                Cleanup();
                runtimeState = gArcticStopRequested.load() ? 3 : 1;
            }
        }
    }
    gDetourDepth.fetch_sub(1, std::memory_order_acq_rel);
    return result;
}
static void InstallPresentFromChain(IDXGISwapChain* chain) {
    if (!presentFromVtable && chain) {
        auto* vt = *reinterpret_cast<void***>(chain);
        if (vt && vt[8])
            realPresent = reinterpret_cast<Present>(vt[8]);
        if (vt && vt[8] && vt[8] != reinterpret_cast<void*>(OnPresent) &&
            MH_CreateHook(vt[8], reinterpret_cast<void*>(OnPresent), reinterpret_cast<void**>(&originalPresent)) ==
                MH_OK &&
            MH_EnableHook(vt[8]) == MH_OK) {
            presentSlot = &vt[8];
            presentFromVtable = true;
            ArcticRegisterHook(vt[8], reinterpret_cast<void*>(originalPresent));
            MH_DisableHook(presentAddress);
            ArcticLogText("resize: present hooked from vtable");
        } else
            ArcticLogText("resize: vtable present hook failed");
    }
}

static HRESULT STDMETHODCALLTYPE OnResizeInner(IDXGISwapChain* chain, UINT count, UINT width, UINT height, DXGI_FORMAT format, UINT flags);

HRESULT STDMETHODCALLTYPE OnResize(IDXGISwapChain* chain, UINT count, UINT width, UINT height, DXGI_FORMAT format, UINT flags) {
    __try {
        return OnResizeInner(chain, count, width, height, format, flags);
    } __except (CaptureException(GetExceptionInformation())) {
        ArcticCrashText("iso6: resize fault");
        return originalResize(chain, count, width, height, format, flags);
    }
}
static HRESULT STDMETHODCALLTYPE OnResizeInner(IDXGISwapChain* chain, UINT count, UINT width, UINT height, DXGI_FORMAT format,
                                          UINT flags) {
    ArcticCrashText("iso6: resize enter");
    ArcticLogText("resize: entered");
    ArcticCrashText("iso5: OnResize entered");
    if (gTornDown)
        return originalResize(chain, count, width, height, format, flags);
    std::lock_guard<std::recursive_mutex> lock(renderMutex);
    if (chain == activeChain)
        target.Reset();
    // The game detours its own vtable, so a hook on d3d11!Present is never
    // reached: vtable[8] holds the game detour, not the export. Take Present
    // from the live chain and drop the export hook so a frame is drawn once.
    InstallPresentFromChain(chain);
    ArcticCrashText("iso6: resize hooked");
    return originalResize(chain, count, width, height, format, flags);
}
// The game calls Present/ResizeBuffers through the swapchain vtable, which does
// not point at the DXGI exports, so hooks on the exports never fire. Build a
// throwaway chain once, take the real vtable, hook it, then tear the chain down.
// The vtable slots are DXGI code shared by every chain in the process.
static bool InstallFromDummyChain() {
    if (presentFromVtable)
        return true;

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof wc;
    wc.lpfnWndProc = DefWindowProcW;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = L"ArcticDummyChain";
    RegisterClassExW(&wc);
    const HWND w = CreateWindowExW(0, wc.lpszClassName, L"", WS_OVERLAPPEDWINDOW, 0, 0, 64, 64, nullptr, nullptr,
                                   wc.hInstance, nullptr);
    if (!w)
        return false;

    DXGI_SWAP_CHAIN_DESC desc{};
    desc.BufferCount = 2;
    desc.BufferDesc.Width = 64;
    desc.BufferDesc.Height = 64;
    desc.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    desc.OutputWindow = w;
    desc.SampleDesc.Count = 1;
    desc.Windowed = TRUE;
    desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;

    ComPtr<ID3D11Device> dummyDevice;
    ComPtr<ID3D11DeviceContext> dummyContext;
    ComPtr<IDXGISwapChain> dummyChain;
    D3D_FEATURE_LEVEL level{};
    const HRESULT hr = D3D11CreateDeviceAndSwapChain(
        nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, &desc,
        dummyChain.GetAddressOf(), dummyDevice.GetAddressOf(), &level, dummyContext.GetAddressOf());

    bool ok = false;
    if (SUCCEEDED(hr) && dummyChain) {
        auto* vt = *reinterpret_cast<void***>(dummyChain.Get());
        if (vt && vt[8] && vt[13] && vt[22]) {
            realPresent = reinterpret_cast<Present>(vt[8]);
            if (MH_CreateHook(vt[8], reinterpret_cast<void*>(OnPresent),
                              reinterpret_cast<void**>(&originalPresent)) == MH_OK &&
                MH_EnableHook(vt[8]) == MH_OK) {
                ArcticRegisterHook(vt[8], reinterpret_cast<void*>(originalPresent));
                ok = true;
            }
            if (ok && MH_CreateHook(vt[22], reinterpret_cast<void*>(OnPresent1),
                                    reinterpret_cast<void**>(&originalPresent1)) == MH_OK &&
                MH_EnableHook(vt[22]) == MH_OK) {
                ArcticRegisterHook(vt[22], reinterpret_cast<void*>(originalPresent1));
                gUsingPresent1 = true;
                ArcticCrashText("iso7: present1 hooked");
            }
            if (ok && MH_CreateHook(vt[13], reinterpret_cast<void*>(OnResize),
                                    reinterpret_cast<void**>(&originalResize)) == MH_OK &&
                MH_EnableHook(vt[13]) == MH_OK) {
                ArcticRegisterHook(vt[13], reinterpret_cast<void*>(originalResize));
            }
        }
    }

    dummyChain.Reset();
    dummyContext.Reset();
    dummyDevice.Reset();
    DestroyWindow(w);
    UnregisterClassW(wc.lpszClassName, wc.hInstance);
    if (ok)
        presentFromVtable = true;
    return ok;
}
HWND FindGameWindow() {
    struct Ctx {
        DWORD pid;
        HWND found;
    };
    Ctx ctx{GetCurrentProcessId(), nullptr};
    EnumWindows(
        [](HWND h, LPARAM lp) -> BOOL {
            auto* p = reinterpret_cast<Ctx*>(lp);
            DWORD pid = 0;
            GetWindowThreadProcessId(h, &pid);
            if (pid == p->pid && IsWindowVisible(h) && !GetWindow(h, GW_OWNER)) {
                p->found = h;
                return FALSE;
            }
            return TRUE;
        },
        reinterpret_cast<LPARAM>(&ctx));
    return ctx.found;
}

DWORD WINAPI NudgeThread(void*) {
    for (int i = 0; i < 20; ++i) {
        Sleep(400);
        if (activeChain)
            return 0;
        const HWND w = FindGameWindow();
        if (!w)
            continue;
        RECT r{};
        if (!GetClientRect(w, &r))
            continue;
        SetWindowPos(w, nullptr, 0, 0, r.right - r.left + 1, r.bottom - r.top,
                     SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
        SetWindowPos(w, nullptr, 0, 0, r.right - r.left, r.bottom - r.top, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
        ArcticLogText("hook: resize nudged");
        return 0;
    }
    return 0;
}

bool FindMethods() {
    ArcticLogText("rt: findmethods");
    // Salt with the tick count as well as the base: a previous run that crashed
    // before UnregisterClassW leaves the base-derived name registered, and
    // RegisterClassW then fails with ERROR_CLASS_ALREADY_EXISTS.
    wchar_t className[32]{};
    const auto salt = static_cast<unsigned long long>(GetTickCount64()) ^
                      static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(moduleHandle));
    swprintf_s(className, LitW(kClassFormat), salt & 0xFFFFFF);
    WNDCLASSW cls{};
    cls.hInstance = moduleHandle;
    cls.lpfnWndProc = DefWindowProcW;
    cls.lpszClassName = className;
    if (!RegisterClassW(&cls)) {
        ArcticLogText("find: RegisterClassW failed");
        return false;
    }
    HWND window = CreateWindowW(cls.lpszClassName, L"", WS_OVERLAPPEDWINDOW, 0, 0, 32, 32, nullptr, nullptr,
                                moduleHandle, nullptr);
    if (!window)
        ArcticLogText("find: CreateWindowW failed");
    DXGI_SWAP_CHAIN_DESC desc{};
    desc.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    desc.BufferCount = 2;
    desc.OutputWindow = window;
    desc.Windowed = TRUE;
    desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    ComPtr<IDXGISwapChain> chain;
    ComPtr<ID3D11Device> probeDevice;
    ComPtr<ID3D11DeviceContext> probeContext;
    HRESULT hr = window
                     ? D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, nullptr, 0,
                                                     D3D11_SDK_VERSION, &desc, chain.GetAddressOf(),
                                                     probeDevice.GetAddressOf(), nullptr, probeContext.GetAddressOf())
                     : E_FAIL;
    if (SUCCEEDED(hr)) {
        auto table = *reinterpret_cast<void***>(chain.Get());
        presentAddress = table[8];
        resizeAddress = table[13];
        ArcticLogText("find: swapchain ok");
    } else {
        ArcticLogText("find: D3D11CreateDeviceAndSwapChain failed");
    }
    probeContext.Reset();
    probeDevice.Reset();
    chain.Reset();
    if (window)
        DestroyWindow(window);
    UnregisterClassW(cls.lpszClassName, moduleHandle);
    return SUCCEEDED(hr);
}
bool OffsetModulesReady() {
    if (!GetModuleHandleW(LitW(kClientDllW))) {
        ArcticLogText("rt: no client");
        return false;
    }
    if (!GetModuleHandleW(LitW(kEngineDllW))) {
        ArcticLogText("rt: no engine");
        return false;
    }
    if (!GetModuleHandleW(LitW(kSchemaDllW))) {
        ArcticLogText("rt: no schema");
        return false;
    }
    return true;
}
// The worker loop has no handler of its own, so a fault there takes the
// process down with no record. Split from the __try wrapper so C2712 does
// not fire on the objects in the body.
__declspec(noinline) void WorkerBody(const char* offsets, std::size_t offsetsBytes, ULONGLONG& nextOffsetScan,
                                     ULONGLONG& nextPerformanceReport) {
    {
        static bool lastInsertKey = false;
        const bool insertKey = (GetAsyncKeyState(VK_INSERT) & 0x8000) != 0;
        if (insertKey && !lastInsertKey) {
            const bool next = !menuShown.load(std::memory_order_relaxed);
            menuShown.store(next, std::memory_order_relaxed);
            requestedMenu = next ? 1 : 0;
            if (!next)
                saveOnClose.store(true, std::memory_order_relaxed);
        }
        lastInsertKey = insertKey;
    }
    if (!runtime_diagnostics::Bypassed()) {
        workerStage = 1;
        if (GetTickCount64() >= nextOffsetScan) {
            runtime_perf::Measure(runtime_perf::OffsetRefresh,
                                  [&] { runtime_offsets::Refresh(offsets, offsetsBytes); });
            nextOffsetScan = GetTickCount64() + (OffsetModulesReady() ? 1000 : 100);
        }
        workerStage = 2;
        auto_accept::Maintain();
        workerStage = 3;
        bunny_hop::Maintain();
        workerStage = 4;
        camera_runtime::Maintain();
        // Rage on the worker tick, not the render thread: it polls
        // GetAsyncKeyState and walks the entity list, and running it on the
        // render path raced OnResize's target.Reset(). 20 ms cadence matches
        // bunny hop and camera, which it resembles far more than it does Draw.
        rage::Tick();
        // Diagnostic one-shot disabled: it ran on the first tick where the
        // offsets snapshot existed, which lands during map transition, and
        // crashed the worker reading entities mid-load. Hold F11 to run
        // Diagnose() on demand once the game is stable, if ever needed.
        if (GetAsyncKeyState(VK_F11) & 0x8000)
            rage::Diagnose();
        arctic_menu::miscCameraStatus.store(camera_runtime::Status(), std::memory_order_relaxed);
        workerStage = 5;
        runtime_perf::Measure(runtime_perf::WorkerSetup, [] { skin_runtime::Update(); });
    } // !Bypassed()
    workerStage = 6;
    esp_overlay::MaintainTriggerInput(); // Release any pending click while paused too.
    if (GetTickCount64() >= nextPerformanceReport) {
        nextPerformanceReport = GetTickCount64() + 5000;
        // The pool re-harden sweep is OFF in steady state: it VirtualProtects
        // pages the render thread is executing trampolines on, and racing a
        // mid-install trampoline produced repeated stage-60 AVs at pool+0x10.
        // Per-trampoline hardening at install time (ArcticHookHardenAllocation,
        // as RunArcticInternal already does for present/resize) is the safe
        // pattern; the blanket sweep is not.

        wchar_t temp[MAX_PATH]{};
        if (GetTempPathW(MAX_PATH, temp)) {
            workerStage = 7;
            runtime_perf::Report(std::filesystem::path(temp) / LitW(kPerfFile));
        }
    }
    workerStage = 0;
}

void WorkerGuard(const char* offsets, std::size_t offsetsBytes, ULONGLONG& nextOffsetScan,
                 ULONGLONG& nextPerformanceReport) {
    __try {
        WorkerBody(offsets, offsetsBytes, nextOffsetScan, nextPerformanceReport);
    } __except (CaptureException(GetExceptionInformation())) {
        Sleep(50);
    }
}
} // namespace

extern "C" __declspec(noinline) unsigned ArcticRuntimeState() {
    return runtimeState.load();
}
extern "C" __declspec(noinline) unsigned ArcticRenderedFrames() {
    return frames.load();
}
extern "C" __declspec(noinline) unsigned ArcticDrawVertices() {
    return vertices.load();
}
extern "C" int ArcticDetourDepth() {
    return gDetourDepth.load(std::memory_order_acquire);
}extern "C" __declspec(noinline) void ArcticSetMenuVisible(BOOL visible) {
    requestedMenu = visible ? 1 : 0;
}

// Both module definitions bind ordinal 1 to this entry point.
extern "C" __declspec(noinline) void Dx11Refl() {}

// False allows DllMain's worker to release the loader reference and exit.
// True conservatively retains the DLL if outstanding callbacks cannot be ruled
// out; the module is pinned so the still-running worker is never unmapped.
bool ArcticRemoveHooks();
bool RunArcticInternal(HMODULE module) {
    ArcticLogText("rt: enter iso1");
    moduleHandle = module;
    SetUnhandledExceptionFilter([](EXCEPTION_POINTERS* ep) -> LONG {
        MEMORY_BASIC_INFORMATION mi{};
        VirtualQuery(ep->ExceptionRecord->ExceptionAddress, &mi, sizeof mi);
        char ub[256];
        wsprintfA(ub, "uef: code=%08lX rip=%p base=%p\n", ep->ExceptionRecord->ExceptionCode,
                  ep->ExceptionRecord->ExceptionAddress, mi.AllocationBase);
        glow::engine::diag(ub);
        return EXCEPTION_EXECUTE_HANDLER;
    });
    ArcticLogText("rt: config");
    LoadConfig();
    ArcticLogText("rt: hitsound");
    misc_runtime::EnsureHitSoundFolder();
    ArcticLogText("rt: stopcheck");
    ArcticLogText(gArcticStopRequested.load() ? "rt: stopping" : "rt: go");
    const void* offsetsData = nullptr;
    std::size_t offsetsBytes = 0;
    std::string offsetsFile;
    ArcticLogText("rt: offsets");
    {
        const wchar_t* const offsetsCandidates[] = {
            L"C:/Users/Owner/Documents/Cheating/Arctic-CS2/Runtime-Offsets.json",
            L"C:/Users/Owner/Documents/Cheating/Arctic-CS2/x64/Beta/Runtime-Offsets.json",
        };
        for (const wchar_t* offsetsCandidate : offsetsCandidates) {
            const HANDLE offsetsHandle = CreateFileW(offsetsCandidate, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                                     nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
            if (offsetsHandle == INVALID_HANDLE_VALUE)
                continue;
            const DWORD offsetsSize = GetFileSize(offsetsHandle, nullptr);
            if (offsetsSize > 0 && offsetsSize < 65536) {
                offsetsFile.resize(offsetsSize);
                DWORD offsetsRead = 0;
                if (ReadFile(offsetsHandle, offsetsFile.data(), offsetsSize, &offsetsRead, nullptr))
                    offsetsFile.resize(offsetsRead);
                else
                    offsetsFile.clear();
            }
            CloseHandle(offsetsHandle);
            if (!offsetsFile.empty())
                break;
        }
    }
    bool offsetsLoaded = !offsetsFile.empty();
    if (offsetsLoaded) {
        offsetsData = offsetsFile.data();
        offsetsBytes = offsetsFile.size();
    } else {
        offsetsLoaded =
            resources::Load(module, IDR_RUNTIME_OFFSETS, offsetsData, offsetsBytes, L"Runtime-Offsets.json");
    }
    ArcticLogText(offsetsLoaded ? "rt: offsets ok" : "rt: offsets missing");
    const auto* offsets = offsetsLoaded ? static_cast<const char*>(offsetsData) : nullptr;
    ArcticLogText("rt: modready");
    const bool scannedAtStartup = OffsetModulesReady();
    ArcticLogText(scannedAtStartup ? "rt: modules ready" : "rt: modules missing");
    if (scannedAtStartup) {
        ArcticLogText("rt: refresh");
        runtime_offsets::Refresh(offsets, offsetsBytes);
        ArcticLogText("rt: refreshed");
    }
    // Diagnostic only: log every exception (including C++ throws) before any
    // handler sees it, then let it propagate untouched.
    static bool vehArmed = false;
    if (!vehArmed) {
        vehArmed = true;
        AddVectoredExceptionHandler(
            1, +[](PEXCEPTION_POINTERS ep) -> LONG {
                CaptureException(ep);
                return EXCEPTION_CONTINUE_SEARCH;
            });
    }
    if (!FindMethods() || MH_Initialize() != MH_OK) {
        runtimeState = 4;
        return false;
    }
    const bool vtableHooked = InstallFromDummyChain();
    ArcticLogText(vtableHooked ? "hook: vtable ok" : "hook: vtable failed");
    ArcticCrashText(vtableHooked ? "iso7: vtable ok b4" : "iso7: vtable failed b4");
    if (!vtableHooked) {
        const MH_STATUS createPresent = MH_CreateHook(
            presentAddress, reinterpret_cast<void*>(OnPresent), reinterpret_cast<void**>(&originalPresent));
        const MH_STATUS createResize = MH_CreateHook(
            resizeAddress, reinterpret_cast<void*>(OnResize), reinterpret_cast<void**>(&originalResize));
        {
            char created[64];
            _snprintf_s(created, sizeof created, _TRUNCATE, "hook: create=%d/%d", createPresent, createResize);
            ArcticLogText(created);
        }
        if (createPresent != MH_OK || createResize != MH_OK) {
            MH_Uninitialize();
            runtimeState = 4;
            return false;
        }
        ArcticRegisterHook(presentAddress, reinterpret_cast<void*>(originalPresent));
        ArcticRegisterHook(resizeAddress, reinterpret_cast<void*>(originalResize));
        if (MH_EnableHook(resizeAddress) != MH_OK) {
            MH_Uninitialize();
            runtimeState = 4;
            return false;
        }
        if (MH_EnableHook(presentAddress) != MH_OK) {
            MH_DisableHook(resizeAddress);
            runtimeState = 4;
            return true;
        }
    }
    runtimeState = 1;
    // Nothing calls ResizeBuffers at the main menu, so the vtable hook never
    // installs and the overlay never starts. Nudge the window one pixel in the
    // background to force a resize, then put it back.
    CloseHandle(CreateThread(nullptr, 0, NudgeThread, nullptr, 0, nullptr));
    menu_input::Install();
    ArcticLogText("hook: input installed");
    // Use the existing authenticated loopback GSI server for map identity.
    // Start() only binds the listener; ExportConfig() writes the .cfg that makes
    // the game send anything, without which every payload fails the token check.
    // Stop it on every worker exit, before the DLL can be unloaded.
    struct GsiLifetime {
        GsiLifetime() {
#ifndef ARCTIC_DIAGNOSTIC_NO_GSI
            Gsi().Start();
            try {
                Gsi().ExportConfig();
            } catch (...) {
            }
#endif
        }
        ~GsiLifetime() {
            Gsi().Stop();
        }
    } gsiLifetime;

    // Hardening last, once every setup hook exists. Pages drop to RX only after
    // nothing is going to write a trampoline into them until the tick.
    //
    // 1 = hardened, 2 = nothing new, 3 = pool not reserved, 0 = failed. The two
    // inPool flags say whether the trampolines are actually in the hardened region;
    // without them a 2 or 3 is indistinguishable from a pool that is never used.
    {
        char stats[224];
        // The pool is a fallback only. MinHook prefers a free region within rel32 of
        // each target, so poolUsed stays 0 while reachable space exists; both inPool
        // flags are 0 in that normal case and are not a fault.
        const int hardened = ArcticHookPoolMakeExecutable();
        const int presentTramp = ArcticHookHardenAllocation(reinterpret_cast<void*>(originalPresent));
        const int resizeTramp = ArcticHookHardenAllocation(reinterpret_cast<void*>(originalResize));
    {
        char tb[96];
        wsprintfA(tb, "hook: tramps present=%p resize=%p\n", originalPresent, originalResize);
        ArcticLogText(tb);
    }
        size_t poolUsed = 0, poolComm = 0;
        ArcticHookPoolStats(&poolUsed, &poolComm);
        _snprintf_s(stats, sizeof stats, _TRUNCATE,
                    "hook: protect=%d tramp=%d/%d poolUsed=%zu poolComm=%zu inPool=%d/%d presentTramp=%p resizeTramp=%p", hardened, presentTramp,
                    resizeTramp, poolUsed, poolComm, ArcticHookPoolOwns(originalPresent),
                    ArcticHookPoolOwns(originalResize), originalPresent, originalResize);
        ArcticLogText(stats);
    }
    // Trim the PE headers. The DOS and NT headers plus the data directories stay:
    // the driver still walks them to resolve ArcticStop/ArcticWaitIdle/ArcticDetach
    // at unmap. The section table and header padding go, so the region no longer
    // advertises its own section names and sizes to a VAD walk.
    {
        auto* image = reinterpret_cast<BYTE*>(module);
        const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(image);
        const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(image + dos->e_lfanew);
        const std::size_t keep = static_cast<std::size_t>(dos->e_lfanew) + sizeof(IMAGE_NT_HEADERS64);
        const std::size_t total = nt->OptionalHeader.SizeOfHeaders;
        if (total > keep && total <= 0x10000) {
            DWORD old = 0;
            if (VirtualProtect(image + keep, total - keep, PAGE_READWRITE, &old)) {
                SecureZeroMemory(image + keep, total - keep);
                VirtualProtect(image + keep, total - keep, old, &old);
                ArcticLogText("hook: headers trimmed");
            }
        }
    }

    ArcticLogText("hook: entering loop");

    ULONGLONG nextOffsetScan = scannedAtStartup ? GetTickCount64() + 1000 : 0;
    ULONGLONG nextPerformanceReport = 0;
    while (!gArcticStopRequested.load()) {
        WorkerGuard(offsets, offsetsBytes, nextOffsetScan, nextPerformanceReport);
        Sleep(20);
    }
    const bool soundRemoved = sound_esp::Stop();
    const bool autoAcceptRemoved = auto_accept::Stop();
    const bool bhopRemoved = bunny_hop::Stop();
    const bool cameraRemoved = camera_runtime::Stop();
    // Cleanup must run on the render thread that owns the ImGui and COM state.
    // If presentation has stopped, retain callbacks until a frame can clean up.
    // Bounded: if the game is paused or minimised, Present may never run again
    // and Cleanup would never clear menuContext. Tear down regardless rather
    // than spin forever.
    const auto cleanupDeadline = GetTickCount64() + 1200;
    for (;;) {
        {
            std::lock_guard<std::recursive_mutex> lock(renderMutex);
            if (!menuContext)
                break;
        }
        if (GetTickCount64() >= cleanupDeadline) {
            ArcticDiagStr("hook: cleanup deadline hit, tearing down anyway");
            break;
        }
        Sleep(20);
    }
    // Save here, not on the render thread. The lock is held so the write also
    // cannot overlap the tail of Cleanup, which still runs after menuContext clears.
    {
        std::lock_guard<std::recursive_mutex> lock(renderMutex);
        SaveConfig();
    }
    // Disable is advisory here; the authoritative removal is the registry pass
    // below. Distinguish an already-disabled hook from an actual failure only so
    // the report says something true.
    const MH_STATUS presentStatus = MH_DisableHook(presentAddress);
    const MH_STATUS resizeStatus = MH_DisableHook(resizeAddress);
    const bool presentRemoved =
        presentStatus == MH_OK || presentStatus == MH_ERROR_DISABLED || presentStatus == MH_ERROR_NOT_CREATED;
    const bool resizeRemoved =
        resizeStatus == MH_OK || resizeStatus == MH_ERROR_DISABLED || resizeStatus == MH_ERROR_NOT_CREATED;
    const bool mouseRemoved = menu_input::Disable();
    const bool skinsRemoved = skin_runtime::Stop();
    const bool chamsRemoved = chams::Stop();
    // This worker otherwise remains in Run/select/recv with a return address in
    // our image throughout the drain. Its RAII destructor runs too late (and
    // never runs at all on the pinned failure path).
    Gsi().Stop();
    runtimeState = 3;

    // Mouse and skin failures are advisory: the registry pass in the shim sweeps
    // both, so a stuck SDL message or a timed-out skin cleanup must not abort the
    // teardown the way a still-installed present hook must.
    const bool cleanupReady = presentRemoved && resizeRemoved && chamsRemoved &&
                              bhopRemoved && cameraRemoved && autoAcceptRemoved && soundRemoved &&
                              !windowCallbackRetained;
    // Drain first, remove second. MH_Uninitialize frees every trampoline, so no
    // thread may still be inside one when it runs - that is what the drain
    // proves and what the fixed settle window after it covers.
    bool callbacksDrained = false;
    ModuleDrainDiagnostic drainDiagnostic;
    bool hooksRemoved = false;
    int hooksRegistered = 0;
    if (cleanupReady) {
        callbacksDrained = WaitForModuleCallbacks(module, 2000, &drainDiagnostic);
        // Remove even when the drain timed out. This thread returning lets the
        // injector unmap, so a hook left pointing into a freed image is worse than
        // removing one a frame might still be inside.
        // Removal is owned by the shim: it walks the registry, sweeps anything
        // unregistered, and only then uninitialises.
        hooksRegistered = ArcticHookCount();
        hooksRemoved = ArcticRemoveHooks();
    }
    if (hooksRemoved) {
        // Prevent a previous failed run's diagnostic from looking current.
        try {
            std::error_code error;
            std::filesystem::remove(ConfigDirectory() / LitW(kStopFile), error);
        } catch (...) {
        }
    }

    runtimeState = 5;
    try {
        const auto folder = ConfigDirectory();
        std::filesystem::create_directories(folder);
        std::ofstream report(folder / LitW(kStopFile), std::ios::trunc);
        report << (hooksRemoved ? "Arctic stopped cleanly: hooks removed and MinHook uninitialised.\n"
                                : "Arctic stopped but remains loaded: shutdown safety check failed.\n")
               << (hooksRemoved ? "No restart needed; the host may be reinjected.\n"
                                : "Restart the host to remove the pinned DLL.\n")
               << "Present hook disabled: " << presentRemoved << " (MH_STATUS=" << int(presentStatus) << ")\n"
               << "Resize hook disabled: " << resizeRemoved << " (MH_STATUS=" << int(resizeStatus) << ")\n"
               << "Mouse released: " << mouseRemoved << "\n"
               << "Skin runtime stopped: " << skinsRemoved << "\n"
               << "Chams hooks stopped: " << chamsRemoved << "\n"
               << "Bunny hop stopped: " << bhopRemoved << "\n"
               << "Camera runtime stopped: " << cameraRemoved << "\n"
               << "Sound ESP listener removed: " << soundRemoved << "\n"
               << "Auto-accept hook disabled: " << autoAcceptRemoved << "\n"
               << "Window callback retained: " << windowCallbackRetained << "\n"
               << "GSI worker joined: 1\n"
               << "Shutdown worker (excluded from drain): " << GetCurrentThreadId() << "\n"
               << "Callback drain: "
               << (cleanupReady ? (callbacksDrained ? "success" : "FAILED") : "skipped (earlier cleanup failed)")
               << "\n"
               << "Drain reason: " << drainDiagnostic.reason << " thread=" << drainDiagnostic.threadId
               << " error=" << drainDiagnostic.error << " depth=" << drainDiagnostic.depth << " RIP=0x" << std::hex
               << drainDiagnostic.instruction << " RSP=0x" << std::hex << drainDiagnostic.stack << std::dec
               << " attempts=" << drainDiagnostic.attempts << "\n"
               << "Hooks registered: " << hooksRegistered << "\n"
               << "Hook removal: "
               << (hooksRemoved ? "success" : (callbacksDrained ? "FAILED - image left mapped" : "skipped")) << "\n"
               << "MinHook uninitialize: " << (hooksRemoved ? "success" : "skipped (image left mapped)") << "\n";
    } catch (...) {
    }
    // Raise the loader reference so the image cannot be unmapped while this
    // thread is still alive, then block forever. Returning here would let
    // DllMain's timeout expire and unload us mid-spin. Under a manual map this
    // is a no-op (the base is not in the PEB), which is why the shim's detach
    // path, not this pin, decides whether the mapping may go.
    HMODULE pinned = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_PIN | GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,
                       reinterpret_cast<LPCWSTR>(&RunArcticInternal), &pinned);
    // Wait here rather than parking in a one-second sleep: the worker has to notice
    // the stop and return so the detach path runs and the driver can unmap safely.
    while (!gArcticStopRequested.load(std::memory_order_acquire))
        Sleep(25);
    return true;
}
extern "C" __declspec(dllexport) void ArcticShutdownUi() {
    // Restore the subclassed window procedure and tear the UI down while the image
    // is still mapped. Without this the game WndProc points into freed memory and
    // the first message after the unmap kills the process.
    Cleanup();
}
