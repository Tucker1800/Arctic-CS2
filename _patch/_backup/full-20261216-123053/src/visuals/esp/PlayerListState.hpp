#pragma once
// Player List model shared by the UI and the live CS2 reader.
// Player identities are SteamID64; never persist entity pointers or slot indices.
#include <cstdint>
#include <mutex>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace player_list {
struct PlayerInfo {
    std::uint64_t steamId = 0;
    std::uint32_t pawnHandle = 0;
    std::string name;
    int team = 0;
    int health = 0;
};
struct Preferences {
    bool ignoreTarget = false;
    bool prioritiseTarget = false;
    bool selectedEsp = false;
    bool hideEsp = false;
};
struct State {
    std::mutex mutex;
    std::vector<PlayerInfo> players;
    std::unordered_map<std::uint64_t, Preferences> preferences;
    bool onlySelectedEsp = false;
    bool pageVisible = false;
};
inline State* g_playerListState = nullptr;
inline State& Data() { if (!g_playerListState) g_playerListState = new State(); return *g_playerListState; }
inline void Publish(std::vector<PlayerInfo> players) {
    auto& state = Data();
    std::lock_guard<std::mutex> lock(state.mutex);
    state.players = std::move(players);
}
inline std::vector<PlayerInfo> Players() {
    auto& state = Data();
    std::lock_guard<std::mutex> lock(state.mutex);
    return state.players;
}
inline void ClearPlayers() { Publish({}); }
inline void SetPageVisible(bool visible) {
    auto& state = Data();
    std::lock_guard<std::mutex> lock(state.mutex);
    state.pageVisible = visible;
}
inline bool PageVisible() {
    auto& state = Data();
    std::lock_guard<std::mutex> lock(state.mutex);
    return state.pageVisible;
}
inline Preferences Get(std::uint64_t steamId) {
    if (!steamId) return {};
    auto& state = Data();
    std::lock_guard<std::mutex> lock(state.mutex);
    const auto it = state.preferences.find(steamId);
    return it == state.preferences.end() ? Preferences{} : it->second;
}
inline void Set(std::uint64_t steamId, Preferences value) {
    if (!steamId) return;
    if (value.ignoreTarget) value.prioritiseTarget = false;
    auto& state = Data();
    std::lock_guard<std::mutex> lock(state.mutex);
    state.preferences[steamId] = value;
}
inline bool OnlySelectedEsp() {
    auto& state = Data();
    std::lock_guard<std::mutex> lock(state.mutex);
    return state.onlySelectedEsp;
}
inline void SetOnlySelectedEsp(bool value) {
    auto& state = Data();
    std::lock_guard<std::mutex> lock(state.mutex);
    state.onlySelectedEsp = value;
}
inline bool AllowEsp(std::uint64_t steamId) {
    auto& state = Data();
    std::lock_guard<std::mutex> lock(state.mutex);
    const auto it = state.preferences.find(steamId);
    const Preferences choice = it == state.preferences.end() ? Preferences{} : it->second;
    return !choice.hideEsp && (!state.onlySelectedEsp || choice.selectedEsp);
}
} // namespace player_list
