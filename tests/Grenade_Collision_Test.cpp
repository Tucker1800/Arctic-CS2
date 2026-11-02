#include "src/grenades/grenade_collision_mesh.h"
#include "third_party/json.hpp"
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <limits>
#include <chrono>
#include <algorithm>
using namespace arctic::grenades;
int checks=0;
void check(bool ok,const char* label) {++checks;if(!ok)throw std::runtime_error(label);}
void write(const std::filesystem::path& p,const std::string& text) {std::ofstream f(p);f<<text;}
bool near(float a,float b,float epsilon=0.002f) {return std::abs(a-b)<epsilon;}
int main(int argc,char** argv) {
    try {
        if(argc!=2 && argc!=4)throw std::runtime_error("supply scratch directory [Dust2 OBJ installed VPK]");
        const auto dir=std::filesystem::absolute(argv[1]);std::filesystem::create_directories(dir);
        const auto obj=dir/"fixture.obj";
        std::string error;
        write(obj,"v -100 -100 0\nv 100 -100 0\nv 0 100 0\nf 1 2 3\n");
        auto mesh=CollisionMesh::LoadObj(obj,error);
        check(bool(mesh),"load floor");
        auto hit=mesh->TraceSphere({0,0,10},{0,0,-10},2);
        check(hit && hit->hit && near(hit->fraction,0.4f) && near(hit->end_pos.z,2),"sphere floor radius");
        hit=mesh->TraceSphere({0,0,-10},{0,0,10},2);
        check(hit && hit->hit && near(hit->fraction,0.4f) && hit->normal.z<0,"two sided floor");
        hit=mesh->TraceSphere({0,0,2},{0,0,4},2);
        check(hit && !hit->hit,"separating contact");
        hit=mesh->TraceSphere({0,0,2},{0,0,0},2);
        check(hit && hit->hit && near(hit->fraction,0),"zero fraction contact");
        check(!mesh->TraceSphere({NAN,0,0},{0,0,0},2),"nan trace rejected");
        check(!mesh->TraceSphere({0,0,0},{0,0,0},-1),"negative radius rejected");
        write(obj,"v 0 0 0\nv 10 0 0\nv 0 10 0\nf 1 2 3\n");
        mesh=CollisionMesh::LoadObj(obj,error);
        hit=mesh->TraceSphere({5,-1,10},{5,-1,-10},2);
        check(hit && hit->hit && near(hit->end_pos.z,std::sqrt(3.0f)),"edge sweep missed by center ray");
        hit=mesh->TraceSphere({-1,-1,10},{-1,-1,-10},2);
        check(hit && hit->hit && near(hit->end_pos.z,std::sqrt(2.0f)),"vertex sweep");
        hit=mesh->TraceSphere({-3,-3,10},{-3,-3,-10},2);
        check(hit && !hit->hit,"outside vertex radius");
        write(obj,"\tv 0 0 0\n v 10 0 0\nv 0 10 0\nf -3 -2 -1 # comment\n");
        check(bool(CollisionMesh::LoadObj(obj,error)),"whitespace negative indices inline comments");
        auto transform=CollisionMesh::Identity;transform[3]=100;transform[11]=50;
        mesh=CollisionMesh::LoadObj(obj,error,transform);
        hit=mesh->TraceSphere({102,2,60},{102,2,40},2);
        check(hit && hit->hit && near(hit->end_pos.z,52),"world alignment translation");
        transform={1,0,0,0,0,0,-1,0,0,1,0,0};
        mesh=CollisionMesh::LoadObj(obj,error,transform);
        hit=mesh->TraceSphere({2,10,2},{2,-10,2},2);
        check(hit && hit->hit && near(hit->end_pos.y,2),"Y-up axis alignment");
        write(obj,"v 0 0 0\nv 1 0 0\nv 0 1 0\nf 0 2 3\n");
        check(!CollisionMesh::LoadObj(obj,error),"zero index rejected");
        write(obj,"v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 9\n");
        check(!CollisionMesh::LoadObj(obj,error),"invalid face rejected");
        write(obj,"v 0 0 0\nv 1 0 0\nv 1 1 0\nv 0 1 0\nf 1 2 3 4\n");
        check(!CollisionMesh::LoadObj(obj,error),"untriangulated polygons rejected");
        write(obj,"v nan 0 0\nf 1 1 1\n");
        check(!CollisionMesh::LoadObj(obj,error),"nan vertex rejected");
        check(!CollisionMesh::LoadObj(dir/"missing.obj",error),"missing path rejected");
        check(SafeMapName("de_dust2") && !SafeMapName("../de_dust2") && !SafeMapName("Unavailable"),"map path traversal rejected");
        check(!SafeMapName("workshop/123/map"),"Workshop maps excluded");
        const float camera[16]={1,0,0,-10,0,0,1,-84,0,0,0,0,0,1,0,-20};
        const auto pose=CameraFromViewProjection(camera,{10,20,20});
        check(pose && near(pose->eye.x,10) && near(pose->eye.y,20) && near(pose->eye.z,84) &&
            near(pose->angles.yaw,90) && near(pose->angles.pitch,0),"coherent render camera pose");
        check(!CameraFromViewProjection(camera,{1000,1000,1000}),"distant camera rejected");
        check(!CameraFromViewProjection(camera,{-40,20,20}),"third-person camera rejected as release origin");
        const float singular[16]={};
        check(!CameraFromViewProjection(singular,{}),"singular camera rejected");
        check(!CameraFromViewProjection(nullptr,{}),"missing camera rejected");
        float crouched[16];std::copy(std::begin(camera),std::end(camera),crouched);crouched[7]=-66;
        const auto crouch=CameraFromViewProjection(crouched,{10,20,20});
        check(crouch && near(crouch->eye.z,66),"crouch eye follows render camera");
        const Vec3 tiltedEye{10,20,84},right{1.06066017f,-1.06066017f,0},up{0.70710678f,0.70710678f,1.7320508f},
            tiltedForward{0.61237244f,0.61237244f,-0.5f};
        const float tilted[16]={right.x,right.y,right.z,-right.dot(tiltedEye),up.x,up.y,up.z,-up.dot(tiltedEye),
            0,0,0,0,tiltedForward.x,tiltedForward.y,tiltedForward.z,-tiltedForward.dot(tiltedEye)};
        const auto tilt=CameraFromViewProjection(tilted,{10,20,20});
        check(tilt && (tilt->eye-tiltedEye).length()<0.002f && near(tilt->angles.pitch,30) && near(tilt->angles.yaw,45),
            "pitched/aspect-scaled camera remains aligned");
        check(LocalGeometryPath(dir/"mesh.obj") && !LocalGeometryPath("relative.obj") &&
            !LocalGeometryPath(L"\\\\server\\share\\mesh.obj") && !LocalGeometryPath(L"C:\\mesh.obj:stream"),"unsafe runtime paths rejected");
        const auto before=CollisionFileStamp(obj);write(obj,"changed length");
        check(before!=CollisionFileStamp(obj),"changed file fingerprint");
        check(!LoadVerifiedMapObj(obj,dir/"source.vpk","de_test",error),"bare OBJ rejected");
        // Runtime CryptoAPI checks are tested against PowerShell-generated fixtures.
        check(bool(LoadVerifiedMapObj(dir/"verified.obj",dir/"source.vpk","de_test",error)),"matching SHA256 manifest");
        const auto prepared=LoadVerifiedMapObj(dir/"verified.obj",dir/"source.vpk","de_test",error,true);
        check(bool(prepared),"validated BVH cache preparation");
        const auto cached=LoadVerifiedMapObj(dir/"verified.obj",dir/"source.vpk","de_test",error);
        check(cached && cached->TriangleCount()==prepared->TriangleCount(),"validated BVH cache round trip");
        write(dir/"verified.obj.bvh","truncated cache");
        check(bool(LoadVerifiedMapObj(dir/"verified.obj",dir/"source.vpk","de_test",error)),"damaged BVH cache rebuilds from verified OBJ");
        check(!LoadVerifiedMapObj(dir/"verified.obj",dir/"source.vpk","de_other",error),"wrong map rejected");
        const auto manifestPath=dir/"verified.obj.json";
        nlohmann::json manifest;{std::ifstream input(manifestPath);input>>manifest;}
        auto changed=manifest;changed["obj_sha256"]=std::string(64,'0');write(manifestPath,changed.dump());
        check(!LoadVerifiedMapObj(dir/"verified.obj",dir/"source.vpk","de_test",error),"changed OBJ digest rejected");
        changed=manifest;changed["world_from_obj"]={0,0,0,0,0,0,0,0,0,0,0,0};write(manifestPath,changed.dump());
        check(!LoadVerifiedMapObj(dir/"verified.obj",dir/"source.vpk","de_test",error),"singular alignment rejected");
        changed=manifest;changed["world_from_obj"]={1,1,0,0,0,1,0,0,0,0,1,0};write(manifestPath,changed.dump());
        check(!LoadVerifiedMapObj(dir/"verified.obj",dir/"source.vpk","de_test",error),"sheared alignment rejected");
        write(manifestPath,manifest.dump());
        write(dir/"source.vpk","changed source");
        check(!LoadVerifiedMapObj(dir/"verified.obj",dir/"source.vpk","de_test",error),"stale source hash rejected");
        CollisionProvider floor=MakeLocalFloorProvider(0);
        auto t=Simulate({0,0,60},{200,0,100},GrenadeKind::Smoke,floor);
        check(t.valid() && t.end_pos.z>=-0.01f && t.bounces.size()<20,"smoke rests without repeated gravity bounces");
        t=Simulate({0,0,60},{0,0,0},GrenadeKind::Molotov,floor);
        check(t.valid() && !t.bounces.empty() && t.surface_detonation,"molotov impact detonation");
        CollisionProvider empty;empty.hull=[](Vec3,Vec3 b,float){TraceResult t;t.end_pos=b;return std::optional<TraceResult>(t);};
        t=Simulate({0,0,60},{0,0,0},GrenadeKind::Smoke,empty);
        check(!t.valid() && t.reason==EndReason::TimedOut,"smoke cannot detonate while falling");
        t=Simulate({0,0,60},{500,0,500},GrenadeKind::HE,empty);
        check(t.valid() && t.bounces.empty(),"airborne HE detonation");
        t=Simulate({0,0,5000},{100,0,0},GrenadeKind::Molotov,empty);
        check(t.valid() && !t.surface_detonation,"airburst fire has no surface footprint");
        CollisionProvider bad;bad.hull=[](Vec3,Vec3,float)->std::optional<TraceResult>{return std::nullopt;};bad.ray=floor.ray;
        check(!TraceGrenadeHull({0,0,1},{0,0,-1},bad),"failed hull does not silently fall back");
        bad.hull=[](Vec3,Vec3,float){TraceResult t;t.hit=true;t.normal={0,0,9};return std::optional<TraceResult>(t);};
        check(!TraceGrenadeHull({0,0,1},{0,0,-1},bad),"invalid normals rejected");
        check(Simulate({NAN,0,0},{},GrenadeKind::HE,floor).reason==EndReason::InvalidInput,"invalid launch rejected");
        // Two walls within one tick: the second contact must reflect velocity too.
        write(obj,"v 5 -100 -100\nv 5 100 -100\nv 5 0 100\nv -5 -100 -100\nv -5 0 100\nv -5 100 -100\nf 1 2 3\nf 4 5 6\n");
        mesh=CollisionMesh::LoadObj(obj,error);
        CollisionProvider walls;walls.hull=[mesh](Vec3 a,Vec3 b,float r){return mesh->TraceSphere(a,b,r);};
        t=Simulate({0,0,10},{2000,0,0},GrenadeKind::HE,walls);
        check(t.bounces.size()>=2 && t.bounces[0].x>0 && t.bounces[1].x<0,"multiple tick contacts resolved");
        check(PreviewRadius(GrenadeKind::HE)>PreviewRadius(GrenadeKind::Smoke) &&
            PreviewRadius(GrenadeKind::Flashbang)==0,"typed radius semantics");
        if(argc==4) {
            const auto begin=std::chrono::steady_clock::now();
            auto real=LoadVerifiedMapObj(std::filesystem::absolute(argv[2]),std::filesystem::absolute(argv[3]),"de_dust2",error);
            check(bool(real),error.c_str());
            check(real->TriangleCount()>100000,"actual Dust2 physics triangle count");
            const auto loaded=std::chrono::steady_clock::now();
            int surfaces=0,validTrajectories=0;double worst=0,total=0;
            for(int x=-2000;x<=2000;x+=250)for(int y=-1000;y<=2500;y+=250) {
                const auto surface=real->TraceRay({float(x),float(y),1500},{float(x),float(y),-500});
                if(!surface || !surface->hit || surface->normal.z<0.8f)continue;
                const auto& p=surface->end_pos;
                const auto sphere=real->TraceSphere(p+Vec3{0,0,10},p-Vec3{0,0,10},2);
                check(sphere && sphere->hit && sphere->end_pos.z>=p.z+1.9f,"actual map sphere clearance");
                ++surfaces;
                CollisionProvider world;world.hull=[real](Vec3 a,Vec3 b,float r){return real->TraceSphere(a,b,r);};
                const auto simBegin=std::chrono::steady_clock::now();
                const auto prediction=Simulate(p+Vec3{0,0,64},{300,0,200},GrenadeKind::HE,world);
                const double ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-simBegin).count();
                total+=ms;worst=std::max(worst,ms);
                if(prediction.valid())++validTrajectories;
            }
            check(surfaces>=50,"real map floor coverage");
            check(validTrajectories>=surfaces/2,"real map trajectories complete");
            std::cout<<"Dust2 triangles="<<real->TriangleCount()<<" floors="<<surfaces<<" completed="<<validTrajectories
                <<" load_ms="<<std::chrono::duration<double,std::milli>(loaded-begin).count()
                <<" mean_sim_ms="<<(total/surfaces)<<" max_sim_ms="<<worst<<"\n";
        }
        std::cout<<"PASS "<<checks<<" checks\n";
        return 0;
    } catch(const std::exception& e) {std::cerr<<"FAIL after "<<checks<<": "<<e.what()<<"\n";return 1;}
}
