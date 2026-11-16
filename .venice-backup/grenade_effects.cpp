```cpp
#include "grenade_effects.h"
#include <algorithm>
#include <limits>

namespace arctic::grenades {
namespace {
bool World(Vec3 p){return p.finite() && std::abs(p.x)<=200000 && std::abs(p.y)<=200000 && std::abs(p.z)<=200000;}
template<class T> bool Field(uintptr_t entity,const char* name,T& out,
    const std::map<std::string,uintptr_t>& fields,const EffectReader& reader) {
    const auto f=fields.find(name);
    return entity && reader && f!=fields.end() && f->second<=0x10000 &&
        entity<=std::numeric_limits<uintptr_t>::max()-f->second-sizeof(T) && reader(entity+f->second,&out,sizeof(T));
}
} // namespace

std::optional<LiveEffect> ReadLiveEffect(uintptr_t entity,EffectKind kind,
    const std::map<std::string,uintptr_t>& fields,const EffectReader& reader,const char** reason) {
    LiveEffect out;out.entity=entity;out.kind=kind;
    if(reason)*reason="invalid effect data";
    auto get=[&](const char* name,auto& v){const bool ok=Field(entity,name,v,fields,reader);if(!ok && reason)*reason=name;return ok;};
    if(kind==EffectKind::Smoke) {
        uint8_t did=0;
        const bool didSmoke = get("C_SmokeGrenadeProjectile::m_bDidSmokeEffect", did) && did == 1;
        if(!get("C_SmokeGrenadeProjectile::m_nSmokeEffectTickBegin",out.beginTick) || out.beginTick <= 0) {
            if(reason)*reason="molotov tick begin unresolved";
            return std::nullopt;
        }
        if ((!didSmoke && out.beginTick <= 0) ||
            !get("C_SmokeGrenadeProjectile::m_vSmokeDetonationPos",out.center) || !World(out.center))return {};
        out.radius=144;out.duration=18; // approximate footprint; lifetime is ~18s
        return out;
    }
    // The visual post-effect flag is not proof that every replicated fire patch
    // is extinguished. Active patch flags are the authoritative input here.
    int count=0;
    if(!get("C_Inferno::m_fireCount",count))return {};
    if(count<1 || count>64) {if(reason)*reason="invalid/empty fire count";return {};}
    std::array<Vec3,64> points{};std::array<uint8_t,64> burning{};
    if(!get("C_Inferno::m_firePositions",points) || !get("C_Inferno::m_bFireIsBurning",burning))return {};
    for(int i=0;i<count;++i) {
        if(burning[i]>1)return {};
        if(!burning[i])continue;
        if(!World(points[i]))return {};
        if(!out.burning.empty() && (points[i]-out.burning.front()).length_sq()>1024.0f*1024.0f)return {};
        out.burning.push_back(points[i]);out.center=out.center+points[i];
    }
    if(out.burning.empty()) {if(reason)*reason="no burning patches";return {};}
    out.center=out.center*(1.0f/float(out.burning.size()));
    float width=0;
    if(get("C_Inferno::m_maxFireHalfWidth",width) && std::isfinite(width) && width>=8 && width<=128) {
        out.patchRadius=width;
    } else if(out.burning.size()>1) {
        // Derive a patch half-width from the closest pair of burning points
        // rather than leaving an unmeasured struct default to be trusted.
        float nearest=std::numeric_limits<float>::max();
        for(size_t i=0;i<out.burning.size();++i)
            for(size_t j=i+1;j<out.burning.size();++j) {
                const auto d=out.burning[i]-out.burning[j];
                nearest=std::min(nearest,std::sqrt(d.length_sq()));
            }
        if(std::isfinite(nearest))out.patchRadius=std::clamp(nearest*0.5f,8.0f,128.0f);
    }
    for(const auto& p:out.burning) {
        const float x=p.x-out.center.x,y=p.y-out.center.y;
        out.radius=std::max(out.radius,std::sqrt(x*x+y*y)+out.patchRadius);
    }
    get("C_Inferno::m_nFireEffectTickBegin",out.beginTick);
    float lifetime=0;
    if(get("C_Inferno::m_nFireLifetime",lifetime) && std::isfinite(lifetime) && lifetime>=0.2f && lifetime<=60) {
        out.duration=lifetime;out.durationFromGame=true;
    }
    return out;
}

EffectTimer RemainingEffect(const LiveEffect& effect,int currentTick) {
    EffectTimer out;
    if(effect.beginTick<=0 || currentTick<effect.beginTick || currentTick<0 ||
       !std::isfinite(effect.duration) || effect.duration<=0)return out;
    const double age=(static_cast<int64_t>(currentTick)-effect.beginTick)/64.0;
    if(age>120)return out; // clock/map mismatch; never invent a fresh countdown
    out.known=true;
    out.remaining=std::max(0.0f,effect.duration-static_cast<float>(age));
    out.fraction=std::clamp(out.remaining/effect.duration,0.0f,1.0f);
    return out;
}

EffectDamage EstimateEffectDamage(const LiveEffect& effect,int currentTick,Vec3 feet,int health,EffectSight sight) {
    EffectDamage out;
    if(!World(feet) || health<1 || health>100) {out.known=false;return out;}
    if(kind==EffectKind::Smoke)return out; // deployed cloud has no ongoing HP damage
    float closest=std::numeric_limits<float>::max();
    for(const auto& p:effect.burning) {
        if(std::abs(feet.z-p.z)>48)continue; // avoid attributing fire on a different floor
        const float x=feet.x-p.x,y=feet.y-p.y,d=x*x+y*y;
        if(d<closest) {closest=d;out.contact=p;}
    }
    out.inFire=closest<=(effect.patchRadius+16)*(effect.patchRadius+16);
    if(!out.inFire)return out;
    out.known=sight!=EffectSight::Unknown;out.blocked=sight==EffectSight::Blocked;
    if(!out.known || out.blocked)return out;
    const auto timer=RemainingEffect(effect,currentTick);
    // A reference lifetime reaching zero does not prove live flames are harmless.
    const float horizon=timer.known && timer.remaining>0?std::min(1.0f,timer.remaining):1.0f;
    out.nextSecond=std::min(float(health),kReferenceFireDps*horizon);
    out.totalKnown=timer.known && timer.remaining>0;
    if(out.totalKnown)out.ifStaying=std::min(float(health),kReferenceFireDps*timer.remaining);
    return out;
}
} // namespace arctic::grenades
```
