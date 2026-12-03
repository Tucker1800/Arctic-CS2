#pragma once
#include <chrono>
#include <mutex>
#include <string>
#include <vector>

// Live player feed published by the ESP entity walk. GSI only exposes player
// positions while spectating, so the radar sources them from here in normal play.
namespace radar_feed {
struct Entry {
    std::string id;
    std::string name;
    int team = 0;
    int health = 0;
    bool local = false;
    float x = 0, y = 0, z = 0;
};
inline std::mutex& Mutex() { static std::mutex m; return m; }
inline std::vector<Entry>& Buffer() { static std::vector<Entry> v; return v; }
inline std::chrono::steady_clock::time_point& Stamp() {
    static auto t = std::chrono::steady_clock::now() - std::chrono::seconds(30);
    return t;
}
inline std::string& StatusBuf() { static std::string s = "init"; return s; }
inline void SetStatus(std::string s) { std::lock_guard<std::mutex> guard(Mutex()); StatusBuf() = std::move(s); }
inline std::string Status() { std::lock_guard<std::mutex> guard(Mutex()); return StatusBuf(); }
inline void Publish(std::vector<Entry>&& in) {
    std::lock_guard<std::mutex> guard(Mutex());
    Buffer() = std::move(in);
    Stamp() = std::chrono::steady_clock::now();
}
inline bool Fresh(std::vector<Entry>& out, int ms = 1500) {
    std::lock_guard<std::mutex> guard(Mutex());
    if (std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - Stamp()).count() > ms) return false;
    out = Buffer();
    return true;
}
}
