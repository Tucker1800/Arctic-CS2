#pragma once
#include <string>
#include <vector>
#include <chrono>
struct GsiPlayer {
    std::string id, name;
    int team = 0, health = -1, armour = -1;
    float x = 0, y = 0, z = 0;
    bool local = false;
};
struct GameState {
    std::string status="Waiting for GSI", map="Unavailable", phase="Unavailable", player="Unavailable";
    int health=-1, armour=-1;
    std::vector<GsiPlayer> players;
    std::chrono::steady_clock::time_point received{};
};
bool DecodeGameState(const std::string& body,const std::string& token,GameState& output);
