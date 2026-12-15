#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "PreviewPanel.h"
#include "imgui_impl_dx11.h"
#include "imgui_impl_win32.h"
#include <fstream>
#include <string>

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND, UINT, WPARAM, LPARAM);
namespace {
using namespace form;
LRESULT CALLBACK windowProc(HWND wnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (ImGui::GetCurrentContext() && ImGui_ImplWin32_WndProcHandler(wnd, msg, wp, lp))
        return 1;
    if (msg == WM_GETMINMAXINFO) {
        ((MINMAXINFO *)lp)->ptMinTrackSize = {780, 680};
        return 0;
    }
    if (msg == WM_CLOSE) {
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(wnd, msg, wp, lp);
}
ImFont *configure() {
    auto &io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    auto &style = ImGui::GetStyle();
    style.WindowPadding = {22, 19};
    style.FramePadding = {9, 6};
    style.FrameRounding = 6;
    style.ItemSpacing = {8, 9};
    style.ChildRounding = 14;
    style.GrabRounding = 4;
    style.GrabMinSize = 7;
    style.PopupRounding = 9;
    style.ScrollbarSize = 9;
    style.WindowBorderSize = 0;
    style.FontSizeBase = 16;
    auto set = [&](int k, ImU32 c) { style.Colors[k] = ImGui::ColorConvertU32ToFloat4(c); };
    set(ImGuiCol_WindowBg, IM_COL32(13, 14, 19, 255));
    set(ImGuiCol_Text, pale);
    set(ImGuiCol_TextDisabled, dim);
    set(ImGuiCol_CheckMark, pink);
    set(ImGuiCol_SliderGrab, pink);
    set(ImGuiCol_SliderGrabActive, IM_COL32(255, 114, 155, 255));
    set(ImGuiCol_Border, line);
    set(ImGuiCol_PopupBg, IM_COL32(26, 27, 36, 255));
    for (int k : {ImGuiCol_FrameBg, ImGuiCol_Button})
        set(k, IM_COL32(42, 44, 54, 255));
    for (int k : {ImGuiCol_FrameBgHovered, ImGuiCol_ButtonHovered})
        set(k, IM_COL32(58, 60, 73, 255));
    for (int k : {ImGuiCol_FrameBgActive, ImGuiCol_ButtonActive, ImGuiCol_HeaderActive})
        set(k, IM_COL32(122, 34, 72, 255));
    set(ImGuiCol_HeaderHovered, IM_COL32(74, 36, 58, 255));
    set(ImGuiCol_Header, IM_COL32(87, 27, 55, 255));
    set(ImGuiCol_Separator, line);
    char root[MAX_PATH] = {};
    GetWindowsDirectoryA(root, MAX_PATH);
    auto font = [&](const char *name) -> ImFont * {
        auto path = std::string(root) + "\\Fonts\\" + name;
        if (GetFileAttributesA(path.c_str()) == INVALID_FILE_ATTRIBUTES)
            return nullptr;
        return io.Fonts->AddFontFromFileTTF(path.c_str(), 16);
    };
    if (!font("segoeui.ttf"))
        io.Fonts->AddFontDefault();
    return font("seguisb.ttf");
}

struct Display {
    ComPtr<ID3D11Device> dev;
    ComPtr<ID3D11DeviceContext> ctx;
    ComPtr<IDXGISwapChain> chain;
    ComPtr<ID3D11Texture2D> surface;
    ComPtr<ID3D11RenderTargetView> target;
    UINT w = 0, h = 0;
    void init(HWND hwnd) {
        DXGI_SWAP_CHAIN_DESC sd = {};
        sd.BufferCount = 2;
        sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        sd.OutputWindow = hwnd;
        sd.SampleDesc.Count = 1;
        sd.Windowed = TRUE;
        sd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;
        auto create = [&](D3D_DRIVER_TYPE driver) {
            return D3D11CreateDeviceAndSwapChain(
                nullptr, driver, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, hwnd ? &sd : nullptr,
                hwnd ? chain.ReleaseAndGetAddressOf() : nullptr, dev.ReleaseAndGetAddressOf(), nullptr,
                ctx.ReleaseAndGetAddressOf());
        };
        if (!hwnd || FAILED(create(D3D_DRIVER_TYPE_HARDWARE)))
            check(create(D3D_DRIVER_TYPE_WARP));
    }
    void fit(UINT x, UINT y) {
        if (x == w && y == h)
            return;
        ctx->OMSetRenderTargets(0, nullptr, nullptr);
        target.Reset();
        surface.Reset();
        if (chain) {
            check(chain->ResizeBuffers(0, x, y, DXGI_FORMAT_UNKNOWN, 0));
            check(chain->GetBuffer(0, IID_PPV_ARGS(surface.GetAddressOf())));
        } else {
            D3D11_TEXTURE2D_DESC desc = {};
            desc.Width = x;
            desc.Height = y;
            desc.ArraySize = desc.MipLevels = 1;
            desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
            desc.SampleDesc.Count = 1;
            desc.BindFlags = D3D11_BIND_RENDER_TARGET;
            check(dev->CreateTexture2D(&desc, nullptr, &surface));
        }
        check(dev->CreateRenderTargetView(surface.Get(), nullptr, &target));
        w = x;
        h = y;
    }
    void finish() {
        ImGui::Render();
        ctx->OMSetRenderTargets(1, target.GetAddressOf(), nullptr);
        const float black[4] = {0, 0, 0, 1};
        ctx->ClearRenderTargetView(target.Get(), black);
        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
        if (chain)
            check(chain->Present(1, 0));
    }
    // Save the test framebuffer, never the desktop.
    void capture(const char *name) {
        D3D11_TEXTURE2D_DESC desc;
        surface->GetDesc(&desc);
        desc.BindFlags = 0;
        desc.Usage = D3D11_USAGE_STAGING;
        desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        ComPtr<ID3D11Texture2D> copy;
        check(dev->CreateTexture2D(&desc, nullptr, &copy));
        ctx->CopyResource(copy.Get(), surface.Get());
        D3D11_MAPPED_SUBRESOURCE data = {};
        check(ctx->Map(copy.Get(), 0, D3D11_MAP_READ, 0, &data));
        BITMAPFILEHEADER fh = {};
        fh.bfType = 0x4d42;
        fh.bfOffBits = sizeof(fh) + sizeof(BITMAPINFOHEADER);
        fh.bfSize = fh.bfOffBits + w * h * 4;
        BITMAPINFOHEADER ih = {};
        ih.biSize = sizeof(ih);
        ih.biWidth = LONG(w);
        ih.biHeight = -LONG(h);
        ih.biPlanes = 1;
        ih.biBitCount = 32;
        std::ofstream out(name, std::ios::binary);
        out.write((char *)&fh, sizeof(fh));
        out.write((char *)&ih, sizeof(ih));
        std::vector<unsigned char> row(w * 4);
        for (UINT y = 0; y < h; y++) {
            memcpy(row.data(), (unsigned char *)data.pData + y * data.RowPitch, w * 4);
            for (UINT x = 0; x < w; x++)
                std::swap(row[4 * x], row[4 * x + 2]);
            out.write((char *)row.data(), row.size());
        }
        ctx->Unmap(copy.Get(), 0);
        if (!out)
            throw std::runtime_error("Cannot save test frame");
    }
};
void test(Display &display, PreviewPanel &panel, ImFont *font) {
    auto &io = ImGui::GetIO();
    io.ConfigInputTrickleEventQueue = false;
    display.fit(1000, 760);
    auto frame = [&]() {
        io.DisplaySize = {float(display.w), float(display.h)};
        io.DeltaTime = 1 / 60.f;
        ImGui_ImplDX11_NewFrame();
        ImGui::NewFrame();
        panel.draw(display.dev.Get(), display.ctx.Get(), font);
        bool popup = ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopup);
        display.finish();
        return popup;
    };
    auto require = [](bool result, const char *why) {
        if (!result)
            throw std::runtime_error(why);
    };
    frame();
    frame();
    display.capture("preview.bmp");
    auto &s = panel.state;
    auto p = panel.labelCenter(0);
    float start = s.view.yaw;
    io.AddMousePosEvent(p.x, p.y);
    frame();
    io.AddMouseButtonEvent(0, true);
    frame();
    io.AddMousePosEvent(p.x + 46, p.y + 33);
    frame();
    io.AddMouseButtonEvent(0, false);
    frame();
    require(std::abs(panel.labelCenter(0).x - p.x - 46) < 2 && s.view.yaw == start,
            "Label drag affected camera or missed");
    io.AddMouseWheelEvent(0, 1);
    frame();
    require(s.labels[0].size == 17 && s.view.zoom == 1, "Label wheel affected camera or missed");
    io.AddMousePosEvent(300, 320);
    frame();
    io.AddMouseButtonEvent(0, true);
    frame();
    io.AddMousePosEvent(420, 350);
    frame();
    io.AddMouseButtonEvent(0, false);
    frame();
    require(s.view.yaw != start && s.labels[0].size == 17, "Orbit failed");
    io.AddMouseWheelEvent(0, 1);
    frame();
    require(s.view.zoom > 1, "Scene zoom failed");
    s.motion = Stride;
    s.time = .45f;
    display.fit(850, 680);
    frame();
    frame();
    display.capture("orbit.bmp");
    p = panel.labelCenter(1);
    io.AddMousePosEvent(p.x, p.y);
    frame();
    io.AddMouseButtonEvent(1, true);
    frame();
    io.AddMouseButtonEvent(1, false);
    require(frame() && s.selected == 1, "Context editor failed");
    frame();
    display.capture("options.bmp");
    std::ofstream("test.txt")
        << "PASS: D3D11 WARP, label drag, label size, orbit, zoom, resize, context editor\n";
}
int run(bool testing) {
    HWND hwnd = nullptr;
    if (!testing) {
        ImGui_ImplWin32_EnableDpiAwareness();
        WNDCLASSW wc = {};
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.lpszClassName = L"MannequinStudioWindow";
        wc.lpfnWndProc = windowProc;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        if (!RegisterClassW(&wc))
            throw std::runtime_error("Window class failed");
        RECT rc = {0, 0, 1000, 760};
        AdjustWindowRect(&rc, WS_OVERLAPPEDWINDOW, FALSE);
        hwnd = CreateWindowW(wc.lpszClassName, L"Mannequin preview", WS_OVERLAPPEDWINDOW, CW_USEDEFAULT,
                             CW_USEDEFAULT, rc.right - rc.left, rc.bottom - rc.top, nullptr, nullptr,
                             wc.hInstance, nullptr);
        if (!hwnd)
            throw std::runtime_error("Cannot create window");
    }
    Display display;
    display.init(hwnd);
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImFont *font = configure();
    if (hwnd && !ImGui_ImplWin32_Init(hwnd))
        throw std::runtime_error("Win32 backend failed");
    if (!ImGui_ImplDX11_Init(display.dev.Get(), display.ctx.Get()))
        throw std::runtime_error("DX11 backend failed");
    PreviewPanel panel;
    if (testing)
        test(display, panel, font);
    else {
        ShowWindow(hwnd, SW_SHOWDEFAULT);
        MSG msg = {};
        while (msg.message != WM_QUIT) {
            while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
                if (msg.message == WM_QUIT)
                    break;
                TranslateMessage(&msg);
                DispatchMessageW(&msg);
            }
            if (msg.message == WM_QUIT)
                break;
            RECT r = {};
            GetClientRect(hwnd, &r);
            if (IsIconic(hwnd) || !r.right || !r.bottom) {
                Sleep(50);
                continue;
            }
            display.fit(UINT(r.right), UINT(r.bottom));
            ImGui_ImplDX11_NewFrame();
            ImGui_ImplWin32_NewFrame();
            ImGui::NewFrame();
            panel.draw(display.dev.Get(), display.ctx.Get(), font);
            display.finish();
        }
    }
    ImGui_ImplDX11_Shutdown();
    if (hwnd)
        ImGui_ImplWin32_Shutdown();
    ImGui::DestroyContext();
    if (hwnd)
        DestroyWindow(hwnd);
    return 0;
}
} // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR args, int) {
    bool testing = std::wstring(args) == L"--test";
    try {
        return run(testing);
    } catch (const std::exception &e) {
        if (testing)
            std::ofstream("test.txt") << "FAIL: " << e.what();
        else
            MessageBoxA(nullptr, e.what(), "Mannequin preview", MB_ICONERROR);
        return 1;
    }
}
