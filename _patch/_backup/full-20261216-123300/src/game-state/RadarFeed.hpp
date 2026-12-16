#pragma once
#include <atomic>
#include <chrono>
#include <mutex>
#include <string>
#include <vector>

// Live player feed published by the ESP entity walk. GSI only exposes player
// positions while spectating, so the radar sources them from here in normal play.
// State lives in one heap object behind an atomic pointer: guarded
// function-local statics have come up zeroed under the manual mapper, and a
// zeroed std::string or std::mutex is not usable.
namespace radar_feed {
struct Entry {
    std::string id;
    std::string name;
    int team = 0;
    int health = 0;
    bool local = false;
    float x = 0, y = 0, z = 0;
};

struct State {
    std::mutex mutex;
    std::vector<Entry> buffer;
    std::string status = "init";
    std::chrono::steady_clock::time_point stamp =
        std::chrono::steady_clock::now() - std::chrono::seconds(30);
};

inline State& S() {
    static std::atomic<State*> slot{ nullptr };
    State* cur = slot.load(std::memory_order_acquire);
    if (!cur) {
        State* fresh = new State();
        if (slot.compare_exchange_strong(cur, fresh, std::memory_order_acq_rel)) cur = fresh;
        else delete fresh;
    }
    return *cur;
}

inline std::mutex& Mutex() { return S().mutex; }
inline std::vector<Entry>& Buffer() { return S().buffer; }
inline std::chrono::steady_clock::time_point& Stamp() { return S().stamp; }
inline std::string& StatusBuf() { return S().status; }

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
