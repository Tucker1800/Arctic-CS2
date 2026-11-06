#include "src/misc/AutoAcceptCore.hpp"
#include <cstdio>
#include <stdexcept>
void Check(bool b,const char* message){if(!b)throw std::runtime_error(message);}
int main() {
    try {
        auto_accept::Gate gate;
        Check(!gate.Event("popup_accept_match_beep",5000),"No accept without found notification");
        Check(!gate.Event("popup_accept_match_found",100),"Never accept in early found event");
        Check(!gate.Event("popup_accept_match_beep",1599),"Delay must elapse");
        Check(!gate.Event("unrelated_ui_event",1700),"Ignore unrelated events");
        Check(gate.Event("popup_accept_match_beep",2100),"Accept on later active-popup beep");
        Check(!gate.Event("popup_accept_match_beep",2101),"Prevent concurrent/reentrant duplicate");
        gate.Complete(true);
        Check(!gate.Event("popup_accept_match_beep",3100),"Accept once per notification");
        for(const char* cancel:{"popup_accept_match_person","popup_accept_match_waitquiet","popup_accept_match_confirmed_casual"}) {
            gate.Event("popup_accept_match_found",4000);gate.Event(cancel,4100);
            Check(!gate.Event("popup_accept_match_beep",6000),"Manual acceptance/casual flow cancels work");
        }
        gate.Event("popup_accept_match_found",7000);
        Check(!gate.Event("popup_accept_match_beep",23000),"Expired notifications cannot accept");
        gate.Event("popup_accept_match_found",24000);gate.Reset();
        Check(!gate.Event("popup_accept_match_beep",26000),"Disabling cancels work");
        gate.Event("popup_accept_match_found",30000);
        for(int i=0;i<3;++i) {Check(gate.Event("popup_accept_match_beep",32000+i*1000),"Bounded retry");gate.Complete(false);}
        Check(!gate.Event("popup_accept_match_beep",36000),"Stop retrying after three attempts");
        std::puts("PASS: ready-event gating, delay, one-shot, reentrancy, cancellation, expiry and bounded retry");
        return 0;
    }catch(const std::exception& e){std::fprintf(stderr,"FAIL: %s\n",e.what());return 1;}
}
