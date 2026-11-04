#include "src/game-state/GameState.hpp"
#include "third_party/json.hpp"

using nlohmann::json;

bool DecodeGameState(const std::string& body,const std::string& token,GameState& output) {
    if(body.size()>262144) return false;
    try {
        auto j=json::parse(body,[](int depth,json::parse_event_t, json&) {
            if(depth>32) throw std::invalid_argument("JSON depth limit");
            return true;
        });
        if(!j.is_object() || token.empty() || j.at("auth").at("token").get<std::string>()!=token ||
            j.at("provider").at("appid").get<int>()!=730) return false;
        GameState result;
        auto text=[](const json& obj,const char* key,const std::string& fallback) {
            if(!obj.contains(key)) return fallback;
            auto s=obj.at(key).get<std::string>();
            if(s.size()>256) s.resize(256);
            for(char& c:s) if(static_cast<unsigned char>(c)<32) c=' ';
            return s;
        };
        if(j.contains("map")) result.map=text(j.at("map"),"name",result.map);
        if(j.contains("round")) result.phase=text(j.at("round"),"phase",result.phase);
        if(j.contains("player")) {
            auto& player=j.at("player"); result.player=text(player,"name",result.player);
            if(player.contains("state")) {
                auto& state=player.at("state");
                auto number=[&](const char* key) {
                    if(!state.contains(key)) return -1;
                    int v=state.at(key).get<int>(); return v>=0 && v<=100 ? v : -1;
                };
                result.health=number("health"); result.armour=number("armor");
            }
        }
        result.status="GSI connected"; result.received=std::chrono::steady_clock::now();
        output=std::move(result); return true;
    } catch(const std::exception&) { return false; }
}
