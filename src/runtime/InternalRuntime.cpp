#include "src/menu/Watermark.h"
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
#include "imgui_impl_win32.h"
#include "imgui_impl_dx11.h"
#include "src/menu/CArcticMenu.hpp"
#include "src/visuals/esp/EspOverlay.hpp"
#include "src/settings/AppConfig.hpp"
#include "src/runtime/AppActions.hpp"
#include "src/legacy-host/WindowTracker.hpp"
#include "src/catalogue/Catalogue_Images_Dx11.h"
#include "src/runtime/SdlMenuInput.hpp"
#include "src/visuals/chams/Chams.hpp"
#include "src/skins/SkinRuntime.hpp"
#include "src/visuals/environment/NightMode.hpp"
#include "src/menu/Menu_State.hpp"
#include "src/misc/MiscRuntime.hpp"
#include "src/memory/RuntimeOffsets.hpp"
#include "src/movement/BunnyHop.hpp"
#include "src/visuals/environment/CameraRuntime.hpp"
#include "src/game-state/GsiServer.hpp"
#include "src/menu/Skin_Changer.h"
#include "src/resources/CsgoWeaponIcons.h"
#include "src/runtime/ModuleQuiescence.hpp"
#include "src/resources/EmbeddedResource.h"
#include "src/resources/resource.h"
#include <fstream>

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND,UINT,WPARAM,LPARAM);
bool SaveInternalScreenshot(IDXGISwapChain*,ID3D11Device*,ID3D11DeviceContext*,std::wstring&);
std::atomic<bool> gArcticStopRequested{false};
namespace {
using Microsoft::WRL::ComPtr;
using Present = HRESULT (STDMETHODCALLTYPE*)(IDXGISwapChain*,UINT,UINT);
using Resize = HRESULT (STDMETHODCALLTYPE*)(IDXGISwapChain*,UINT,UINT,UINT,DXGI_FORMAT,UINT);
Present originalPresent=nullptr;
Resize originalResize=nullptr;
void* presentAddress=nullptr;
void* resizeAddress=nullptr;
HMODULE moduleHandle=nullptr;
std::recursive_mutex renderMutex;
std::atomic<unsigned> runtimeState{0}; // starting, waiting, rendering, stopped, failed
std::atomic<unsigned> frames{0};
std::atomic<unsigned> vertices{0};
std::atomic<int> requestedMenu{-1};
IDXGISwapChain* activeChain=nullptr; // borrowed, no backbuffer lifetime extension
HWND gameWindow=nullptr;
WNDPROC oldWindowProc=nullptr;
ImGuiContext* ui=nullptr;
ComPtr<ID3D11Device> device;
ComPtr<ID3D11DeviceContext> context;
ComPtr<ID3D11RenderTargetView> target;
bool menuVisible=false;
bool win32Ready=false, dxReady=false, texturesReady=false;
bool windowCallbackRetained=false;
bool lastInsert=false;
bool lastScreenshot=false;
bool stopBegun=false;
std::string screenshotStatus;

struct ContextScope {
    ImGuiContext* previous=ImGui::GetCurrentContext();
    explicit ContextScope(ImGuiContext* current) {ImGui::SetCurrentContext(current);}
    ~ContextScope(){ImGui::SetCurrentContext(previous);}
};
LRESULT CALLBACK WindowProc(HWND window,UINT msg,WPARAM wp,LPARAM lp) {
    WNDPROC forward=nullptr;
    bool consume=false;
    {
        std::lock_guard<std::recursive_mutex> lock(renderMutex);
        forward=oldWindowProc;
        // WM_INPUT must always reach DefWindowProc so raw-input registration is
        // cleaned up, so the SDL menu layer is not allowed to swallow it.
        if(msg!=WM_INPUT && menu_input::HandleMessage(msg)) return 0;
        if(ui && win32Ready && !gArcticStopRequested.load()) {
            ContextScope current(ui);
            ImGui_ImplWin32_WndProcHandler(window,msg,wp,lp);
            if(menuVisible) {
                consume=(msg>=WM_MOUSEFIRST && msg<=WM_MOUSELAST) ||
                    (msg>=WM_KEYFIRST && msg<=WM_KEYLAST && wp!=VK_INSERT && wp!=VK_END);
                if(msg==WM_INPUT) return DefWindowProcW(window,msg,wp,lp);
            }
        }
    }
    if(consume) return 0;
    return forward ? CallWindowProcW(forward,window,msg,wp,lp) : DefWindowProcW(window,msg,wp,lp);
}
void Cleanup() {
    if(gameWindow && oldWindowProc && IsWindow(gameWindow)) {
        const auto current=GetWindowLongPtrW(gameWindow,GWLP_WNDPROC);
        if(current==reinterpret_cast<LONG_PTR>(WindowProc)) {
            if(!SetWindowLongPtrW(gameWindow,GWLP_WNDPROC,reinterpret_cast<LONG_PTR>(oldWindowProc))) windowCallbackRetained=true;
        } else if(current!=reinterpret_cast<LONG_PTR>(oldWindowProc)) windowCallbackRetained=true;
    }
    // Keep the forwarding address valid until already-dispatched calls drain.
    bunny_hop::SetContext(nullptr,false,true);
    camera_runtime::SetOptions(false,90.f,false);
    misc_runtime::StopHitSound();
    misc_runtime::Reset();
    esp_overlay::Shutdown();
    chams::Clear();
    if(ui) {
        ContextScope current(ui);
        if(texturesReady) catalogue_images::ShutdownDX11();
        if(dxReady) ImGui_ImplDX11_Shutdown();
        if(win32Ready) ImGui_ImplWin32_Shutdown();
        csgo_icons::Reset();
        ImGui::DestroyContext(ui); ui=nullptr;
    }
    texturesReady=dxReady=win32Ready=false;
    target.Reset();context.Reset();device.Reset();activeChain=nullptr;
    menuVisible=false;
}
bool Initialize(IDXGISwapChain* chain, HWND window) {
    if(FAILED(chain->GetDevice(IID_PPV_ARGS(device.GetAddressOf())))) return false;
    device->GetImmediateContext(context.GetAddressOf());
    gameWindow=window;
    auto previous=ImGui::GetCurrentContext();
    ui=ImGui::CreateContext();
    ImGui::SetCurrentContext(previous);
    ContextScope current(ui);
    ImGuiIO& io=ImGui::GetIO();
    io.IniFilename=nullptr;
    io.ConfigFlags|=ImGuiConfigFlags_NavEnableKeyboard|ImGuiConfigFlags_NoMouseCursorChange;
    wchar_t path[1024]{};
    const auto length=GetModuleFileNameW(moduleHandle,path,1024);
    if(!length || length>=1024) {Cleanup();return false;}
    auto root=std::filesystem::path(path).parent_path();
    // Resolve catalogue files before menu configuration can read saved selections.
    catalogue_images::SetAssetRoot(root.u8string().c_str());
    auto loadFont=[&](const char* name,float size)->ImFont* {
        auto font=root/"Fonts"/name;
        std::error_code error;
        return std::filesystem::exists(font,error) && !error ? io.Fonts->AddFontFromFileTTF(font.u8string().c_str(),size) : nullptr;
    };
    auto regular=loadFont("Ubuntu-Regular.ttf",18.f);
    auto bold=loadFont("Ubuntu-Bold.ttf",20.f);
    ConfigureArcticMenuFonts(regular?regular:io.Fonts->AddFontDefault(),bold);
    csgo_icons::LoadFromResource(moduleHandle);
    win32Ready=ImGui_ImplWin32_Init(window);
    dxReady=win32Ready && ImGui_ImplDX11_Init(device.Get(),context.Get());
    texturesReady=dxReady && catalogue_images::InitializeDX11(device.Get(),root.u8string().c_str());
    if(!texturesReady) {Cleanup();return false;}
    SetLastError(0);
    oldWindowProc=reinterpret_cast<WNDPROC>(SetWindowLongPtrW(window,GWLP_WNDPROC,reinterpret_cast<LONG_PTR>(WindowProc)));
    if(!oldWindowProc) {Cleanup();return false;}
    activeChain=chain;
    runtimeState=2;
    return true;
}
void Draw(IDXGISwapChain* chain) {
    if(!target) {
        ComPtr<ID3D11Texture2D> buffer;
        if(FAILED(chain->GetBuffer(0,IID_PPV_ARGS(buffer.GetAddressOf()))) ||
           FAILED(device->CreateRenderTargetView(buffer.Get(),nullptr,target.GetAddressOf()))) return;
    }
    ContextScope current(ui);
    const int show=requestedMenu.exchange(-1);
    if(show>=0) menuVisible=show!=0;
    const bool focused=GetForegroundWindow()==gameWindow;
    const bool insert=(GetAsyncKeyState(VK_INSERT)&0x8000)!=0;
    if(focused && insert && !lastInsert) {menuVisible=!menuVisible;if(!menuVisible) SaveConfig();}
    lastInsert=insert;
    menu_input::Request(gameWindow,menuVisible && focused);
    if(focused && (GetAsyncKeyState(VK_END)&0x8000)) gArcticStopRequested=true;
    if(menuVisible && focused) ClipCursor(nullptr);
    ImGui::GetIO().MouseDrawCursor=menuVisible && focused;
    ImGui_ImplDX11_NewFrame();ImGui_ImplWin32_NewFrame();ImGui::NewFrame();
    base_ui::RenderWatermark(arctic_menu::miscShowFps);
    if(menuVisible) {
        GetArcticMenu()->OnRenderMenu(&menuVisible);
    }
    const auto misc=base_ui::GetLiveMiscSettings();
    const bool active=focused && !gArcticStopRequested.load();
    bunny_hop::SetContext(gameWindow,misc.bunnyHop && !gArcticStopRequested.load(),menuVisible || !focused);
    camera_runtime::SetOptions(active && misc.fovEnabled,misc.cameraFov,active && misc.thirdPerson);
    if(!gArcticStopRequested.load()) misc_runtime::Update(gameWindow,menuVisible);
    esp_overlay::Render(gameWindow);
    const bool inputBlocked=menuVisible || !focused || gArcticStopRequested.load();
    esp_overlay::UpdateTrigger(gameWindow,inputBlocked);
    esp_overlay::UpdateAim(gameWindow,inputBlocked);
    if(!inputBlocked)esp_overlay::DrawRecoilVisual(gameWindow);
    chams::Update();
    // UI/render thread only publishes atomic settings; exposure writes occur
    // in FrameStageNotify on the game thread, never in Present().
    night_mode::Configure(!gArcticStopRequested.load() && arctic_menu::nightModeEnabled,
                          arctic_menu::nightExposure);
    skin_runtime::Update();
    skin_changer::SyncLiveSelections();
    ImGui::Render();
    vertices=static_cast<unsigned>(ImGui::GetDrawData()->TotalVtxCount);
    // ImGui backs up shaders and pipeline state, but neither output attachments
    // nor the viewport, so both are preserved here.
    ID3D11RenderTargetView* oldTargets[D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT]{};
    ID3D11DepthStencilView* oldDepth=nullptr;
    context->OMGetRenderTargets(D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT,oldTargets,&oldDepth);
    D3D11_VIEWPORT oldViewport{};
    UINT viewportCount=1;
    context->RSGetViewports(&viewportCount,&oldViewport);
    // The bundled ImGui backend clears these three shader stages but does not
    // restore them. Preserve them here as well as its normal pipeline backup.
    ComPtr<ID3D11HullShader> hs;ComPtr<ID3D11DomainShader> ds;ComPtr<ID3D11ComputeShader> cs;
    ID3D11ClassInstance* hsInstances[256]{},*dsInstances[256]{},*csInstances[256]{};
    UINT hsCount=256,dsCount=256,csCount=256;
    context->HSGetShader(hs.GetAddressOf(),hsInstances,&hsCount);
    context->DSGetShader(ds.GetAddressOf(),dsInstances,&dsCount);
    context->CSGetShader(cs.GetAddressOf(),csInstances,&csCount);
    auto output=target.Get();
    context->OMSetRenderTargets(1,&output,nullptr);
    ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
    context->HSSetShader(hs.Get(),hsInstances,hsCount);
    context->DSSetShader(ds.Get(),dsInstances,dsCount);
    context->CSSetShader(cs.Get(),csInstances,csCount);
    for(UINT i=0;i<hsCount;++i) if(hsInstances[i]) hsInstances[i]->Release();
    for(UINT i=0;i<dsCount;++i) if(dsInstances[i]) dsInstances[i]->Release();
    for(UINT i=0;i<csCount;++i) if(csInstances[i]) csInstances[i]->Release();
    if(viewportCount) context->RSSetViewports(1,&oldViewport);
    context->OMSetRenderTargets(D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT,oldTargets,oldDepth);
    for(auto item:oldTargets) if(item) item->Release();
    if(oldDepth) oldDepth->Release();
    const bool screenshot=(GetAsyncKeyState(VK_F9)&0x8000)!=0;
    if(focused && menuVisible && screenshot && !lastScreenshot) {
        std::wstring saved;
        screenshotStatus=SaveInternalScreenshot(chain,device.Get(),context.Get(),saved)
            ? "Screenshot saved" : "Screenshot failed or backbuffer format unsupported";
    }
    lastScreenshot=screenshot;
    ++frames;
    if(ExitRequested()) gArcticStopRequested=true;
}
HRESULT STDMETHODCALLTYPE OnPresent(IDXGISwapChain* chain,UINT sync,UINT flags) {
    {
        std::lock_guard<std::recursive_mutex> lock(renderMutex);
        try {
            if(gArcticStopRequested.load()) {
                // Save once, then wait for the SDL input layer to release before
                // tearing down ImGui and COM state on this thread.
                if(!stopBegun) {stopBegun=true;SaveConfig();menu_input::Request(gameWindow,false);}
                if(menu_input::Released()) {
                    if(ui) Cleanup();
                    runtimeState=3;
                }
            } else if(!(flags&DXGI_PRESENT_TEST)) {
                DXGI_SWAP_CHAIN_DESC desc{};
                if(SUCCEEDED(chain->GetDesc(&desc)) && desc.OutputWindow &&
                   ((activeChain==chain) || (!activeChain && desc.OutputWindow==LocateGame()))) {
                    if(ui || Initialize(chain,desc.OutputWindow)) Draw(chain);
                }
            }
        } catch(...) {gArcticStopRequested=true;runtimeState=4;}
    }
    // Never hold our UI lock while Present waits on the game's message thread.
    const HRESULT result=originalPresent(chain,sync,flags);
    if(result==DXGI_ERROR_DEVICE_REMOVED || result==DXGI_ERROR_DEVICE_RESET) {
        std::lock_guard<std::recursive_mutex> lock(renderMutex);
        if(chain==activeChain) {
            menu_input::Request(gameWindow,false);
            if(menu_input::Released()) {Cleanup();runtimeState=gArcticStopRequested.load()?3:1;}
        }
    }
    return result;
}
HRESULT STDMETHODCALLTYPE OnResize(IDXGISwapChain* chain,UINT count,UINT width,UINT height,DXGI_FORMAT format,UINT flags) {
    std::lock_guard<std::recursive_mutex> lock(renderMutex);
    if(chain==activeChain) target.Reset();
    return originalResize(chain,count,width,height,format,flags);
}
bool FindMethods() {
    // Derive the probe class from the module base so it differs per load.
    wchar_t className[32]{};
    swprintf_s(className,L"p%llx",static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(moduleHandle))&0xFFFFFF);
    WNDCLASSW cls{};cls.hInstance=moduleHandle;cls.lpfnWndProc=DefWindowProcW;cls.lpszClassName=className;
    if(!RegisterClassW(&cls)) return false;
    HWND window=CreateWindowW(cls.lpszClassName,L"",WS_OVERLAPPEDWINDOW,0,0,32,32,nullptr,nullptr,moduleHandle,nullptr);
    DXGI_SWAP_CHAIN_DESC desc{};
    desc.BufferDesc.Format=DXGI_FORMAT_R8G8B8A8_UNORM;desc.SampleDesc.Count=1;
    desc.BufferUsage=DXGI_USAGE_RENDER_TARGET_OUTPUT;desc.BufferCount=1;desc.OutputWindow=window;desc.Windowed=TRUE;
    ComPtr<IDXGISwapChain> chain;ComPtr<ID3D11Device> probeDevice;ComPtr<ID3D11DeviceContext> probeContext;
    HRESULT hr=window ? D3D11CreateDeviceAndSwapChain(nullptr,D3D_DRIVER_TYPE_HARDWARE,nullptr,0,nullptr,0,D3D11_SDK_VERSION,
        &desc,chain.GetAddressOf(),probeDevice.GetAddressOf(),nullptr,probeContext.GetAddressOf()) : E_FAIL;
    if(SUCCEEDED(hr)) {
        auto table=*reinterpret_cast<void***>(chain.Get());
        presentAddress=table[8];resizeAddress=table[13];
    }
    probeContext.Reset();probeDevice.Reset();chain.Reset();
    if(window) DestroyWindow(window);
    UnregisterClassW(cls.lpszClassName,moduleHandle);
    return SUCCEEDED(hr);
}
}

