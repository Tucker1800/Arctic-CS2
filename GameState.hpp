#pragma once
#include <string>
#include <chrono>
struct GameState {
    std::string status="Waiting for GSI", map="Unavailable", phase="Unavailable", player="Unavailable";
    int health=-1, armour=-1;
    std::chrono::steady_clock::time_point received{};
};
// Pure decoder: rejects malformed/auth-invalid/non-CS2 packets; absent fields stay unavailable.
bool DecodeGameState(const std::string& body,const std::string& token,GameState& output);
