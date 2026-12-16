#include "Spectator_esp.hpp"

#include <windows.h>
#include <winhttp.h>
#pragma comment(lib, "winhttp.lib")

#include <thread>
#include <chrono>
#include <cstring>

#include "imgui.h"


namespace {

constexpr std::uint32_t k_team_spectator = 1; // TEAM_SPECTATOR
constexpr float k_avatar = 34.f;
constexpr float k_row_h = 44.f;
constexpr float k_pad = 8.f;
constexpr float k_header_h = 26.f;
constexpr float k_rounding = 6.f;

// ---------- tiny synchronous HTTP (WinHTTP) ----------
std::string http_get(const std::wstring& url) {
    std::string out;
    URL_COMPONENTS uc{};
    uc.dwStructSize = sizeof(uc);
    wchar_t host[256]{};
    wchar_t path[2048]{};
    uc.lpszHostName = host;
    uc.dwHostNameLength = 255;
    uc.lpszUrlPath = path;
    uc.dwUrlPathLength = 2047;
    if (!WinHttpCrackUrl(url.c_str(), 0, 0, &uc))
        return out;

    HINTERNET s = WinHttpOpen(L"Arctic/1.0", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME,
                              WINHTTP_NO_PROXY_BYPASS, 0);
    if (!s)
        return out;
    WinHttpSetTimeouts(s, 3000, 3000, 3000, 4000);

    HINTERNET c = WinHttpConnect(s, host, uc.nPort, 0);
    HINTERNET r = c ? WinHttpOpenRequest(c, L"GET", path, nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                                         (uc.nScheme == INTERNET_SCHEME_HTTPS) ? WINHTTP_FLAG_SECURE : 0)
                    : nullptr;

    if (r && WinHttpSendRequest(r, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) &&
        WinHttpReceiveResponse(r, nullptr)) {
        DWORD avail = 0;
        do {
            avail = 0;
            if (!WinHttpQueryDataAvailable(r, &avail) || !avail)
                break;
            std::string chunk(avail, '\0');
            DWORD read = 0;
            if (!WinHttpReadData(r, chunk.data(), avail, &read))
                break;
            chunk.resize(read);
            out += chunk;
            if (out.size() > 4 * 1024 * 1024)
                break; // safety cap
        } while (avail > 0);
    }
    if (r)
        WinHttpCloseHandle(r);
    if (c)
        WinHttpCloseHandle(c);
    WinHttpCloseHandle(s);
    return out;
}

std::string avatar_url_for(std::uint64_t steam_id) {
    // public profile XML, no API key required
    std::wstring profile = L"https://steamcommunity.com/profiles/" + std::to_wstring(steam_id) + L"/?xml=1";
    std::string xml = http_get(profile);
    const char* tag = "<avatarFull><![CDATA[";
    auto a = xml.find(tag);
    if (a == std::string::npos)
        return {};
    a += std::strlen(tag);
    auto b = xml.find("]]>", a);
    if (b == std::string::npos)
        return {};
    return xml.substr(a, b - a);
}

bool make_texture(ID3D11Device* dev, const std::uint8_t* rgba, int w, int h, ID3D11ShaderResourceView** out) {
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = w;
    desc.Height = h;
    desc.MipLevels = 1;
    desc.ArraySize = 1;
    desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.Usage = D3D11_USAGE_DEFAULT;
    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;

    D3D11_SUBRESOURCE_DATA sd{};
    sd.pSysMem = rgba;
    sd.SysMemPitch = static_cast<UINT>(w * 4);

    ID3D11Texture2D* tex = nullptr;
    if (FAILED(dev->CreateTexture2D(&desc, &sd, &tex)))
        return false;

    D3D11_SHADER_RESOURCE_VIEW_DESC sv{};
    sv.Format = desc.Format;
    sv.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
    sv.Texture2D.MipLevels = 1;

    HRESULT hr = dev->CreateShaderResourceView(tex, &sv, out);
    tex->Release();
    return SUCCEEDED(hr);
}

ImTextureID to_id(ID3D11ShaderResourceView* srv) {
#if defined(ImTextureID_Invalid) || IMGUI_VERSION_NUM >= 19100
    return static_cast<ImTextureID>(reinterpret_cast<std::uintptr_t>(srv));
#else
    return reinterpret_cast<ImTextureID>(srv);
#endif
}

} // namespace

// ---------- download worker ----------
static void fetch_avatar_worker(c_spectator_esp* self, std::uint64_t id);

// ---------- public ----------

void c_spectator_esp::on_render() {
    if (!enabled)
        return;

    static auto last_collect = std::chrono::steady_clock::now();
    auto now = std::chrono::steady_clock::now();
    if (now - last_collect > std::chrono::milliseconds(250)) {
        collect();
        last_collect = now;
    }

    pump_avatar_uploads();

    std::vector<spectator_info> snapshot;
    {
        std::lock_guard<std::mutex> lk(m_dl_mtx);
        snapshot = m_cached; // see note below if you want to guard this
    }
    if (snapshot.empty())
        return;

    draw_panel(snapshot);
}
