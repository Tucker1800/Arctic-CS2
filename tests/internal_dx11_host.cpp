#include <windows.h>
#include <d3d11.h>
#include <d3dcompiler.h>
#include <wrl/client.h>
#include <cstdio>
#include <cstdlib>
#pragma comment(lib,"d3d11.lib")
#pragma comment(lib,"d3dcompiler.lib")
#pragma comment(lib,"user32.lib")
using Microsoft::WRL::ComPtr;
int wmain(int argc,wchar_t** argv) {
    if(argc!=2) return 2;
    SetErrorMode(SEM_FAILCRITICALERRORS|SEM_NOGPFAULTERRORBOX);
    HINSTANCE instance=GetModuleHandleW(nullptr);
    WNDCLASSW cls{};cls.hInstance=instance;cls.lpfnWndProc=DefWindowProcW;cls.lpszClassName=L"SDL_app";
    RegisterClassW(&cls);
    HWND window=CreateWindowW(cls.lpszClassName,L"Counter-Strike 2 - Arctic isolated DX11 test",WS_OVERLAPPEDWINDOW,
        50,50,640,480,nullptr,nullptr,instance,nullptr);
    if(!window) return 3;
    ShowWindow(window,SW_SHOWNOACTIVATE);
    DXGI_SWAP_CHAIN_DESC desc{};desc.BufferDesc.Format=DXGI_FORMAT_R8G8B8A8_UNORM;desc.SampleDesc.Count=1;
    desc.BufferCount=1;desc.BufferUsage=DXGI_USAGE_RENDER_TARGET_OUTPUT;desc.OutputWindow=window;desc.Windowed=TRUE;
    ComPtr<IDXGISwapChain> chain;ComPtr<ID3D11Device> device;ComPtr<ID3D11DeviceContext> context;
    if(FAILED(D3D11CreateDeviceAndSwapChain(nullptr,D3D_DRIVER_TYPE_HARDWARE,nullptr,0,nullptr,0,D3D11_SDK_VERSION,
        &desc,chain.GetAddressOf(),device.GetAddressOf(),nullptr,context.GetAddressOf()))) return 4;
    ComPtr<ID3DBlob> shaderCode;
    const char shaderSource[]="[numthreads(1,1,1)] void main() {}";
    if(FAILED(D3DCompile(shaderSource,sizeof(shaderSource),nullptr,nullptr,nullptr,"main","cs_5_0",0,0,shaderCode.GetAddressOf(),nullptr))) return 16;
    ComPtr<ID3D11ComputeShader> sentinelShader;
    if(FAILED(device->CreateComputeShader(shaderCode->GetBufferPointer(),shaderCode->GetBufferSize(),nullptr,sentinelShader.GetAddressOf()))) return 17;
    HMODULE dll=LoadLibraryW(argv[1]);if(!dll){std::printf("Load failed %lu\n",GetLastError());return 5;}
    // Hold a test-owned reference, even when startup rejects this host.
    HMODULE held=LoadLibraryW(argv[1]);if(!held) return 6;
    auto state=reinterpret_cast<unsigned(*)()>(GetProcAddress(dll,"ArcticRuntimeState"));
    auto frames=reinterpret_cast<unsigned(*)()>(GetProcAddress(dll,"ArcticRenderedFrames"));
    auto stop=reinterpret_cast<void(*)()>(GetProcAddress(dll,"ArcticRequestStop"));
    auto vertices=reinterpret_cast<unsigned(*)()>(GetProcAddress(dll,"ArcticDrawVertices"));
    auto menu=reinterpret_cast<void(*)(BOOL)>(GetProcAddress(dll,"ArcticSetMenuVisible"));
    if(!state || !frames || !stop || !menu || !vertices) return 7;
    menu(TRUE);
    auto present=[&] {
        MSG message{};while(PeekMessageW(&message,nullptr,0,0,PM_REMOVE)){TranslateMessage(&message);DispatchMessageW(&message);}
        ComPtr<ID3D11Texture2D> buffer;ComPtr<ID3D11RenderTargetView> target;
        if(FAILED(chain->GetBuffer(0,IID_PPV_ARGS(buffer.GetAddressOf()))) ||
           FAILED(device->CreateRenderTargetView(buffer.Get(),nullptr,target.GetAddressOf()))) return false;
        auto output=target.Get();context->OMSetRenderTargets(1,&output,nullptr);
        const float color[]{0.06f,0.10f,0.14f,1.f};context->ClearRenderTargetView(output,color);
        context->CSSetShader(sentinelShader.Get(),nullptr,0);
        const HRESULT result=chain->Present(0,0);
        ComPtr<ID3D11ComputeShader> afterShader;
        context->CSGetShader(afterShader.GetAddressOf(),nullptr,nullptr);
        if(afterShader.Get()!=sentinelShader.Get()) {std::puts("FAIL: compute shader not restored");return false;}
        ComPtr<ID3D11RenderTargetView> after;
        context->OMGetRenderTargets(1,after.GetAddressOf(),nullptr);
        if(after.Get()!=output) {std::puts("FAIL: output attachment not restored");return false;}
        context->OMSetRenderTargets(0,nullptr,nullptr);
        return SUCCEEDED(result);
    };
    const auto deadline=GetTickCount64()+12000;
    while(frames()<30 && GetTickCount64()<deadline && state()!=4) {
        if(!present()) return 8;Sleep(10);
    }
    if(state()!=2 || frames()<30) {std::printf("FAIL: state=%u frames=%u\n",state(),frames());stop();return 9;}
    if(vertices()<1000) {std::printf("FAIL: menu not rendered (%u vertices)\n",vertices());return 18;}
    const unsigned before=frames();
    if(FAILED(chain->ResizeBuffers(0,800,600,DXGI_FORMAT_UNKNOWN,0))) {std::puts("FAIL: resize");return 10;}
    for(int i=0;i<10;++i) if(!present()) return 11;
    if(frames()<before+10) return 12;
    stop();
    for(int i=0;i<100 && state()!=3;++i){present();Sleep(10);}
    if(state()!=3) {std::puts("FAIL: stop");return 13;}
    const unsigned stoppedFrames=frames();
    for(int i=0;i<10;++i) {if(!present()) return 14;Sleep(10);}
    if(frames()!=stoppedFrames || GetWindowLongPtrW(window,GWLP_WNDPROC)!=reinterpret_cast<LONG_PTR>(DefWindowProcW)) return 15;
    // Drop our extra testing reference. From here do not call any DLL exports.
    // Its worker must release the remaining loader reference after stack drain.
    FreeLibrary(held);
    const auto unloadDeadline=GetTickCount64()+15000;
    while(GetModuleHandleW(L"ArcticCS2Internal.dll") && GetTickCount64()<unloadDeadline) {
        if(!present()) return 19;
        Sleep(20);
    }
    if(GetModuleHandleW(L"ArcticCS2Internal.dll")) {std::puts("FAIL: DLL remained loaded");return 20;}
    for(int i=0;i<30;++i) if(!present()) return 21;
    std::printf("PASS: %u internal menu frames, resize, state restoration, DLL unloaded, 30 further host frames\n",stoppedFrames);
    DestroyWindow(window);UnregisterClassW(cls.lpszClassName,instance);
    return 0;
}
