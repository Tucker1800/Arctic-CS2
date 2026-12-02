#include "src/game-state/GameState.hpp"
#include "third_party/json.hpp"
#include <cstdlib>

using nlohmann::json;

namespace {
bool ParseVec(const std::string& s, float& x, float& y, float& z) {
    const char* p = s.c_str(); char* end = nullptr;
    x = std::strtof(p, &end); if (end == p) return false;
    if (*end != ',') return false; ++end;
    y = std::strtof(end, &end); if (*end != ',') return false; ++end;
    z = std::strtof(end, &end);
    return true;
}
}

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
        std::string localId;
        if(j.contains("player")) {
            auto& player=j.at("player"); result.player=text(player,"name",result.player);
            if(player.contains("steamid")&&player.at("steamid").is_string())
                localId=player.at("steamid").get<std::string>();
            if(player.contains("state")) {
                auto& state=player.at("state");
                auto number=[&](const char* key) {
                    if(!state.contains(key)) return -1;
                    int v=state.at(key).get<int>(); return v>=0 && v<=100 ? v : -1;
                };
                result.health=number("health"); result.armour=number("armor");
            }
        }
        if(j.contains("allplayers")&&j.at("allplayers").is_object()) {
            for(const auto& entry : j.at("allplayers").items()) {
                const auto& pl=entry.value();
                if(!pl.is_object()) continue;
                GsiPlayer gp; gp.id=entry.key(); gp.name=text(pl,"name",gp.id);
                if(pl.contains("team")) {
                    const auto team=text(pl,"team","");
                    gp.team = team=="CT" ? 3 : (team=="T" ? 2 : 0);
                }
                if(pl.contains("state")&&pl.at("state").is_object()) {
                    const auto& st=pl.at("state");
                    if(st.contains("health")&&st.at("health").is_number()) gp.health=st.at("health").get<int>();
                    if(st.contains("armor")&&st.at("armor").is_number()) gp.armour=st.at("armor").get<int>();
                }
                if(pl.contains("position")&&pl.at("position").is_string()&&
                   !ParseVec(pl.at("position").get<std::string>(),gp.x,gp.y,gp.z)) { gp.x=gp.y=gp.z=0; }
                gp.local=!localId.empty()&&gp.id==localId;
                result.players.push_back(std::move(gp));
            }
        }
        result.status="GSI connected"; result.received=std::chrono::steady_clock::now();
        output=std::move(result); return true;
    } catch(const std::exception&) { return false; }
}
