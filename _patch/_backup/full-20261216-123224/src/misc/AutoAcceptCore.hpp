#pragma once
#include <cstdint>
#include <string_view>

namespace auto_accept {
class Gate {
    std::uint64_t started=0;
    bool pending=false,inFlight=false;
    unsigned attempts=0;
public:
    void Reset() {pending=false;inFlight=false;started=0;attempts=0;}
    bool Event(std::string_view event,std::uint64_t now) {
        if(event=="popup_accept_match_found") {
            if(!pending){pending=true;started=now;attempts=0;}
            return false;
        }
        if(event=="popup_accept_match_person" || event=="popup_accept_match_waitquiet" ||
            event=="popup_accept_match_confirmed_casual") {Reset();return false;}
        if(!pending)return false;
        if(now<started || now-started>15000){Reset();return false;}
        if(event!="popup_accept_match_beep" || now-started<1500 || attempts>=3 || inFlight)return false;
        ++attempts;inFlight=true;return true;
    }
    void Complete(bool accepted) {if(accepted)Reset();else inFlight=false;}
};
}
