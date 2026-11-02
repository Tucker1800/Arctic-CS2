#include "src/grenades/grenade_effects.h"
#include "src/grenades/grenade_trail.h"
#include <cstring>
#include <iostream>
#include <cstdlib>
using namespace arctic::grenades;
int checks=0;
void check(bool ok,const char* name){++checks;if(!ok){std::cerr<<"FAIL: "<<name<<'\n';std::exit(1);}}
int main(){
    GrenadeTrail trail;
    trail.Observe({0,0,0},100);trail.Observe({10,0,0},116);
    check(trail.points.size()==2,"observed flight samples retained");
    trail.Observe({10,0,0},132);check(trail.points.size()==2,"stationary samples not duplicated");
    check(trail.Opacity(616)==1 && trail.Opacity(3116)==0,"post-flight trail fades");
    trail.Observe({1000,0,0},148);check(trail.points.size()==1,"teleport cannot create long false line");
    trail.Observe({1001,0,0},500);check(trail.points.size()==1,"sample gap breaks reused entity trail");
    for(int i=0;i<600;++i)trail.Observe({float(1001+i),0,0},516+i*16);
    check(trail.points.size()==512,"trail memory bounded");
    std::array<unsigned char,4096> memory{};
    std::map<std::string,uintptr_t> fields;
    size_t cursor=0;
    auto put=[&](const char* name,const auto& value){fields[name]=cursor;std::memcpy(memory.data()+cursor,&value,sizeof(value));cursor+=sizeof(value);};
    auto reader=[&](uintptr_t address,void* out,size_t bytes){if(address<4096 || address-4096>memory.size() || bytes>memory.size()-(address-4096))return false;std::memcpy(out,memory.data()+address-4096,bytes);return true;};
    put("C_SmokeGrenadeProjectile::m_bDidSmokeEffect",uint8_t(0));
    put("C_SmokeGrenadeProjectile::m_vSmokeDetonationPos",Vec3{100,200,30});
    put("C_SmokeGrenadeProjectile::m_nSmokeEffectTickBegin",640);
    check(!ReadLiveEffect(4096,EffectKind::Smoke,fields,reader),"in-flight smoke excluded");
    memory[0]=1;
    auto smoke=ReadLiveEffect(4096,EffectKind::Smoke,fields,reader);
    check(smoke && smoke->center.x==100,"live smoke position");
    check(RemainingEffect(*smoke,1280).remaining==10,"late discovery uses begin tick");
    check(!RemainingEffect(*smoke,100).known,"clock rollback unknown");
    check(!RemainingEffect(*smoke,-1).known,"missing clock unknown");
    check(RemainingEffect(*smoke,2000).remaining==0,"elapsed reference fades");
    check(EstimateEffectDamage(*smoke,1280,{100,200,30},100,EffectSight::Clear).nextSecond==0,"smoke zero damage");
    std::array<Vec3,64> positions{};positions[0]={100,200,30};positions[1]={500,200,30};
    std::array<uint8_t,64> burning{};burning[0]=burning[1]=1;
    put("C_Inferno::m_fireCount",2);put("C_Inferno::m_firePositions",positions);
    put("C_Inferno::m_bFireIsBurning",burning);put("C_Inferno::m_bInPostEffectTime",uint8_t(0));
    put("C_Inferno::m_nFireEffectTickBegin",640);put("C_Inferno::m_nFireLifetime",7.f);
    auto fire=ReadLiveEffect(4096,EffectKind::Fire,fields,reader);
    check(fire && fire->burning.size()==2 && fire->durationFromGame,"active patches and live lifetime");
    check(!EstimateEffectDamage(*fire,704,{300,200,30},100,EffectSight::Clear).inFire,"gap inside enclosing circle excluded");
    check(!EstimateEffectDamage(*fire,704,{100,200,130},100,EffectSight::Clear).inFire,"other floor excluded");
    auto damage=EstimateEffectDamage(*fire,704,{100,200,30},100,EffectSight::Clear);
    check(damage.nextSecond==40 && damage.ifStaying==100,"conditional exposure capped to health");
    check(EstimateEffectDamage(*fire,704,{100,200,30},15,EffectSight::Clear).nextSecond==15,"low health cap");
    check(!EstimateEffectDamage(*fire,704,{100,200,30},100,EffectSight::Unknown).known,"unknown occlusion not asserted");
    check(EstimateEffectDamage(*fire,704,{100,200,30},100,EffectSight::Blocked).nextSecond==0,"blocked damage zero");
    check(EstimateEffectDamage(*fire,1200,{100,200,30},100,EffectSight::Clear).nextSecond==40,"live flames after timer remain hazardous");
    memory[fields["C_Inferno::m_bInPostEffectTime"]]=1;
    check(ReadLiveEffect(4096,EffectKind::Fire,fields,reader).has_value(),"active patches survive visual post-effect transition");
    memory[fields["C_Inferno::m_bInPostEffectTime"]]=0;
    int invalid=65;std::memcpy(memory.data()+fields["C_Inferno::m_fireCount"],&invalid,4);
    check(!ReadLiveEffect(4096,EffectKind::Fire,fields,reader),"invalid array count rejected");
    check(!ReadLiveEffect(4096,EffectKind::Smoke,{},reader),"missing schema fails closed");
    std::cout<<checks<<" deployed-effect checks passed\n";
}
