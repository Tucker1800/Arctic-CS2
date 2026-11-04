#pragma once
#include "src/game-state/GameState.hpp"
#include <atomic>
#include <thread>
#include <mutex>
class GsiServer {
public:
    ~GsiServer();
    void Start();
    void Stop();
    GameState Snapshot();
    bool ExportConfig();
    std::string ExportStatus();
private:
    void Run();
    std::thread worker;
    std::atomic<bool> stopping{false};
    std::mutex mutex;
    GameState state;
    std::string token, exportStatus="Not exported";
};
GsiServer& Gsi();
void RenderGameStateHud();
