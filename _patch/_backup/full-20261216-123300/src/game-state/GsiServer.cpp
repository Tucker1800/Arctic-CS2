#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <filesystem>
#include "src/paths/ArcticPaths.hpp"
#include "RadarFeed.hpp"
#include <ws2tcpip.h>
#include <windows.h>
#include <objbase.h>
#include "src/game-state/GsiServer.hpp"
#include "src/game-state/GsiConfig.hpp"
#include "src/game-state/BrowserRadar.hpp"
#include "src/settings/AppConfig.hpp"
#include <fstream>
#include <algorithm>
#include <cctype>
#include <limits>
#include <iterator>

// ws2_32.lib binds the socket API by ordinal, and the manual mapper only resolves
// names, so the IAT has to stay ordinal-free. Resolve by name at runtime instead.
// htonl/htons are in here too - they are ordinals 8 and 9, not just the socket
// calls.
namespace {

    struct WsApi {
        HMODULE dll = nullptr;

        decltype(&::WSAStartup)      WSAStartup = nullptr;
        decltype(&::WSACleanup)      WSACleanup = nullptr;
        decltype(&::WSAGetLastError) WSAGetLastError = nullptr;
        decltype(&::socket)          socket = nullptr;
        decltype(&::closesocket)     closesocket = nullptr;
        decltype(&::bind)            bind = nullptr;
        decltype(&::listen)          listen = nullptr;
        decltype(&::accept)          accept = nullptr;
        decltype(&::select)          select = nullptr;
        decltype(&::send)            send = nullptr;
        decltype(&::recv)            recv = nullptr;
        decltype(&::setsockopt)      setsockopt = nullptr;
        decltype(&::htonl)           htonl = nullptr;
        decltype(&::htons)           htons = nullptr;

        bool Load() {
            dll = GetModuleHandleA("ws2_32.dll");
            if (!dll) dll = LoadLibraryA("ws2_32.dll");
            if (!dll) return false;
#define WS_RESOLVE(f) if (!(f = reinterpret_cast<decltype(f)>(GetProcAddress(dll, #f)))) return false
            WS_RESOLVE(WSAStartup);  WS_RESOLVE(WSACleanup);  WS_RESOLVE(WSAGetLastError);
            WS_RESOLVE(socket);      WS_RESOLVE(closesocket);
            WS_RESOLVE(bind);        WS_RESOLVE(listen);
            WS_RESOLVE(accept);      WS_RESOLVE(select);
            WS_RESOLVE(send);        WS_RESOLVE(recv);        WS_RESOLVE(setsockopt);
            WS_RESOLVE(htonl);       WS_RESOLVE(htons);
#undef WS_RESOLVE
            return true;
        }
    };

    // Named wsapi, not ws: Run declares a local WSADATA ws{} that would shadow it.
    WsApi wsapi;

} // namespace


