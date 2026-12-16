// External window-tracking overlay. Experimental glow writes game memory
// through a separate handle when enabled; the other ESP features read only.
// Works best with CS2 set to borderless/windowed mode.
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <d3d11.h>
#include <dxgi1_2.h>
#include <dcomp.h>
#include <algorithm>
#include <cmath>
#include <cwctype>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <string>
#include <vector>
#include <atomic>
#include <wincodec.h>
#include <wrl/client.h>

#include "imgui.h"
#include "imgui_impl_win32.h"
#include "imgui_impl_dx11.h"
#include "src/menu/CArcticMenu.hpp"
#include "src/menu/EspVisualStyle.hpp"
#include "src/legacy-host/Renderer.hpp"
#include "src/visuals/esp/EspOverlay.hpp"
#include "src/catalogue/Catalogue_Images_Dx11.h"
#include "src/settings/AppConfig.hpp"
#include "src/runtime/AppActions.hpp"
#include "src/game-state/GsiServer.hpp"
#include "src/legacy-host/WindowTracker.hpp"
#include <shellapi.h>

// Must have global linkage; declaring this inside an anonymous namespace causes LNK2019.
extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND, UINT, WPARAM, LPARAM);

// Breadcrumb for the DLL's own crash logger. Declare it extern there and print
// it next to "overlay crashed" so a fault names its step without more logging.
volatile LONG gArcticOverlayStage = 0;
enum : LONG {
    kStageEnter = 1, kStageContext, kStageClass, kStageWindow, kStageLayered,
    kStageD3D, kStageFonts, kStageBackends, kStageCatalogue, kStageHotkey, kStageLoop
};

namespace {
    constexpr int kMenuHotkey = 1;
    constexpr int kScreenshotHotkey = 2;
    constexpr wchar_t kWindowClass[] = L"ArcticCS2InternalUiOverlay";
    using namespace Renderer;
    HWND gGame = nullptr;
    HWND gOverlay = nullptr;
    bool gMenuVisible = false; // Start click-through; press Insert to open.
    bool gScreenshotRequested = false;
    std::string gScreenshotMessage;
    ULONGLONG gScreenshotMessageUntil = 0;
    UINT gResizeWidth = 0, gResizeHeight = 0;

    // The ImGui context is held here, not in ImGui's thread_local GImGui. In a
    // manual-mapped image the TLS index is not established by the loader, so
    // GImGui resolves to another module's block (zeroed on every fresh thread).
    // ImGuiContext is opaque in imgui.h, hence decltype instead of the type name;
    // IO is reached through GetIO() once BindContext() has made the context ours.
    using ImGuiCtx = decltype(ImGui::GetCurrentContext());
    ImGuiCtx gImCtx = nullptr;

    inline void BindContext() {
        if (gImCtx && ImGui::GetCurrentContext() != gImCtx)
            ImGui::SetCurrentContext(gImCtx);
    }

