#pragma once
#include "src/game-state/GameState.hpp"
#include <atomic>
#include <thread>
#include <mutex>
struct GsiDiagnostics {
    unsigned long long accepted, rejected, receiveFailed;
};
class GsiServer {
public:
    ~GsiServer();
    void Start();
    void Stop();
    GameState Snapshot();
    bool ExportConfig();
    std::string ExportStatus();
    GsiDiagnostics Diagnostics() const;
    void EnableRadar(bool enabled);
    void PublishRadar(std::string json);
    std::string RadarUrl();
    std::string RadarSnapshot();
private:
    void Run();
    std::thread worker;
    std::atomic<bool> stopping{false};
    std::atomic<unsigned long long> accepted{0}, rejected{0}, receiveFailed{0};
    std::mutex mutex;
    GameState state;
    std::atomic<bool> radarEnabled{false};
    std::string radarJson;
    std::chrono::steady_clock::time_point radarReceived{};
    std::string token, exportStatus="Not exported";
};
GsiServer& Gsi();
void RenderGameStateHud();