namespace {
    struct Socket { SOCKET value = INVALID_SOCKET; ~Socket() { if (value != INVALID_SOCKET) wsapi.closesocket(value); } };
    std::string GetToken() {
        const auto dir = ConfigDirectory(); std::filesystem::create_directories(dir);
        const auto file = dir / gsi_config::TokenFilename;
        std::ifstream input(file); std::string token; input >> token;
        if (token.size() == 32 && token.find_first_not_of("0123456789abcdef") == std::string::npos) return token;
        GUID id{}; if (FAILED(CoCreateGuid(&id))) throw std::runtime_error("Token creation failed");
        const auto* bytes = reinterpret_cast<const unsigned char*>(&id);
        const char* hex = "0123456789abcdef"; token.clear();
        for (size_t i = 0;i < sizeof(id);++i) { token += hex[bytes[i] >> 4];token += hex[bytes[i] & 15]; }
        std::ofstream out(file, std::ios::trunc); out << token; out.flush();
        if (!out) throw std::runtime_error("Token write failed"); return token;
    }
    // A single bounded Content-Length POST. No chunked bodies or persistent connections.
    // Socket receive timeout and whole-request deadline prevent stalled clients blocking shutdown.
    bool Receive(SOCKET client, std::string& body, std::atomic<bool>& stop, std::string& route) {
        const auto& recv = wsapi.recv;
        std::string data; size_t end = std::string::npos, length = 0;
        auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(3);
        while (!stop && std::chrono::steady_clock::now() < deadline) {
            char buffer[4096]; int n = recv(client, buffer, sizeof(buffer), 0);
            if (n <= 0) return false; data.append(buffer, n);
            if (end == std::string::npos) {
                auto pos = data.find("\r\n\r\n");
                if (pos == std::string::npos) { if (data.size() > 8192) return false; continue; }
                if (pos > 8192) return false;
                if (data.rfind("GET ", 0) == 0) {
                    const auto space = data.find(' ', 4);
                    if (space == std::string::npos || space > 256 || data.size() != pos + 4)return false;
                    route = data.substr(4, space - 4);
                    return true;
                }
                if (data.rfind("POST / HTTP/1.1\r\n", 0) != 0 && data.rfind("POST / HTTP/1.0\r\n", 0) != 0) return false;
                std::string head = data.substr(0, pos + 2);
                std::transform(head.begin(), head.end(), head.begin(), [](unsigned char c) {return char(std::tolower(c));});
                if (head.find("\r\ntransfer-encoding:") != std::string::npos) return false;
                auto field = head.find("\r\ncontent-length:");
                if (field == std::string::npos || head.find("\r\ncontent-length:", field + 1) != std::string::npos) return false;
                auto begin = field + 17; auto last = head.find("\r\n", begin);
                auto value = head.substr(begin, last - begin);
                auto first = value.find_first_not_of(" \t"); auto final = value.find_last_not_of(" \t");
                if (first == std::string::npos) return false;
                value = value.substr(first, final - first + 1);
                if (value.size() > 6 || value.find_first_not_of("0123456789") != std::string::npos) return false;
                length = std::stoul(value); if (!length || length > 262144) return false;
                end = pos + 4;
            }
            if (data.size() > end + length) return false;
            if (data.size() == end + length) { body = data.substr(end, length); return true; }
        }
        return false;
    }
    void ReplyData(SOCKET socket, const std::string& body, const char* type) {
        const std::string response = std::string("HTTP/1.1 200 OK\r\nContent-Type: ") + type +
            "\r\nCache-Control: no-store\r\nX-Content-Type-Options: nosniff\r\nContent-Length: " +
            std::to_string(body.size()) + "\r\nConnection: close\r\n\r\n" + body;
        size_t sent = 0;
        while (sent < response.size()) {
            const int count = wsapi.send(socket, response.data() + sent, static_cast<int>(response.size() - sent), 0);
            if (count <= 0)break;
            sent += count;
        }
    }
    void Reply(SOCKET socket, bool ok) {
        const auto& send = wsapi.send;
        const std::string response = ok ? "HTTP/1.1 200 OK\r\nContent-Length: 0\r\nConnection: close\r\n\r\n" :
            "HTTP/1.1 400 Bad Request\r\nContent-Length: 0\r\nConnection: close\r\n\r\n";
        size_t sent = 0;
        while (sent < response.size()) {
            int n = send(socket, response.data() + sent, static_cast<int>(response.size() - sent), 0);
            if (n <= 0) break; sent += n;
        }
    }
}
GsiServer& Gsi() {
    static GsiServer* server;
    if (!server) server = new GsiServer();
    return *server;
}
GsiServer::~GsiServer() { Stop(); }
void GsiServer::Start() {
    if (worker.joinable()) return;
    try { token = GetToken(); stopping = false; accepted = 0;rejected = 0;receiveFailed = 0;worker = std::thread([this]{ try { Run(); } catch (...) {} }); }
    catch (const std::exception& e) { std::lock_guard<std::mutex> guard(mutex);state.status = e.what(); }
}
void GsiServer::Stop() { stopping = true;if (worker.joinable()) worker.join(); }
GsiDiagnostics GsiServer::Diagnostics() const {
    return { accepted.load(std::memory_order_relaxed),rejected.load(std::memory_order_relaxed),
        receiveFailed.load(std::memory_order_relaxed) };
}
GameState GsiServer::Snapshot() {
    std::lock_guard<std::mutex> guard(mutex); auto result = state;
    if (result.received != std::chrono::steady_clock::time_point{} &&
        std::chrono::steady_clock::now() - result.received > std::chrono::seconds(15)) {
        result.status = "GSI stale - waiting for update";result.health = result.armour = -1;
        result.player = result.map = result.phase = "Unavailable";
    }
    return result;
}
namespace {
void AppendJson(std::string& out, const std::string& s) {
    out.push_back(0x22);
    for (char c : s) {
        if (c == 0x22 || c == 0x5C) { out.push_back(0x5C); out += c; }
        else if (static_cast<unsigned char>(c) >= 32) out += c;
    }
    out.push_back(0x22);
}
std::string BuildRadarJson(const GameState& gs) {
    std::string out = "{\"status\":\"GSI connected\",\"map\":";
    AppendJson(out, gs.map);
    out += ",\"esp\":"; AppendJson(out, radar_feed::Status());
    out += ",\"players\":[";
    bool first = true;
    const auto emit = [&](const std::string& id, const std::string& name, int team, int health,
                         bool local, float x, float y, float z) {
        if (team != 2 && team != 3) return;
        if (!first) out.push_back(0x2C);
        first = false;
        out += "{\"id\":"; AppendJson(out, id);
        out += ",\"name\":"; AppendJson(out, name);
        out += ",\"team\":" + std::to_string(team);
        out += ",\"health\":" + std::to_string(health);
        out += local ? ",\"local\":true" : ",\"local\":false";
        out += ",\"x\":" + std::to_string(x);
        out += ",\"y\":" + std::to_string(y);
        out += ",\"z\":" + std::to_string(z);
        out.push_back(0x7D);
    };
    // Live entity feed wins; GSI players are the spectator fallback.
    std::vector<radar_feed::Entry> feed;
    if (radar_feed::Fresh(feed)) {
        for (const auto& p : feed) emit(p.id, p.name, p.team, p.health, p.local, p.x, p.y, p.z);
    } else {
        for (const auto& p : gs.players) emit(p.id, p.name, p.team, p.health, p.local, p.x, p.y, p.z);
    }
    out += "]}";
    return out;
}
}

