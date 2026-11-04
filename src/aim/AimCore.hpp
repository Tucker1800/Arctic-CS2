#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>

// Portable targeting math and activation state. No process or input access.
namespace aim_core {
struct Vec3 { float x=0,y=0,z=0; };
struct Angles { float pitch=0,yaw=0; };
inline bool Finite(Vec3 p){return std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z);}
inline float Wrap(float degrees){return std::remainder(degrees,360.f);}
inline bool LookAt(Vec3 eye,Vec3 target,Angles& out){
    if(!Finite(eye)||!Finite(target))return false;
    const float x=target.x-eye.x,y=target.y-eye.y,z=target.z-eye.z;
    const float flat=std::hypot(x,y);
    if(!std::isfinite(flat)||std::hypot(flat,z)<.01f)return false;
    constexpr float toDegrees=57.2957795131f;
    out={std::clamp(-std::atan2(z,flat)*toDegrees,-89.f,89.f),Wrap(std::atan2(y,x)*toDegrees)};
    return std::isfinite(out.pitch)&&std::isfinite(out.yaw);
}
inline float Error(Angles from,Angles to){return std::hypot(to.pitch-from.pitch,Wrap(to.yaw-from.yaw));}
inline Angles Smooth(Angles from,Angles to,float amount,float seconds){
    const float alpha=amount<=1.f?1.f:1.f-std::exp(-60.f*std::clamp(seconds,0.f,.05f)/std::clamp(amount,1.f,10.f));
    return {std::clamp(from.pitch+(to.pitch-from.pitch)*alpha,-89.f,89.f),Wrap(from.yaw+Wrap(to.yaw-from.yaw)*alpha)};
}
inline Angles HumanisedSmooth(Angles from,Angles to,float smoothness,float seconds,float strength){
    if(strength<=0.f)return Smooth(from,to,smoothness,seconds);
    const float error=Error(from,to);
    const float intensity=std::clamp(strength,0.f,100.f)*.01f;
    const float fineCorrection=1.f-std::clamp(error/8.f,0.f,1.f);
    const float damping=smoothness+intensity*(2.f+5.f*fineCorrection);
    const float alpha=1.f-std::exp(-60.f*std::clamp(seconds,0.f,.05f)/damping);
    return {std::clamp(from.pitch+(to.pitch-from.pitch)*alpha,-89.f,89.f),
            Wrap(from.yaw+Wrap(to.yaw-from.yaw)*alpha)};
}
inline Angles CompensateRecoil(Angles target,Angles punch,float horizontal,float vertical){
    return {std::clamp(target.pitch-punch.pitch*.02f*vertical,-89.f,89.f),
            Wrap(target.yaw-punch.yaw*.02f*horizontal)};
}
inline bool TeamAllowed(bool players,bool enemiesOnly,bool includeTeam,int local,int target){
    return players&&(local==2||local==3)&&(target==2||target==3)&&
        (target!=local || (includeTeam&&!enemiesOnly));
}
// Prefer the existing lock only while it remains an eligible in-FOV candidate.
// Otherwise acquire the closest angular target from the already filtered list.
struct Selection {
    float radius,bestError;
    std::uint64_t locked=0,chosen=0;
    Selection(float coneRadius,std::uint64_t lock=0):radius(coneRadius),bestError(coneRadius),locked(lock){}
    bool Consider(std::uint64_t identity,float error){
        if(!identity || !std::isfinite(error) || error<0 || error>=radius)return false;
        if(chosen && chosen==locked)return false;
        if(identity==locked || error<bestError){chosen=identity;bestError=error;return true;}
        return false;
    }
};
struct Gate {
    bool down=false,latched=false;
    int previousMode=-1;
    std::uint64_t target=0,since=0;
    void ClearTarget(){target=since=0;}
    void Reset(bool held=false){down=held;latched=false;previousMode=-1;ClearTarget();}
    bool Active(bool allowed,bool held,int mode){
        if(!allowed || (mode!=0&&mode!=1)){Reset(held);return false;}
        if(previousMode!=mode){latched=false;ClearTarget();previousMode=mode;}
        if(mode==1&&held&&!down)latched=!latched;
        down=held;
        const bool active=mode==0?held:latched;
        if(!active)ClearTarget();
        return active;
    }
    bool Ready(std::uint64_t identity,std::uint64_t now,int delay){
        if(!identity){ClearTarget();return false;}
        if(target!=identity||now<since){target=identity;since=now;}
        return now-since>=std::uint64_t(std::clamp(delay,0,500));
    }
};
}
