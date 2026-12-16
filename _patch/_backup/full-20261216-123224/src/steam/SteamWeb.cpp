#include <string.h>
#include "SteamWeb.hpp"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <cstdio>
#include <cstring>
#include <thread>
#include <chrono>

namespace steam {
namespace {

HMODULE steam_module() {
    static HMODULE mod = []() -> HMODULE {
        HMODULE m = GetModuleHandleA("steam_api64.dll");
        if (!m)
            m = GetModuleHandleA("steam_api.dll");
        return m;
    }();
    return mod;
}

int steam_pipe() {
    static int pipe = []() -> int {
        HMODULE m = steam_module();
        if (!m)
            return 0;
        using fn_t = int (*)();
        auto f = reinterpret_cast<fn_t>(GetProcAddress(m, "SteamAPI_GetHSteamPipe"));
        if (!f)
            return 0;
        return f();
    }();
    return pipe;
}

template <typename Fn> Fn sym(const char* name) {
    HMODULE m = steam_module();
    if (!m)
        return nullptr;
    return reinterpret_cast<Fn>(GetProcAddress(m, name));
}

// Resolves e.g. SteamAPI_SteamHTTP_v003(pipe). The accessor ignores an extra
// int argument if that SDK build declares it with no parameters, so this is safe.
void* flat_interface(const char* base, const int* versions, int count) {
    HMODULE m = steam_module();
    int pipe = steam_pipe();
    if (!m || !pipe)
        return nullptr;
    char name[64];
    using acc_t = void* (*)(int);
    for (int i = 0; i < count; ++i) {
        std::snprintf(name, sizeof name, "%s_v%03d", base, versions[i]);
        auto acc = reinterpret_cast<acc_t>(GetProcAddress(m, name));
        if (!acc)
            continue;
        void* p = acc(pipe);
        if (p)
            return p;
    }
    return nullptr;
}

using SteamAPICall_t = std::uint64_t;
enum { kMethodGet = 0, kMethodPost = 2 };

struct http_api_t {
    void* self = nullptr;
    std::uint32_t (*create)(void*, int, const char*);
    bool (*set_header)(void*, std::uint32_t, const char*, const char*);
    bool (*set_timeout)(void*, std::uint32_t, std::uint32_t);
    bool (*raw_post)(void*, std::uint32_t, const char*, const void*, std::uint32_t);
    bool (*send)(void*, std::uint32_t, SteamAPICall_t*);
    bool (*body_size)(void*, std::uint32_t, std::uint32_t*);
    bool (*body_data)(void*, std::uint32_t, std::uint8_t*, std::uint32_t);
    bool (*hdr_size)(void*, std::uint32_t, const char*, std::uint32_t*);
    bool (*hdr_value)(void*, std::uint32_t, const char*, std::uint8_t*, std::uint32_t);
    void (*release)(void*, std::uint32_t);
};

const http_api_t& http_api() {
    static const http_api_t api = [] {
        http_api_t a{};
        static const int vers[] = {3, 2, 1};
        a.self = flat_interface("SteamAPI_SteamHTTP", vers, 3);
        if (!a.self)
            return a;
        a.create = sym<decltype(a.create)>("SteamAPI_ISteamHTTP_CreateHTTPRequest");
        a.set_header = sym<decltype(a.set_header)>("SteamAPI_ISteamHTTP_SetHTTPRequestHeaderValue");
        a.set_timeout = sym<decltype(a.set_timeout)>("SteamAPI_ISteamHTTP_SetHTTPRequestNetworkActivityTimeout");
        a.raw_post = sym<decltype(a.raw_post)>("SteamAPI_ISteamHTTP_SetHTTPRequestRawPostBody");
        a.send = sym<decltype(a.send)>("SteamAPI_ISteamHTTP_SendHTTPRequest");
        a.body_size = sym<decltype(a.body_size)>("SteamAPI_ISteamHTTP_GetHTTPResponseBodySize");
        a.body_data = sym<decltype(a.body_data)>("SteamAPI_ISteamHTTP_GetHTTPResponseBodyData");
        a.hdr_size = sym<decltype(a.hdr_size)>("SteamAPI_ISteamHTTP_GetHTTPResponseHeaderSize");
        a.hdr_value = sym<decltype(a.hdr_value)>("SteamAPI_ISteamHTTP_GetHTTPResponseHeaderValue");
        a.release = sym<decltype(a.release)>("SteamAPI_ISteamHTTP_ReleaseHTTPRequest");
        return a;
    }();
    return api;
}

struct friends_api_t {
    void* self = nullptr;
    int (*avatar_medium)(void*, std::uint64_t);
    int (*avatar_small)(void*, std::uint64_t);
    const char* (*persona)(void*);
    const char* (*friend_persona)(void*, std::uint64_t);
};

const friends_api_t& friends_api() {
    static const friends_api_t api = [] {
        friends_api_t a{};
        static const int vers[] = {18, 17, 16, 15};
        a.self = flat_interface("SteamAPI_SteamFriends", vers, 4);
        if (!a.self)
            return a;
        a.avatar_medium = sym<decltype(a.avatar_medium)>("SteamAPI_ISteamFriends_GetMediumFriendAvatar");
        a.avatar_small = sym<decltype(a.avatar_small)>("SteamAPI_ISteamFriends_GetSmallFriendAvatar");
        a.persona = sym<decltype(a.persona)>("SteamAPI_ISteamFriends_GetPersonaName");
        a.friend_persona = sym<decltype(a.friend_persona)>("SteamAPI_ISteamFriends_GetFriendPersonaName");
        return a;
    }();
    return api;
}

struct user_api_t {
    void* self = nullptr;
    std::uint64_t (*steam_id)(void*);
    bool (*logged_on)(void*);
};

const user_api_t& user_api() {
    static const user_api_t api = [] {
        user_api_t a{};
        static const int vers[] = {23, 22, 21, 20};
        a.self = flat_interface("SteamAPI_SteamUser", vers, 4);
        if (!a.self)
            return a;
        a.steam_id = sym<decltype(a.steam_id)>("SteamAPI_ISteamUser_GetSteamID");
        a.logged_on = sym<decltype(a.logged_on)>("SteamAPI_ISteamUser_BLoggedOn");
        return a;
    }();
    return api;
}

struct utils_api_t {
    void* self = nullptr;
    bool (*img_size)(void*, int, std::uint32_t*, std::uint32_t*);
    bool (*img_rgba)(void*, int, std::uint8_t*, int);
    std::uint32_t (*app_id)(void*);
    std::uint32_t (*server_time)(void*);
};

const utils_api_t& utils_api() {
    static const utils_api_t api = [] {
        utils_api_t a{};
        static const int vers[] = {10, 9, 8};
        a.self = flat_interface("SteamAPI_SteamUtils", vers, 3);
        if (!a.self)
            return a;
        a.img_size = sym<decltype(a.img_size)>("SteamAPI_ISteamUtils_GetImageSize");
        a.img_rgba = sym<decltype(a.img_rgba)>("SteamAPI_ISteamUtils_GetImageRGBA");
        a.app_id = sym<decltype(a.app_id)>("SteamAPI_ISteamUtils_GetAppID");
        a.server_time = sym<decltype(a.server_time)>("SteamAPI_ISteamUtils_GetServerRealTime");
        return a;
    }();
    return api;
}

void log_line(const char* fmt, ...) {
    char path[MAX_PATH]{};
    if (!GetTempPathA(MAX_PATH, path))
        return;
    strcat_s(path, "arctic_steam.log");
    FILE* f = nullptr;
    if (fopen_s(&f, path, "a") != 0 || !f)
        return;
    va_list args;
    va_start(args, fmt);
    vfprintf(f, fmt, args);
    va_end(args);
    fputc('\n', f);
    fclose(f);
}

} // namespace

bool http::initialize() {
    const auto& a = http_api();
    bool ok = a.self && a.create && a.send && a.body_size && a.body_data && a.release;
    log_line("steam_http init ok=%d self=%p", ok ? 1 : 0, a.self);
    return ok;
}

bool http::ready() {
    const auto& a = http_api();
    return a.self && a.create && a.send;
}

std::uint32_t http::create_get(const char* url) {
    const auto& a = http_api();
    if (!a.self || !a.create || !url)
        return 0;
    return a.create(a.self, kMethodGet, url);
}

std::uint32_t http::create_post(const char* url, const char* content_type, const void* body, std::uint32_t body_size) {
    const auto& a = http_api();
    if (!a.self || !a.create || !url)
        return 0;
    const std::uint32_t h = a.create(a.self, kMethodPost, url);
    if (!h)
        return 0;
    if (body && body_size) {
        if (!a.raw_post ||
            !a.raw_post(a.self, h, content_type ? content_type : "application/octet-stream", body, body_size)) {
            log_line("steam_http raw_post failed h=%u", h);
            a.release(a.self, h);
            return 0;
        }
    }
    return h;
}

bool http::set_header(std::uint32_t req, const char* name, const char* value) {
    const auto& a = http_api();
    if (!a.self || !a.set_header || !req || !name || !value)
        return false;
    return a.set_header(a.self, req, name, value);
}

bool http::set_timeout(std::uint32_t req, std::uint32_t seconds) {
    const auto& a = http_api();
    if (!a.self || !a.set_timeout || !req)
        return false;
    if (seconds == 0)
        seconds = 1; // 0 means default; Steam rejects 0 here
    return a.set_timeout(a.self, req, seconds);
}

bool http::send(std::uint32_t req, std::uint64_t* out_call) {
    const auto& a = http_api();
    if (!a.self || !a.send || !req)
        return false;
    SteamAPICall_t call = 0;
    if (!a.send(a.self, req, &call))
        return false;
    if (out_call)
        *out_call = call;
    return true;
}

bool http::send_and_wait(std::uint32_t req, std::uint32_t timeout_ms) {
    const auto& a = http_api();
    if (!a.self || !a.send || !req)
        return false;
    SteamAPICall_t call = 0;
    if (!a.send(a.self, req, &call))
        return false;
    if (!a.body_size)
        return true; // cannot poll; assume caller reads later

    const ULONGLONG deadline = GetTickCount64() + timeout_ms;
    std::uint32_t size = 0;
    while (GetTickCount64() < deadline) {
        if (a.body_size(a.self, req, &size))
            return true; // size==0 is valid (204)
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    log_line("steam_http timeout req=%u ms=%u", req, timeout_ms);
    return false;
}

bool http::send_and_forget(std::uint32_t req) {
    if (!ready() || !req)
        return false;
    std::thread([req] {
        http::send_and_wait(req, 15000);
        http::release(req);
    }).detach();
    return true;
}

bool http::get_response_body(std::uint32_t req, std::vector<std::uint8_t>& out_data) {
    const auto& a = http_api();
    out_data.clear();
    if (!a.self || !a.body_size || !a.body_data || !req)
        return false;

    std::uint32_t size = 0;
    if (!a.body_size(a.self, req, &size))
        return false;
    if (size == 0)
        return true;
    if (size > 8u * 1024u * 1024u) {
        log_line("steam_http body too large req=%u size=%u", req, size);
        return false;
    }
    out_data.resize(size);
    return a.body_data(a.self, req, out_data.data(), size);
}

bool http::get_response_text(std::uint32_t req, std::string& out_text) {
    std::vector<std::uint8_t> buf;
    out_text.clear();
    if (!get_response_body(req, buf))
        return false;
    out_text.assign(reinterpret_cast<const char*>(buf.data()), buf.size());
    return true;
}

bool http::get_response_header(std::uint32_t req, const char* name, std::string& out_value) {
    const auto& a = http_api();
    out_value.clear();
    if (!a.self || !a.hdr_size || !a.hdr_value || !req || !name)
        return false;

    std::uint32_t size = 0;
    if (!a.hdr_size(a.self, req, name, &size) || size == 0 || size > 8192)
        return false;
    std::vector<std::uint8_t> buf(size, 0);
    if (!a.hdr_value(a.self, req, name, buf.data(), size))
        return false;
    out_value.assign(reinterpret_cast<const char*>(buf.data()));
    return true;
}

void http::release(std::uint32_t req) {
    const auto& a = http_api();
    if (!a.self || !a.release || !req)
        return;
    a.release(a.self, req);
}

bool http::fetch_text(const char* url, std::string& out_text, std::uint32_t timeout_ms) {
    out_text.clear();
    if (!ready())
        return false;
    const std::uint32_t h = create_get(url);
    if (!h)
        return false;
    set_timeout(h, (timeout_ms / 1000) + 1);
    const bool ok = send_and_wait(h, timeout_ms) && get_response_text(h, out_text);
    release(h);
    return ok;
}

void http::self_test(const char* url) {
    const bool init_ok = initialize();
    std::string body;
    const bool ok = init_ok && fetch_text(url, body, 8000);
    std::string head = body.substr(0, body.size() < 64 ? body.size() : 64);
    for (char& c : head) {
        if (c == '\r' || c == '\n')
            c = ' ';
    }
    log_line("steam_http selftest init=%d ok=%d len=%zu head=%s", init_ok ? 1 : 0, ok ? 1 : 0, body.size(),
             head.c_str());
}

bool friends::initialize() {
    const auto& a = friends_api();
    bool ok = a.self && a.persona;
    log_line("steam_friends init ok=%d self=%p", ok ? 1 : 0, a.self);
    return ok;
}

int friends::get_medium_friend_avatar(std::uint64_t steam_id) {
    const auto& a = friends_api();
    if (!a.self || !a.avatar_medium)
        return 0;
    return a.avatar_medium(a.self, steam_id);
}

int friends::get_small_friend_avatar(std::uint64_t steam_id) {
    const auto& a = friends_api();
    if (!a.self || !a.avatar_small)
        return 0;
    return a.avatar_small(a.self, steam_id);
}

std::string friends::get_persona_name() {
    const auto& a = friends_api();
    if (!a.self || !a.persona)
        return {};
    const char* p = a.persona(a.self);
    return p ? std::string(p) : std::string();
}

std::string friends::get_friend_persona_name(std::uint64_t steam_id) {
    const auto& a = friends_api();
    if (!a.self || !a.friend_persona)
        return {};
    const char* p = a.friend_persona(a.self, steam_id);
    return p ? std::string(p) : std::string();
}

bool user::initialize() {
    const auto& a = user_api();
    bool ok = a.self && a.steam_id;
    log_line("steam_user init ok=%d self=%p", ok ? 1 : 0, a.self);
    return ok;
}

std::uint64_t user::get_steam_id() {
    const auto& a = user_api();
    if (!a.self || !a.steam_id)
        return 0;
    return a.steam_id(a.self);
}

bool user::is_logged_on() {
    const auto& a = user_api();
    if (!a.self || !a.logged_on)
        return false;
    return a.logged_on(a.self);
}

bool utils::initialize() {
    const auto& a = utils_api();
    bool ok = a.self && a.img_size && a.img_rgba;
    log_line("steam_utils init ok=%d self=%p", ok ? 1 : 0, a.self);
    return ok;
}

bool utils::get_image_size(int image, std::uint32_t* width, std::uint32_t* height) {
    const auto& a = utils_api();
    if (!a.self || !a.img_size || image <= 0)
        return false;
    return a.img_size(a.self, image, width, height);
}

bool utils::get_image_rgba(int image, std::uint8_t* dest, int dest_size) {
    const auto& a = utils_api();
    if (!a.self || !a.img_rgba || image <= 0 || !dest || dest_size <= 0)
        return false;
    return a.img_rgba(a.self, image, dest, dest_size);
}

std::uint32_t utils::get_app_id() {
    const auto& a = utils_api();
    if (!a.self || !a.app_id)
        return 0;
    return a.app_id(a.self);
}

std::uint32_t utils::get_server_real_time() {
    const auto& a = utils_api();
    if (!a.self || !a.server_time)
        return 0;
    return a.server_time(a.self);
}

bool avatar::load(std::uint64_t steam_id, std::uint32_t& width, std::uint32_t& height,
                  std::vector<std::uint8_t>& rgba) {
    width = height = 0;
    rgba.clear();
    if (!steam_id)
        return false;

    const int image = friends::get_medium_friend_avatar(steam_id);
    if (image <= 0)
        return false;
    if (!utils::get_image_size(image, &width, &height) || !width || !height)
        return false;
    if (width > 256 || height > 256)
        return false;

    rgba.resize(static_cast<size_t>(width) * height * 4);
    if (!utils::get_image_rgba(image, rgba.data(), static_cast<int>(rgba.size()))) {
        rgba.clear();
        return false;
    }
    return true;
}

} // namespace steam
