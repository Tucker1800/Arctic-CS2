#include "src/game-state/GameState.hpp"
#include <cassert>
#include <iostream>
int main(){
    GameState s;
    const std::string valid=R"({"auth":{"token":"test"},"provider":{"appid":730},"map":{"name":"de_dust2"},"round":{"phase":"live"},"player":{"name":"Tom %s","state":{"health":73,"armor":50}}})";
    assert(DecodeGameState(valid,"test",s));
    assert(s.health==73 && s.armour==50 && s.map=="de_dust2" && s.player=="Tom %s");
    const auto time=s.received;
    assert(!DecodeGameState(valid,"wrong",s)); assert(s.received==time);
    assert(!DecodeGameState("{","test",s));
    assert(!DecodeGameState(R"({"auth":{"token":"test"},"provider":{"appid":570}})","test",s));
    assert(!DecodeGameState(std::string(262145,'x'),"test",s));
    assert(DecodeGameState(R"({"auth":{"token":"test"},"provider":{"appid":730}})","test",s));
    assert(s.health==-1 && s.armour==-1 && s.map=="Unavailable");
    assert(!DecodeGameState(R"({"auth":{"token":"test"},"provider":{"appid":730},"player":{"state":{"health":"bad"}}})","test",s));
    assert(DecodeGameState(R"({"auth":{"token":"test"},"provider":{"appid":730},"player":{"name":"\u0422\u043e\u043c","state":{"health":101}}})","test",s));
    assert(s.health==-1 && s.player!="Unavailable");
    std::cout<<"Game-state decoder: 12 checks passed\n";
}
