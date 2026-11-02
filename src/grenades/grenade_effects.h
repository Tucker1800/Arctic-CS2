#pragma once
#include "grenade_prediction.h"
#include <map>
#include <string>
#include <array>

namespace arctic::grenades {
enum class EffectKind { Smoke, Fire };
enum class EffectSight { Clear, Blocked, Unknown };
using EffectReader=std::function<bool(uintptr_t,void*,size_t)>;
struct LiveEffect {
    uintptr_t entity=0;
    EffectKind kind=EffectKind::Smoke;
    int beginTick=0;
    Vec3 center{};
    float radius=0,patchRadius=32,duration=0;
    bool durationFromGame=false;
    std::vector<Vec3> burning;
};
struct EffectTimer { bool known=false;float remaining=0,fraction=1; };
struct EffectDamage {
    bool inFire=false,known=true,blocked=false,totalKnown=false;
    Vec3 contact{};
    float nextSecond=0,ifStaying=0;
};
// Only live schema field offsets are accepted; there are no guessed offsets.
std::optional<LiveEffect> ReadLiveEffect(uintptr_t entity,EffectKind kind,
    const std::map<std::string,uintptr_t>& fields,const EffectReader& reader,const char** reason=nullptr);
EffectTimer RemainingEffect(const LiveEffect& effect,int currentTick);
// 40 HP/s is an explicitly assumed reference model, not a queried server convar.
constexpr float kReferenceFireDps=40.0f;
EffectDamage EstimateEffectDamage(const LiveEffect& effect,int currentTick,
    Vec3 feet,int health,EffectSight sight);
}