    // Resolve the folder that holds Fonts/. GetModuleFileNameW(hInstance) does not
    // work for a manual-mapped module, so go by address first and fall back to the
    // host EXE (the loader sits next to the fonts), then the working directory.
    std::filesystem::path ResolveUiRoot(HINSTANCE instance) {
        wchar_t buf[32768]{};
        const auto tryDir = [&](HMODULE mod) -> std::filesystem::path {
            const DWORD n = GetModuleFileNameW(mod, buf, 32768);
            if (!n || n >= 32768) return {};
            return std::filesystem::path(buf).parent_path();
            };
        HMODULE self = nullptr;
        GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN,
            reinterpret_cast<LPCWSTR>(&ResolveUiRoot), &self);
        const HMODULE candidates[] = { static_cast<HMODULE>(instance), self, nullptr };
        for (HMODULE mod : candidates) {
            const auto dir = tryDir(mod);
            std::error_code ec;
            if (!dir.empty() && std::filesystem::exists(dir / "Fonts", ec) && !ec) return dir;
        }
        const auto host = tryDir(nullptr);
        if (!host.empty()) return host;
        std::error_code ec;
        const auto cwd = std::filesystem::current_path(ec);
        return ec ? std::filesystem::path(L".") : cwd;
    }

    // Cancel any mouse buttons held by the ImGui Win32 backend before the
    // overlay stops receiving input. Otherwise a press that began in the menu can
    // leave capture or button state behind when the menu is hidden or destroyed.
    void ReleaseOverlayInput() {
        if (gImCtx && gOverlay) {
            BindContext();
            ImGuiIO& io = ImGui::GetIO();
            if (io.BackendPlatformUserData) {
                ImGui_ImplWin32_WndProcHandler(gOverlay, WM_LBUTTONUP, 0, 0);
                ImGui_ImplWin32_WndProcHandler(gOverlay, WM_RBUTTONUP, 0, 0);
                ImGui_ImplWin32_WndProcHandler(gOverlay, WM_MBUTTONUP, 0, 0);
                ImGui_ImplWin32_WndProcHandler(gOverlay, WM_XBUTTONUP, MAKEWPARAM(0, XBUTTON1), 0);
                ImGui_ImplWin32_WndProcHandler(gOverlay, WM_XBUTTONUP, MAKEWPARAM(0, XBUTTON2), 0);
                io.AddFocusEvent(false);
                io.MouseDrawCursor = false;
            }
        }
        if (gOverlay && GetCapture() == gOverlay) ReleaseCapture();
    }

    // Switching the extended style affects mouse input to THIS overlay only.
    void ToggleMenu() {
        if (gMenuVisible) ReleaseOverlayInput();
        gMenuVisible = !gMenuVisible;
        if (!gMenuVisible) SaveConfig();
        LONG_PTR exStyle = GetWindowLongPtrW(gOverlay, GWL_EXSTYLE);
        if (gMenuVisible) exStyle &= ~static_cast<LONG_PTR>(WS_EX_TRANSPARENT | WS_EX_NOACTIVATE);
        else exStyle |= WS_EX_TRANSPARENT | WS_EX_NOACTIVATE;
        SetWindowLongPtrW(gOverlay, GWL_EXSTYLE, exStyle);
        SetWindowPos(gOverlay, HWND_TOPMOST, 0, 0, 0, 0,
            SWP_NOMOVE | SWP_NOSIZE | SWP_FRAMECHANGED | SWP_NOOWNERZORDER | SWP_NOACTIVATE);
        if (gImCtx) {
            BindContext();
            ImGui::GetIO().MouseDrawCursor = gMenuVisible;
        }
        if (gMenuVisible) {
            // The game may have confined its cursor while it had focus.
            ClipCursor(nullptr);
            ShowWindow(gOverlay, SW_SHOW);
            SetForegroundWindow(gOverlay);
            SetFocus(gOverlay);
        }
        else if (IsWindow(gGame)) {
            SetForegroundWindow(gGame);
        }
    }

    LRESULT CALLBACK OverlayProc(HWND window, UINT msg, WPARAM wp, LPARAM lp) {
        // Explicitly accept client input when interactive. When hidden, keep the
        // existing click-through behaviour. These precede ImGui message handling.
        if (msg == WM_NCHITTEST) return gMenuVisible ? HTCLIENT : HTTRANSPARENT;
        if (msg == WM_MOUSEACTIVATE && gMenuVisible) return MA_ACTIVATE;
        // Trust gImCtx, not the TLS-resolved current context: the window can be
        // created before ImGui exists and every thread starts with a foreign slot.
        if (gMenuVisible && gImCtx) {
            BindContext();
            if (ImGui_ImplWin32_WndProcHandler(window, msg, wp, lp)) return TRUE;
        }

        switch (msg) {
        case WM_SIZE:
            if (wp != SIZE_MINIMIZED && LOWORD(lp) && HIWORD(lp)) {
                gResizeWidth = LOWORD(lp); gResizeHeight = HIWORD(lp);
            }
            return 0;
        case WM_ERASEBKGND:
            return 1; // DirectComposition owns every pixel, including transparent corners.
        case WM_DPICHANGED:
            return 0; // Tracker uses physical client coordinates; next frame resizes.
        case WM_APP + 1:
            if (LOWORD(lp) == WM_RBUTTONUP) {
                HMENU menu = CreatePopupMenu();
                AppendMenuW(menu, MF_STRING, 1, L"Exit Arctic");
                SetForegroundWindow(window);
                const DWORD pos = GetMessagePos();
                const int command = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY,
                    static_cast<short>(LOWORD(pos)), static_cast<short>(HIWORD(pos)), 0, window, nullptr);
                DestroyMenu(menu);
                if (command == 1) PostMessageW(window, WM_CLOSE, 0, 0);
            }
            return 0;
        case WM_SYSCOMMAND:
            if ((wp & 0xFFF0) == SC_KEYMENU) return 0;
            break;
        case WM_CLOSE:
            ReleaseOverlayInput();
            DestroyWindow(window);
            return 0;
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
        }
        return DefWindowProcW(window, msg, wp, lp);
    }

    bool GameOrOverlayForeground() {
        HWND active = GetAncestor(GetForegroundWindow(), GA_ROOT);
        return active == gGame || active == gOverlay;
    }

    void TrackGameWindow() {
        RECT bounds{};
        bool shouldShow = GetGameClientBounds(gGame, bounds) && GameOrOverlayForeground();
        if (!IsWindow(gGame) && gMenuVisible) {
            bounds = { 100,100,1200,860 };
            shouldShow = GetForegroundWindow() == gOverlay;
        }
        if (!shouldShow) {
            ShowWindow(gOverlay, SW_HIDE);
            return;
        }
        const RECT now = [&]() {
            RECT r{}; GetWindowRect(gOverlay, &r); return r;
            }();
        if (now.left != bounds.left || now.top != bounds.top ||
            now.right - now.left != bounds.right - bounds.left ||
            now.bottom - now.top != bounds.bottom - bounds.top) {
            SetWindowPos(gOverlay, HWND_TOPMOST, bounds.left, bounds.top,
                bounds.right - bounds.left, bounds.bottom - bounds.top,
                SWP_NOACTIVATE | SWP_NOOWNERZORDER);
        }
        if (!IsWindowVisible(gOverlay)) ShowWindow(gOverlay, SW_SHOWNOACTIVATE);
        if (gMenuVisible && GetForegroundWindow() == gGame) SetForegroundWindow(gOverlay);
    }
} // namespace