void GsiServer::Run() {
    if (!wsapi.Load()) { std::lock_guard<std::mutex> guard(mutex);state.status = "Winsock unavailable";return; }
    const auto& socket = wsapi.socket; const auto& setsockopt = wsapi.setsockopt;
    const auto& bind = wsapi.bind; const auto& listen = wsapi.listen;
    const auto& accept = wsapi.accept; const auto& select = wsapi.select;
    const auto& htonl = wsapi.htonl; const auto& htons = wsapi.htons;

    WSADATA ws{};
    if (wsapi.WSAStartup(MAKEWORD(2, 2), &ws) != 0) { std::lock_guard<std::mutex> guard(mutex);state.status = "Winsock startup failed";return; }
    while (!stopping) {
        Socket listener;listener.value = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        BOOL exclusive = TRUE; setsockopt(listener.value, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, reinterpret_cast<const char*>(&exclusive), sizeof(exclusive));
        sockaddr_in address{};address.sin_family = AF_INET;address.sin_port = htons(3000);address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        if (listener.value == INVALID_SOCKET || bind(listener.value, reinterpret_cast<sockaddr*>(&address), sizeof(address)) == SOCKET_ERROR || listen(listener.value, 4) == SOCKET_ERROR) {
            { std::lock_guard<std::mutex> guard(mutex);state.status = "GSI port 3000 unavailable (error " + std::to_string(wsapi.WSAGetLastError()) + "); retrying"; }
            // Reimports can encounter closing sockets from the previous instance.
            // Keep exclusive ownership; retry without blocking rendering or shutdown.
            for (int i = 0;i < 20 && !stopping;++i)std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
        else {
            { std::lock_guard<std::mutex> guard(mutex);state.status = "GSI listening - waiting for authenticated game data"; }
            while (!stopping) {
                fd_set read;FD_ZERO(&read);FD_SET(listener.value, &read);timeval timeout{ 0,100000 };
                int ready = select(0, &read, nullptr, nullptr, &timeout);if (ready == 0) continue;
                if (ready == SOCKET_ERROR) break;
                Socket client;client.value = accept(listener.value, nullptr, nullptr);if (client.value == INVALID_SOCKET) continue;
                DWORD ms = 250;setsockopt(client.value, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&ms), sizeof(ms));
                setsockopt(client.value, SOL_SOCKET, SO_SNDTIMEO, reinterpret_cast<const char*>(&ms), sizeof(ms));
                int nodelay = 1; setsockopt(client.value, IPPROTO_TCP, TCP_NODELAY, reinterpret_cast<const char*>(&nodelay), sizeof(nodelay));
                try {
                std::string body, route;GameState decoded;
                const bool received = Receive(client.value, body, stopping, route);
                if (received && route.empty()) { std::ofstream raw(arctic::paths::DataFile(L"gsi-raw.json"), std::ios::trunc); raw << body; }
                if (received && !route.empty()) {
                    if (radarEnabled && route == "/radar?key=" + token)
                        ReplyData(client.value, browser_radar::Page, "text/html; charset=utf-8");
                    else if (radarEnabled && route == "/radar/data?key=" + token)
                        ReplyData(client.value, RadarSnapshot(), "application/json");
                    else Reply(client.value, false);
                    continue;
                }
                bool ok = false;
                try { ok = received && DecodeGameState(body, token, decoded); } catch (...) { ok = false; }
                if (ok) {
                    ++accepted;
                    std::string radar;
                    { std::lock_guard<std::mutex> guard(mutex); try { state = decoded; radar = BuildRadarJson(state); } catch (...) { radar.clear(); } }
                    PublishRadar(std::move(radar));
                }
                else if (received) ++rejected;
                else ++receiveFailed;
                Reply(client.value, ok);
                } catch (...) { }
            }
        }
    }
    wsapi.WSACleanup();
}
bool GsiServer::ExportConfig() {
    try {
        if (token.empty()) throw std::runtime_error("GSI token unavailable");
        const auto writeConfig = [&](const std::filesystem::path& file) {
            // Never overwrite another integration using our stable basename.
            if (std::filesystem::exists(file) && !gsi_config::ArcticConfig(file)) return false;
            auto temporary = file;temporary += L".tmp";
            std::ofstream out(temporary, std::ios::trunc);
            if (!out) return false;
            out << gsi_config::Text(token);
            out.close();
            if (!out || !MoveFileExW(temporary.c_str(), file.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) return false;
            gsi_config::ArchiveLegacy(file.parent_path());
            return true;
            };

        wchar_t exe[32768]{};
        const DWORD length = GetModuleFileNameW(nullptr, exe, 32768);
        bool savedInGame = false;
        if (length && length < 32768) {
            const auto root = std::filesystem::path(exe).parent_path().parent_path().parent_path();
            savedInGame = writeConfig(root / L"csgo" / L"cfg" / gsi_config::Filename);
        }
        if (!savedInGame) {
            const auto dir = ConfigDirectory();
            std::filesystem::create_directories(dir);
            if (!writeConfig(dir / gsi_config::Filename)) throw std::runtime_error("Export write failed");
        }
        std::lock_guard<std::mutex> guard(mutex);
        exportStatus = savedInGame ? "Saved in csgo/cfg" : "Saved in %LOCALAPPDATA%/ArcticCS2";
        return true;
    }
    catch (const std::exception& e) { std::lock_guard<std::mutex> guard(mutex);exportStatus = e.what();return false; }
}
std::string GsiServer::ExportStatus() { std::lock_guard<std::mutex> guard(mutex);return exportStatus; }

void GsiServer::EnableRadar(bool enabled) {
    if (enabled) Start();

    if (radarEnabled.exchange(enabled) != enabled) {
        std::lock_guard<std::mutex> guard(mutex);
        radarJson.clear();radarReceived = {};
    }
}
void GsiServer::PublishRadar(std::string json) {
    if (!radarEnabled)return;
    std::lock_guard<std::mutex> guard(mutex);
    radarJson = std::move(json);radarReceived = std::chrono::steady_clock::now();
}
std::string GsiServer::RadarSnapshot() {
    // LIVE-FEED-FIRST: the entity feed updates at frame rate while GSI posts at
    // throttle/heartbeat (0.5-1s). Serving the cached GSI payload for 3 seconds
    // capped the radar to the GSI post rate, which is why it looked slow.
    std::vector<radar_feed::Entry> probe;
    const bool feedFresh = radar_feed::Fresh(probe);
    std::lock_guard<std::mutex> guard(mutex);
    if (!radarEnabled)
        return R"({"status":"Radar disabled","players":[]})";
    if (feedFresh) {
        try {
            std::string rebuilt = BuildRadarJson(state);
            if (!rebuilt.empty())
                return rebuilt;
        } catch (...) {
        }
    }
    if (radarReceived != std::chrono::steady_clock::time_point{} &&
        std::chrono::steady_clock::now() - radarReceived <= std::chrono::seconds(3))
        return radarJson;
    try {
        std::string rebuilt = BuildRadarJson(state);
        if (!rebuilt.empty())
            return rebuilt;
    } catch (...) {
    }
    return R"({"status":"Waiting for live player positions","players":[]})";
}
std::string GsiServer::RadarUrl() {
    if (token.empty()) Start();

    std::lock_guard<std::mutex> guard(mutex);
    return token.empty() ? std::string{} : "http://127.0.0.1:3000/radar?key=" + token;
}
