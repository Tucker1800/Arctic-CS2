#include "src/grenades/grenade_collision_mesh.h"
#include <iostream>
#include <chrono>
#include <algorithm>
#include <stdexcept>
using namespace arctic::grenades;
int main(int argc,char** argv) {
    if(argc!=3 && argc!=4)return 2;
    const bool warm=argc==4 && std::string(argv[3])=="--warm";
    const auto assets=std::filesystem::absolute(argv[1]),packages=std::filesystem::absolute(argv[2]);
    int maps=0,failed=0,throws=0;
    for(const auto& entry:std::filesystem::directory_iterator(packages)) {
        const auto name=entry.path().stem().string();
        if(entry.path().extension()!=".vpk" || name.find("_vanity")!=std::string::npos ||
           !(name.rfind("de_",0)==0 || name.rfind("cs_",0)==0 || name.rfind("ar_",0)==0 || name.rfind("rush_",0)==0))continue;
        try {
            const auto begin=std::chrono::steady_clock::now();
            std::string error;
            auto mesh=LoadVerifiedMapObj(assets/(name+".obj"),entry.path(),name,error,!warm);
            if(!mesh)throw std::runtime_error(error);
            const double load=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-begin).count();
            const auto bounds=mesh->Bounds();const auto low=bounds[0],extent=bounds[1]-low;
            int floors=0,complete=0,sims=0;double worst=0,total=0;
            CollisionProvider world;world.hull=[mesh](Vec3 a,Vec3 b,float r){return mesh->TraceSphere(a,b,r);};
            for(int x=1;x<24;++x)for(int y=1;y<24;++y) {
                const float px=low.x+extent.x*float(x)/24,py=low.y+extent.y*float(y)/24;
                const auto hit=mesh->TraceRay({px,py,bounds[1].z+32},{px,py,low.z-32});
                if(!hit || !hit->hit || hit->normal.z<0.9f)continue;
                ++floors;
                const auto sphere=mesh->TraceSphere(hit->end_pos+hit->normal*8,hit->end_pos-hit->normal*8,2);
                if(!sphere || !sphere->hit)throw std::runtime_error("floor sphere contact failed");
                if(sims>=24 || (warm && (x+3*y)%17!=0))continue;
                const auto start=hit->end_pos+Vec3{0,0,64};
                const auto tick=std::chrono::steady_clock::now();
                const auto a=Simulate(start,{300,0,200},GrenadeKind::HE,world);
                const double ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-tick).count();
                total+=ms;worst=std::max(worst,ms);++sims;
                const auto b=Simulate(start,{300,0,200},GrenadeKind::HE,world);
                if(a.reason!=b.reason || (a.end_pos-b.end_pos).length_sq()!=0 || a.points.size()!=b.points.size() || a.bounces.size()!=b.bounces.size())
                    throw std::runtime_error("identical throw changed under CPU scheduling");
                for(size_t i=1;i<a.points.size();++i)if((a.points[i]-a.points[i-1]).length()>32)
                    throw std::runtime_error("trajectory sampling gap");
                if(a.valid())++complete;
            }
            if(!floors || !sims || complete*4<sims*3)throw std::runtime_error("insufficient sampled floors/completed throws");
            ++maps;throws+=sims;
            std::cout<<name<<" triangles="<<mesh->TriangleCount()<<" floors="<<floors<<" complete="<<complete<<"/"<<sims
                <<" load_ms="<<load<<" mean_sim_ms="<<(total/sims)<<" max_sim_ms="<<worst<<std::endl;
        } catch(const std::exception& e) {++failed;std::cout<<"FAIL "<<name<<": "<<e.what()<<std::endl;}
    }
    std::cout<<"RESULT maps="<<maps<<" failed="<<failed<<" deterministic_pairs="<<throws<<std::endl;
    return maps && !failed?0:1;
}