std::atomic<bool> gArcticStopRequested{ false };
int RunArcticOverlay(HINSTANCE instance) {
    // Context FIRST: the mutex path, LoadConfig and everything they reach can
    // call into ImGui, and this thread's TLS slot is a foreign zeroed block.
    gArcticOverlayStage = kStageContext;
    IMGUI_CHECKVERSION();
    gImCtx = ImGui::CreateContext();
    if (!gImCtx) return 1;
    ImGui::SetCurrentContext(gImCtx);
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    io.IniFilename = nullptr;

    gArcticOverlayStage = kStageEnter;
    HANDLE singleton = CreateMutexW(nullptr, TRUE, L"Local\\ArcticCS2InternalSingleton");
    if (!singleton || GetLastError() == ERROR_ALREADY_EXISTS) {
        if (singleton) CloseHandle(singleton);
        ImGui::SetCurrentContext(nullptr);
        ImGui::DestroyContext(); gImCtx = nullptr;
        return 0;
    }
    struct CloseOnReturn { HANDLE h; ~CloseOnReturn() { CloseHandle(h); } } closeSingleton{ singleton };
    LoadConfig();

    // The optional GSI service is not started.
    gGame = LocateGame();
    RECT bounds{ 100,100,1200,860 };
    GetGameClientBounds(gGame, bounds);

    gArcticOverlayStage = kStageClass;
    WNDCLASSEXW cls{};
    cls.cbSize = sizeof(cls);
    // A layered window cannot use CS_CLASSDC or CS_OWNDC.
    cls.style = 0;
    cls.lpfnWndProc = OverlayProc;
    cls.hInstance = instance;
    cls.hCursor = LoadCursor(nullptr, IDC_ARROW);
    cls.lpszClassName = kWindowClass;
    if (!RegisterClassExW(&cls)) { ImGui::DestroyContext(); gImCtx = nullptr; return 1; }

    gArcticOverlayStage = kStageWindow;
    gOverlay = CreateWindowExW(
        WS_EX_NOREDIRECTIONBITMAP | WS_EX_LAYERED | WS_EX_TRANSPARENT |
        WS_EX_NOACTIVATE | WS_EX_TOPMOST | WS_EX_TOOLWINDOW,
        kWindowClass, L"Arctic CS2", WS_POPUP,
        bounds.left, bounds.top, bounds.right - bounds.left, bounds.bottom - bounds.top,
        nullptr, nullptr, instance, nullptr);
    if (!gOverlay) {
        UnregisterClassW(kWindowClass, instance);
        ImGui::DestroyContext(); gImCtx = nullptr;
        return 1;
    }

    // Layered windows can be made fully opaque with SetLayeredWindowAttributes. This is required for DirectComposition to work correctly, and it also prevents the window from being treated as a "ghost" window by the DWM.
    gArcticOverlayStage = kStageLayered;
    if (!SetLayeredWindowAttributes(gOverlay, 0, 255, LWA_ALPHA)) {
        DestroyWindow(gOverlay);
        UnregisterClassW(kWindowClass, instance);
        ImGui::DestroyContext(); gImCtx = nullptr;
        MessageBoxW(nullptr, L"Could not initialize the layered overlay window.",
            L"Arctic External UI", MB_ICONERROR);
        return 1;
    }

    // Initialize DirectComposition and Direct3D 11. If this fails, we clean up and show an error message.
    gArcticOverlayStage = kStageD3D;
    if (!InitializeD3D(gOverlay)) {
        ShutdownD3D();
        DestroyWindow(gOverlay);
        UnregisterClassW(kWindowClass, instance);
        ImGui::DestroyContext(); gImCtx = nullptr;
        MessageBoxW(nullptr, L"DirectX 11 initialization failed.",
            L"Arctic External UI", MB_ICONERROR);
        return 1;
    }

    // Missing fonts are not fatal any more: the default font is used instead.
    gArcticOverlayStage = kStageFonts;
    const auto uiRoot = ResolveUiRoot(instance);
    const auto uiRootUtf8 = uiRoot.string();
    ImFont* regular = nullptr;
    ImFont* bold = nullptr;
    const auto loadFont = [&](const char* file, float size) -> ImFont* {
        const auto path = uiRoot / "Fonts" / file;
        std::error_code ec;
        if (!std::filesystem::exists(path, ec) || ec) return nullptr;
        return io.Fonts->AddFontFromFileTTF(path.string().c_str(), size);
        };
    regular = loadFont("Inter-Regular.ttf", 18.f);
    bold = loadFont("Inter-Bold.ttf", 20.f);
    if (!regular) regular = io.Fonts->AddFontDefault();
    esp_style::mediumFont = loadFont("Inter-Medium.ttf", 20.f);
    esp_style::semiBoldFont = loadFont("Inter-SemiBold.ttf", 20.f);
    ConfigureArcticMenuFonts(regular, bold);

    gArcticOverlayStage = kStageBackends;
    const bool win32Ready = ImGui_ImplWin32_Init(gOverlay);
    const bool dxReady = win32Ready && ImGui_ImplDX11_Init(gDevice, gContext);
    if (!dxReady) {
        MessageBoxW(nullptr, L"ImGui backend initialization failed.", L"Arctic", MB_ICONERROR);
        if (win32Ready) ImGui_ImplWin32_Shutdown();
        ImGui::DestroyContext(); gImCtx = nullptr;
        ShutdownD3D(); DestroyWindow(gOverlay); UnregisterClassW(kWindowClass, instance); return 1;
    }

    gArcticOverlayStage = kStageCatalogue;
    if (!catalogue_images::InitializeDX11(gDevice, uiRootUtf8.c_str())) {
        MessageBoxW(nullptr, L"Catalogue texture initialization failed.", L"Arctic", MB_ICONERROR);
        ImGui_ImplDX11_Shutdown(); ImGui_ImplWin32_Shutdown();
        ImGui::DestroyContext(); gImCtx = nullptr;
        ShutdownD3D(); DestroyWindow(gOverlay); UnregisterClassW(kWindowClass, instance);
        return 1;
    }

    gArcticOverlayStage = kStageHotkey;
    const bool hotkeyRegistered = RegisterHotKey(gOverlay, kMenuHotkey, MOD_NOREPEAT, VK_INSERT) != FALSE;
    const bool screenshotHotkeyRegistered =
        RegisterHotKey(gOverlay, kScreenshotHotkey, MOD_NOREPEAT, VK_F9) != FALSE;
    if (!hotkeyRegistered) {
        MessageBoxW(gOverlay, L"Insert hotkey unavailable (another app may own it).",
            L"Arctic External UI", MB_OK | MB_ICONWARNING);
    }
    ShowWindow(gOverlay, SW_SHOWNOACTIVATE);

    // Add a system tray icon with a tooltip and a right-click menu. The tooltip shows the name of the overlay and the hotkey to open the menu. The right-click menu has an option to exit the overlay. We use NOTIFYICONDATAW to specify the icon, tooltip, and callback message. We also set the icon to the default application icon.
    NOTIFYICONDATAW tray{}; tray.cbSize = sizeof(tray); tray.hWnd = gOverlay; tray.uID = 1;
    tray.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP; tray.uCallbackMessage = WM_APP + 1;
    tray.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
    wcscpy_s(tray.szTip, L"Arctic CS2 - Insert: menu; right-click: exit");
    Shell_NotifyIconW(NIM_ADD, &tray);
    bool backendReady = true;
    auto recoverDevice = [&]() {
        if (backendReady) ImGui_ImplDX11_Shutdown();
        catalogue_images::ShutdownDX11();
        backendReady = false; ShutdownD3D();
        if (!InitializeD3D(gOverlay)) return false;
        backendReady = ImGui_ImplDX11_Init(gDevice, gContext);
        return backendReady && catalogue_images::InitializeDX11(gDevice, uiRootUtf8.c_str());
        };
    bool running = true;
    ULONGLONG nextDiscovery = 0;
    bool previousInsert = false;

    gArcticOverlayStage = kStageLoop;
    while (running) {
        // Re-bind every frame: this thread's TLS slot may be a foreign block and
        // anything else in the process may have overwritten it.
        BindContext();
        MSG msg{};
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) { running = false; break; }
            if (msg.message == WM_HOTKEY && msg.wParam == kMenuHotkey) {
                if (GameOrOverlayForeground() || !IsWindow(gGame)) ToggleMenu();
                continue;
            }
            if (msg.message == WM_HOTKEY && msg.wParam == kScreenshotHotkey) {
                if (gMenuVisible) gScreenshotRequested = true;
                continue;
            }
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        if (!running || ExitRequested() || gArcticStopRequested.load()) break;
        const auto now = GetTickCount64();
        if (now >= nextDiscovery) { gGame = LocateGame(); nextDiscovery = now + 1000; }
        if (!hotkeyRegistered) {
            const bool pressed = (GetAsyncKeyState(VK_INSERT) & 0x8000) != 0;
            if (pressed && !previousInsert && (GameOrOverlayForeground() || !IsWindow(gGame))) ToggleMenu();
            previousInsert = pressed;
        }
        TrackGameWindow();
        if (gResizeWidth && gResizeHeight) {
            gContext->OMSetRenderTargets(0, nullptr, nullptr);
            ReleaseRenderTarget();
            const HRESULT resized = gSwapChain->ResizeBuffers(0, gResizeWidth, gResizeHeight, DXGI_FORMAT_UNKNOWN, 0);
            gResizeWidth = gResizeHeight = 0;
            if (FAILED(resized) || !CreateRenderTarget()) {
                if (!recoverDevice()) { running = false;continue; }
            }
        }
        if (!IsWindowVisible(gOverlay) || !gRenderTarget) { Sleep(16); continue; }

        BindContext();
        ImGui_ImplDX11_NewFrame();
        ImGui_ImplWin32_NewFrame();
        ImGui::NewFrame();
        if (gMenuVisible) {
            bool visible = true;
            GetArcticMenu()->OnRenderMenu(&visible);
            if (!visible) ToggleMenu(); // Update click-through and keyboard focus too.
            if (visible) {
                const std::string espStatus = esp_overlay::Status();
                const std::string espDiag = esp_overlay::Diagnostics();
                const std::string espTint = esp_overlay::TintStatus();
                ImGui::SetNextWindowPos(ImVec2(12, 12), ImGuiCond_Always);
                ImGui::SetNextWindowBgAlpha(0.94f);
                ImGui::Begin("##LiveEspStatus", nullptr,
                    ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize |
                    ImGuiWindowFlags_NoSavedSettings);
                ImGui::TextUnformatted(espStatus.c_str());
                ImGui::TextUnformatted(espDiag.c_str());
                ImGui::TextUnformatted(espTint.c_str());
                ImGui::Text("Frame: %.1f ms | last position change: %.1f ms",
                    esp_overlay::FrameMs(), esp_overlay::SampleMs());
                ImGui::SetNextItemWidth(180.f);
                ImGui::SliderFloat("Prediction (ms)", esp_overlay::PredictionMs(), 0.f, 50.f, "%.0f");
                ImGui::TextUnformatted("Live: players, radar, weapon and world labels");
                ImGui::TextUnformatted("Other ESP controls: preview only");
                ImGui::End();
            }
        }
        if (gMenuVisible && GetTickCount64() < gScreenshotMessageUntil) {
            ImGui::SetNextWindowPos(ImVec2(22, 22), ImGuiCond_Always);
            ImGui::SetNextWindowBgAlpha(0.94f);
            const ImGuiWindowFlags toastFlags = ImGuiWindowFlags_NoDecoration |
                ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings |
                ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoFocusOnAppearing;
            ImGui::Begin("##ArcticScreenshotToast", nullptr, toastFlags);
            ImGui::TextUnformatted(gScreenshotMessage.c_str());
            ImGui::End();
        }

        // Sample positions and camera after building the menu, as close to the render call as possible. This ensures that the overlay is always in sync with the game, even if the menu is open.
        esp_overlay::Render(gGame);
        ImGui::Render();

        const float transparentBackground[] = { 0.f, 0.f, 0.f, 0.f };
        gContext->OMSetRenderTargets(1, &gRenderTarget, nullptr);
        gContext->ClearRenderTargetView(gRenderTarget, transparentBackground);
        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
        if (gScreenshotRequested && gMenuVisible) {
            std::wstring screenshotPath;
            const bool screenshotSaved = SaveMenuScreenshot(screenshotPath);
            gScreenshotRequested = false;
            gScreenshotMessage = screenshotSaved
                ? "Screenshot saved in the Screenshots folder next to the EXE (F9)"
                : "Screenshot failed. Check write permissions for the EXE folder.";
            gScreenshotMessageUntil = GetTickCount64() + 4000;
        }
        const HRESULT present = gSwapChain->Present(1, 0);
        if (FAILED(present) && !recoverDevice()) {
            MessageBoxW(nullptr, L"Graphics device recovery failed. Restart Arctic.", L"Arctic", MB_ICONERROR);
            running = false;
        }
    }
    SaveConfig();
    ReleaseOverlayInput();
    esp_overlay::Shutdown();
    catalogue_images::ShutdownDX11();
    Shell_NotifyIconW(NIM_DELETE, &tray);
    if (hotkeyRegistered) UnregisterHotKey(gOverlay, kMenuHotkey);
    if (screenshotHotkeyRegistered) UnregisterHotKey(gOverlay, kScreenshotHotkey);
    if (backendReady) ImGui_ImplDX11_Shutdown();
    ImGui_ImplWin32_Shutdown();
    ImGui::SetCurrentContext(nullptr);
    ImGui::DestroyContext();
    gImCtx = nullptr;
    ShutdownD3D();
    if (IsWindow(gOverlay)) DestroyWindow(gOverlay);
    UnregisterClassW(kWindowClass, instance);
    return 0;
}