#pragma once
// Public CS2 player statistics. Leetify documents /v3/profile?steam64_id=.
// Requests happen on one worker thread and are cached; the ImGui frame never
// blocks on HTTP, and rate-limit/auth failures do not invent a suspicion score.
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <winhttp.h>
#pragma comment(lib, "winhttp.lib")
#endif
#include "third_party/json.hpp"
#include <condition_variable>
#include <cstdint>
#include <cstdlib>
#include <deque>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <utility>

namespace player_stats {
struct Profile {
    bool attempted = false, loaded = false;
    int matches = -1, premier = -1;
    float aim = -1.f, preaim = -1.f, reactionMs = -1.f;
    std::string avatar, message = "Not requested";
};
#ifdef _WIN32
inline std::string HttpProfile(std::uint64_t steamId, std::string& error) {
    const wchar_t* host = L"api-public.cs-prod.leetify.com";
    const std::wstring route = L"/v3/profile?steam64_id=" + std::to_wstring(steamId);
    HINTERNET session = WinHttpOpen(L"Arctic Player List/1.0",
        WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!session) { error = "Network unavailable"; return {}; }
    WinHttpSetTimeouts(session, 3000, 3000, 4000, 4000);
    HINTERNET connection = WinHttpConnect(session, host, INTERNET_DEFAULT_HTTPS_PORT, 0);
    HINTERNET request = connection ? WinHttpOpenRequest(connection, L"GET", route.c_str(),
        nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE) : nullptr;
    if (request) {
        // Optional per-user key, never hard-coded or sent to any other host.
        if (const char* key = std::getenv("ARCTIC_LEETIFY_API_KEY"); key && *key) {
            std::wstring wkey;
            for (const unsigned char* p = reinterpret_cast<const unsigned char*>(key); *p && wkey.size() < 512; ++p)
                if (*p >= 33 && *p <= 126) wkey.push_back(wchar_t(*p));
            if (!wkey.empty()) {
                const std::wstring header = L"Authorization: Bearer " + wkey;
                WinHttpAddRequestHeaders(request, header.c_str(), DWORD(-1), WINHTTP_ADDREQ_FLAG_ADD);
            }
        }
    }
    DWORD code = 0, size = sizeof(code);
    bool ok = request && WinHttpSendRequest(request, WINHTTP_NO_ADDITIONAL_HEADERS, 0,
        WINHTTP_NO_REQUEST_DATA, 0, 0, 0) && WinHttpReceiveResponse(request, nullptr) &&
        WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
            WINHTTP_HEADER_NAME_BY_INDEX, &code, &size, WINHTTP_NO_HEADER_INDEX);
    std::string body;
    if (ok && code == 200) {
        char buffer[8192];
        while (body.size() < 256 * 1024) {
            DWORD read = 0;
            if (!WinHttpReadData(request, buffer, DWORD(sizeof(buffer)), &read)) { ok = false; break; }
            if (!read) break;
            if (body.size() + read > 256 * 1024) { ok = false; break; }
            body.append(buffer, read);
        }
    } else if (code == 429) error = "Leetify rate limit";
    else if (code == 401 || code == 403) error = "Leetify API authorisation required";
    else if (code == 404) error = "No Leetify profile";
    else error = "Leetify API unavailable";
    if (request) WinHttpCloseHandle(request);
    if (connection) WinHttpCloseHandle(connection);
    WinHttpCloseHandle(session);
    if (!ok || code != 200) return {};
    return body;
}
#else
inline std::string HttpProfile(std::uint64_t, std::string& error) {
    error = "Live lookups require Windows"; return {};
}
#endif
inline float Number(const nlohmann::json& value, const char* key) {
    if (!value.is_object() || !value.contains(key) || !value[key].is_number()) return -1.f;
    return value[key].get<float>();
}
inline Profile Decode(std::string body, std::string error) {
    Profile result;
    result.attempted = true;
    result.message = error.empty() ? "No public statistics" : std::move(error);
    if (body.empty()) return result;
    const auto json = nlohmann::json::parse(body, nullptr, false);
    if (!json.is_object()) { result.message = "Invalid provider response"; return result; }
    result.loaded = true;
    result.message = "Leetify public profile";
    if (json.contains("total_matches") && json["total_matches"].is_number_integer())
        result.matches = json["total_matches"].get<int>();
    if (json.contains("ranks") && json["ranks"].is_object())
        result.premier = int(Number(json["ranks"], "premier"));
    if (json.contains("rating")) result.aim = Number(json["rating"], "aim");
    if (json.contains("stats")) {
        result.preaim = Number(json["stats"], "preaim");
        result.reactionMs = Number(json["stats"], "reaction_time_ms");
    }
    if (json.contains("avatar") && json["avatar"].is_string()) {
        const std::string candidate = json["avatar"].get<std::string>();
        // The existing HTTPS texture loader must not be handed arbitrary URLs.
        if (candidate.rfind("https://avatars.steamstatic.com/",0)==0 ||
            candidate.rfind("https://steamcdn-a.akamaihd.net/",0)==0 ||
            candidate.rfind("https://community.cloudflare.steamstatic.com/",0)==0 ||
            candidate.rfind("https://avatars.akamai.steamstatic.com/",0)==0)
            result.avatar = candidate;
    }
    return result;
}
class Service {
    std::mutex mutex_;
    std::condition_variable cv_;
    std::thread worker_;
    std::deque<std::uint64_t> pending_;
    std::map<std::uint64_t, Profile> profiles_;
    bool stopping_ = false;
    void Run() {
        for (;;) {
            std::uint64_t id = 0;
            {
                std::unique_lock<std::mutex> lock(mutex_);
                cv_.wait(lock, [&] { return stopping_ || !pending_.empty(); });
                if (stopping_) return;
                id = pending_.front(); pending_.pop_front();
            }
            std::string error;
            const auto body = HttpProfile(id, error);
            Profile profile = Decode(body, error);
            {
                std::lock_guard<std::mutex> lock(mutex_);
                profiles_[id] = std::move(profile);
            }
        }
    }
public:
    ~Service() { Stop(); }
    void Stop() {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            stopping_ = true;
            pending_.clear();
        }
        cv_.notify_all();
        if (worker_.joinable()) worker_.join();
    }
    Profile Get(std::uint64_t id, bool request = true) {
        std::lock_guard<std::mutex> lock(mutex_);
        auto found = profiles_.find(id);
        if (!id || stopping_) return {};
        if (found == profiles_.end() && request) {
            Profile queued;
            queued.message = "Loading public stats...";
            found = profiles_.emplace(id, queued).first;
            pending_.push_back(id);
            if (!worker_.joinable()) worker_ = std::thread([this]{ Run(); });
            cv_.notify_one();
        }
        return found == profiles_.end() ? Profile{} : found->second;
    }
};
inline Service& Instance() { static Service service; return service; }
inline Profile Get(std::uint64_t id, bool request = true) { return Instance().Get(id, request); }
inline void Shutdown() { Instance().Stop(); }
} // namespace player_stats
