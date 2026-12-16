#pragma once
// Public CS2 player statistics. Leetify documents /v3/profile?steam64_id=.
// Requests happen on one worker thread and are cached; the ImGui frame never
// blocks on HTTP, and rate-limit/auth failures do not invent a suspicion score.
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "src/settings/Environment.hpp"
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
#include <vector>

namespace player_stats {
enum class Provider { Leetify, Steam, TrustNetwork };
struct Reputation {
    bool attempted = false, provisional = true;
    int score = -1, premier = -1;
    std::vector<std::string> activeBanSources;
};
struct Profile {
    bool attempted = false, loaded = false;
    int matches = -1, premier = -1;
    float aim = -1.f, preaim = -1.f, reactionMs = -1.f;
    std::string avatar, message = "Not requested";
};
#ifdef _WIN32
inline std::string HttpProfile(std::uint64_t steamId, std::string& error, Provider provider = Provider::Leetify) {
    const wchar_t* host = L"api-public.cs-prod.leetify.com";
    const auto id = std::to_wstring(steamId);
    std::wstring route = L"/v3/profile?steam64_id=" + id;
    if (provider == Provider::Steam) {
        host = L"steamcommunity.com";
        route = L"/profiles/" + id + L"?xml=1";
    } else if (provider == Provider::TrustNetwork) {
        host = L"rep.csspanel.dev";
        route = L"/players/" + id;
    }
    HINTERNET session = WinHttpOpen(L"Arctic Player List/1.0",
        WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!session) { error = "Network unavailable"; return {}; }
    WinHttpSetTimeouts(session, 3000, 3000, 4000, 4000);
    HINTERNET connection = WinHttpConnect(session, host, INTERNET_DEFAULT_HTTPS_PORT, 0);
    HINTERNET request = connection ? WinHttpOpenRequest(connection, L"GET", route.c_str(),
        nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE) : nullptr;
    if (request && provider == Provider::Leetify) {
        // Optional per-user key, never hard-coded or sent to any other host.
        if (const auto key = arctic_environment::Read("ARCTIC_LEETIFY_API_KEY"); key && !key->empty()) {
            std::wstring wkey;
            for (const unsigned char* p = reinterpret_cast<const unsigned char*>(key->c_str()); *p && wkey.size() < 512; ++p)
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
inline std::string HttpProfile(std::uint64_t, std::string& error, Provider = Provider::Leetify) {
    error = "Live lookups require Windows"; return {};
}
#endif
inline bool IsAvatarUrl(const std::string& url) {
    return url.rfind("https://avatars.fastly.steamstatic.com/", 0) == 0 ||
        url.rfind("https://avatars.steamstatic.com/", 0) == 0 ||
        url.rfind("https://avatars.akamai.steamstatic.com/", 0) == 0 ||
        url.rfind("https://steamcdn-a.akamaihd.net/", 0) == 0 ||
        url.rfind("https://community.cloudflare.steamstatic.com/", 0) == 0;
}
inline std::string SteamAvatar(const std::string& xml) {
    const std::string tag = "<avatarMedium><![CDATA[";
    const auto start = xml.find(tag);
    if (start == std::string::npos) return {};
    const auto first = start + tag.size();
    const auto last = xml.find("]]></avatarMedium>", first);
    if (last == std::string::npos || last - first > 256) return {};
    const auto url = xml.substr(first, last - first);
    return IsAvatarUrl(url) ? url : std::string{};
}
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
        if (IsAvatarUrl(candidate))
            result.avatar = candidate;
    }
    return result;
}
inline Reputation DecodeReputation(const std::string& body, std::uint64_t id) {
    Reputation result;
    result.attempted = true;
    const auto json = nlohmann::json::parse(body, nullptr, false);
    if (!json.is_object() || !json.contains("steamid") || json["steamid"] != std::to_string(id))
        return result;
    const auto& trust = json.contains("trust") ? json["trust"] : nlohmann::json{};
    const auto& communities = json.contains("communities") ? json["communities"] : nlohmann::json{};
    const auto& profile = json.contains("csrep") ? json["csrep"] : nlohmann::json{};
    const bool hasProfile = profile.is_object() && !profile.empty() && profile.find("redacted") != profile.end()
        && profile["redacted"] == false;
    const auto premier = Number(profile, "premier_elo");
    if (hasProfile && premier > 0.f && premier <= 100000.f) result.premier = static_cast<int>(premier);
    if (trust.is_object() && (hasProfile || (communities.is_object() && !communities.empty()))) {
        const auto score = Number(trust, "score");
        if (score >= 0.f && score <= 100.f) result.score = static_cast<int>(score + .5f);
        result.provisional = !trust.contains("provisional") || trust["provisional"] != false;
    }
    if (communities.is_object()) {
        for (auto it = communities.begin(); it != communities.end(); ++it) {
            if (!it->is_object() || !it->contains("bans") || !(*it)["bans"].is_array()) continue;
            for (const auto& ban : (*it)["bans"]) {
                if (ban.is_object() && ban.contains("status") && ban["status"] == "ACTIVE") {
                    result.activeBanSources.push_back(it.key().substr(0, 120));
                    break;
                }
            }
        }
    }
    return result;
}
class Service {
    std::mutex mutex_;
    std::condition_variable cv_;
    std::thread worker_;
    std::deque<std::uint64_t> pending_;
    std::deque<std::uint64_t> pendingReputation_;
    std::map<std::uint64_t, Profile> profiles_;
    std::map<std::uint64_t, Reputation> reputation_;
    bool stopping_ = false;
    void Run() {
        for (;;) {
            std::uint64_t id = 0;
            bool reputation = false;
            {
                std::unique_lock<std::mutex> lock(mutex_);
                cv_.wait(lock, [&] { return stopping_ || !pendingReputation_.empty() || !pending_.empty(); });
                if (stopping_) return;
                reputation = !pendingReputation_.empty();
                auto& queue = reputation ? pendingReputation_ : pending_;
                id = queue.front(); queue.pop_front();
            }
            std::string error;
            if (reputation) {
                auto result = DecodeReputation(HttpProfile(id, error, Provider::TrustNetwork), id);
                std::lock_guard<std::mutex> lock(mutex_);
                reputation_[id] = std::move(result);
                continue;
            }
            const auto avatar = SteamAvatar(HttpProfile(id, error, Provider::Steam));
            {
                std::lock_guard<std::mutex> lock(mutex_);
                if (stopping_) return;
                profiles_[id].avatar = avatar;
            }
            error.clear();
            const auto body = HttpProfile(id, error);
            Profile profile = Decode(body, error);
            if (!avatar.empty()) profile.avatar = avatar;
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
            pendingReputation_.clear();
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
    Reputation GetReputation(std::uint64_t id) {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!id || stopping_) return {};
        auto [entry, queued] = reputation_.try_emplace(id);
        if (queued) {
            pendingReputation_.push_back(id);
            if (!worker_.joinable()) worker_ = std::thread([this]{ Run(); });
            cv_.notify_one();
        }
        return entry->second;
    }
};
inline Service& Instance() {
    // Guarded function-local object: under a manual map the init guard reads as
    // already-initialised, so the constructor never runs and the internal tree
    // stays null. A plain pointer carries no init guard.
    static Service* service;
    if (!service) service = new Service();
    return *service;
}
inline Profile Get(std::uint64_t id, bool request = true) { return Instance().Get(id, request); }
inline Reputation GetReputation(std::uint64_t id) { return Instance().GetReputation(id); }
inline void Shutdown() { Instance().Stop(); }
} // namespace player_stats