extern "C" __declspec(noinline) unsigned ArcticRuntimeState(){return runtimeState.load();}
extern "C" __declspec(noinline) unsigned ArcticRenderedFrames(){return frames.load();}
extern "C" __declspec(noinline) unsigned ArcticDrawVertices(){return vertices.load();}
extern "C" __declspec(noinline) void ArcticSetMenuVisible(BOOL visible){requestedMenu=visible?1:0;}

// Both module definitions bind ordinal 1 to this entry point.
extern "C" __declspec(noinline) void Dx11Refl() {}

// False allows DllMain's worker to release the loader reference and exit.
// True conservatively retains the DLL if outstanding callbacks cannot be ruled
// out; the module is pinned so the still-running worker is never unmapped.
bool RunArcticInternal(HMODULE module) {
    moduleHandle=module;
    LoadConfig();
    misc_runtime::EnsureHitSoundFolder();
    if(gArcticStopRequested.load()) {runtimeState=3;return false;}
    const void* offsetsData=nullptr;
    std::size_t offsetsBytes=0;
    const bool offsetsLoaded=resources::Load(module,IDR_RUNTIME_OFFSETS,offsetsData,offsetsBytes);
    const auto* offsets=offsetsLoaded ? static_cast<const char*>(offsetsData) : nullptr;
    const auto offsetModulesReady=[] {
        return GetModuleHandleW(L"client.dll") && GetModuleHandleW(L"engine2.dll") &&
            GetModuleHandleW(L"schemasystem.dll");
    };
    const bool scannedAtStartup=offsetModulesReady();
    if(scannedAtStartup) runtime_offsets::Refresh(offsets,offsetsBytes);
    if(!FindMethods() || MH_Initialize()!=MH_OK) {runtimeState=4;return false;}
    if(MH_CreateHook(presentAddress,reinterpret_cast<void*>(OnPresent),reinterpret_cast<void**>(&originalPresent))!=MH_OK ||
       MH_CreateHook(resizeAddress,reinterpret_cast<void*>(OnResize),reinterpret_cast<void**>(&originalResize))!=MH_OK) {
        MH_Uninitialize();runtimeState=4;return false;
    }
    runtimeState=1;
    if(MH_EnableHook(resizeAddress)!=MH_OK) {MH_Uninitialize();runtimeState=4;return false;}
    if(MH_EnableHook(presentAddress)!=MH_OK) {
        MH_DisableHook(resizeAddress);runtimeState=4;return true;
    }
    menu_input::Install();
    // Use the existing authenticated loopback GSI server for map identity.
    // Start() only binds the listener; ExportConfig() writes the .cfg that makes
    // the game send anything, without which every payload fails the token check.
    // Stop it on every worker exit, before the DLL can be unloaded.
    struct GsiLifetime {
        GsiLifetime(){Gsi().Start();try {Gsi().ExportConfig();} catch(...) {}}
        ~GsiLifetime(){Gsi().Stop();}
    } gsiLifetime;
    ULONGLONG nextOffsetScan=scannedAtStartup ? GetTickCount64()+1000 : 0;
    while(!gArcticStopRequested.load()) {
        if(GetTickCount64()>=nextOffsetScan) {
            if(offsetModulesReady()) {
                runtime_offsets::Refresh(offsets,offsetsBytes);
                nextOffsetScan=GetTickCount64()+1000;
            } else {
                // Let Refresh invalidate the published snapshot on module unload.
                runtime_offsets::Refresh(offsets,offsetsBytes);
                nextOffsetScan=GetTickCount64()+100;
            }
        }
        esp_overlay::MaintainTriggerInput();
        bunny_hop::Maintain();
        camera_runtime::Maintain();
        Sleep(20);
    }
    const bool bhopRemoved=bunny_hop::Stop();
    const bool cameraRemoved=camera_runtime::Stop();
    // Cleanup must run on the render thread that owns the ImGui and COM state.
    // If presentation has stopped, retain callbacks until a frame can clean up.
    for(;;) {
        {
            std::lock_guard<std::recursive_mutex> lock(renderMutex);
            if(!ui) break;
        }
        Sleep(20);
    }
    const bool presentRemoved=MH_DisableHook(presentAddress)==MH_OK;
    const bool resizeRemoved=MH_DisableHook(resizeAddress)==MH_OK;
    const bool mouseRemoved=menu_input::Disable();
    const bool skinsRemoved=skin_runtime::Stop();
    const bool chamsRemoved=chams::Stop();
    runtimeState=3;
    if(presentRemoved && resizeRemoved && mouseRemoved && chamsRemoved && skinsRemoved && bhopRemoved && cameraRemoved && !windowCallbackRetained &&
       WaitForModuleCallbacks(module,10000) && MH_Uninitialize()==MH_OK) return false;
    runtimeState=5;
    try {
        const auto folder=ConfigDirectory();std::filesystem::create_directories(folder);
        std::ofstream(folder/"internal-stop.txt") << "Arctic stopped but remains loaded: a hook/window handler or thread stack could not be cleared. Restart the host to remove it.\n";
    } catch(...) {}
    // Raise the loader reference so the image cannot be unmapped while this
    // thread is still alive, then block forever. Returning here would let
    // DllMain's timeout expire and unload us mid-spin.
    HMODULE pinned=nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_PIN | GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,
        reinterpret_cast<LPCWSTR>(&RunArcticInternal),&pinned);
    for(;;) Sleep(1000);
}
