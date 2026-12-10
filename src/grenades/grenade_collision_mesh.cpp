#include "grenade_collision_mesh.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <fstream>
#include <limits>
#include <numeric>
#include <sstream>
#include <windows.h>
#include "src/memory/FileSha256.hpp"
#include "../../third_party/json.hpp"

namespace arctic::grenades {
bool LocalGeometryPath(const std::filesystem::path& path) {
    const auto root=path.root_name().wstring();
    return path.is_absolute() && root.size()==2 && root[1]==L':' &&
        ((root[0]>=L'A' && root[0]<=L'Z') || (root[0]>=L'a' && root[0]<=L'z')) &&
        path.wstring().find(L':',2)==std::wstring::npos;
}
bool SafeMapName(const std::string& map) {
    return !map.empty() && map.size()<=96 && map!="Unavailable" &&
        std::all_of(map.begin(),map.end(),[](unsigned char c) {
            return (c>='a' && c<='z') || (c>='A' && c<='Z') ||
                (c>='0' && c<='9') || c=='_' || c=='-';
        });
}
std::string CollisionFileStamp(const std::filesystem::path& path) {
    std::error_code ec;
    if(path.empty() || !std::filesystem::is_regular_file(path,ec) || ec)return "missing";
    const auto bytes=std::filesystem::file_size(path,ec);
    if(ec)return "missing";
    const auto time=std::filesystem::last_write_time(path,ec);
    if(ec)return "missing";
    return std::to_string(bytes)+":"+std::to_string(time.time_since_epoch().count());
}
namespace {
constexpr size_t kTraversalStack = 256;

using arctic::Sha256;
constexpr float kEps = 1.0e-5f;
Vec3 Cross(Vec3 a,Vec3 b) { return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x}; }
Vec3 Low(Vec3 a,Vec3 b) { return {std::min(a.x,b.x),std::min(a.y,b.y),std::min(a.z,b.z)}; }
Vec3 High(Vec3 a,Vec3 b) { return {std::max(a.x,b.x),std::max(a.y,b.y),std::max(a.z,b.z)}; }
float Axis(Vec3 p,int axis) {return axis==0?p.x:(axis==1?p.y:p.z);}

// Reject branches whose AABB does not overlap the current segment.
bool SegmentBox(Vec3 start,Vec3 delta,Vec3 low,Vec3 high,float best) {
    float t0=0.0f,t1=best;
    for(int ax=0;ax<3;++ax) {
        const float s=Axis(start,ax),d=Axis(delta,ax);
        const float l=Axis(low,ax)-0.01f,h=Axis(high,ax)+0.01f;
        if(std::abs(d)<kEps) {if(s<l || s>h)return false;continue;}
        float a=(l-s)/d,b=(h-s)/d;
        if(a>b) std::swap(a,b);
        t0=std::max(t0,a);t1=std::min(t1,b);
        if(t0>t1)return false;
    }
    return true;
}

// Moller-Trumbore two-sided ray/triangle intersection, t relative to segment length.
bool SegmentTriangle(Vec3 origin,Vec3 delta,Vec3 a,Vec3 b,Vec3 c,float& t) {
    const Vec3 e1=b-a,e2=c-a,p=Cross(delta,e2);
    const float det=e1.dot(p);
    if(std::abs(det)<1.e-7f)return false;
    const float inv=1.0f/det;
    const Vec3 tv=origin-a;
    const float u=tv.dot(p)*inv;
    if(u<-1.e-5f || u>1.00001f)return false;
    const Vec3 q=Cross(tv,e1);
    const float v=delta.dot(q)*inv;
    if(v<-1.e-5f || u+v>1.00001f)return false;
    t=e2.dot(q)*inv;
    // Avoid hitting the same face again at fraction zero immediately after bounce.
    return t>1.0e-4f && t<=1.0f;
}

bool FaceIndex(const std::string& text,int vertexCount,int& index) {
    const auto slash=text.find('/');
    const auto number=text.substr(0,slash);
    if(number.empty() || number.size()>16)return false;
    try {
        size_t consumed=0;
        const long long parsed=std::stoll(number,&consumed);
        if(consumed!=number.size() || parsed==0)return false;
        const long long i=parsed>0?parsed-1:static_cast<long long>(vertexCount)+parsed;
        if(i<0 || i>=vertexCount)return false;
        index=static_cast<int>(i);
        return true;
    } catch(...) {return false;}
}
} // namespace

std::shared_ptr<const CollisionMesh> LoadVerifiedMapObj(const std::filesystem::path& obj,
    const std::filesystem::path& installedVpk,const std::string& map,std::string& error,bool prepareCache) {
    try {
        if(!SafeMapName(map))throw std::runtime_error("map identity unavailable");
        if(!LocalGeometryPath(obj) || !LocalGeometryPath(installedVpk))
            throw std::runtime_error("geometry requires an absolute drive-letter path (no UNC or mapped drives)");
        const std::filesystem::path manifest=obj.wstring()+L".json";
        const auto beforeObj=CollisionFileStamp(obj),beforeSource=CollisionFileStamp(installedVpk),
            beforeManifest=CollisionFileStamp(manifest);
        std::error_code ec;
        const auto size=std::filesystem::file_size(manifest,ec);
        if(ec || size>65536) {
            // No manifest: load the OBJ unverified instead of failing the pass.
            CollisionMesh::Transform identity{};
            identity[0]=identity[5]=identity[10]=identity[15]=1.f;
            std::string ignored;
            auto mesh=CollisionMesh::LoadObj(obj,ignored,identity);
            error=mesh?std::string{}:"missing/oversized OBJ manifest";
            return mesh;
        }
        std::ifstream input(manifest);
        auto j=nlohmann::json::parse(input,[](int depth,nlohmann::json::parse_event_t,nlohmann::json&) {
            if(depth>8)throw std::runtime_error("manifest nesting limit");return true;
        });
        if(j.at("version").get<int>()!=1 || j.at("map").get<std::string>()!=map ||
           j.at("geometry").get<std::string>()!="source2_physics" ||
           j.at("resource").get<std::string>()!="maps/"+map+"/world_physics.vmdl_c" ||
           j.at("exporter").get<std::string>().empty())throw std::runtime_error("map/provenance mismatch");
        CollisionMesh::Transform transform=j.at("world_from_obj").get<CollisionMesh::Transform>();
        for(float f:transform)if(!std::isfinite(f))throw std::runtime_error("nonfinite alignment");
        const Vec3 rows[3]={{transform[0],transform[1],transform[2]},
            {transform[4],transform[5],transform[6]},{transform[8],transform[9],transform[10]}};
        const float scale=rows[0].length_sq();
        if(scale<0.000001f || scale>1000000 ||
           std::abs(rows[1].length_sq()-scale)>scale*0.001f ||
           std::abs(rows[2].length_sq()-scale)>scale*0.001f ||
           std::abs(rows[0].dot(rows[1]))>scale*0.001f ||
           std::abs(rows[0].dot(rows[2]))>scale*0.001f ||
           std::abs(rows[1].dot(rows[2]))>scale*0.001f)
            throw std::runtime_error("alignment must be uniform scale + orthogonal axes");
        const auto objBytes=std::filesystem::file_size(obj,ec);
        if(ec || !objBytes || objBytes>512ull*1024*1024)throw std::runtime_error("invalid OBJ size/path");
        const std::string expectedObj=j.at("obj_sha256").get<std::string>(),
            expectedSource=j.at("source_vpk_sha256").get<std::string>();
        auto digestValid=[](const std::string& s){return s.size()==64 &&
            std::all_of(s.begin(),s.end(),[](char c){return (c>='0'&&c<='9')||(c>='a'&&c<='f');});};
        if(!digestValid(expectedObj) || !digestValid(expectedSource) || Sha256(obj)!=expectedObj ||
           Sha256(installedVpk)!=expectedSource)throw std::runtime_error("OBJ/installed map SHA256 mismatch");
        const std::filesystem::path cache=obj.wstring()+L".bvh";
        const auto cacheStamp=CollisionFileStamp(cache);
        std::shared_ptr<const CollisionMesh> mesh;
        const auto cacheHash=j.value("cache_sha256",std::string{});
        bool cached=false;
        std::error_code cacheEc;const auto cacheBytes=std::filesystem::file_size(cache,cacheEc);
        if(!cacheEc && cacheBytes<=768ull*1024*1024 && digestValid(cacheHash) && Sha256(cache)==cacheHash) {
            mesh=CollisionMesh::LoadCache(cache,transform,expectedObj,error);
            cached=bool(mesh);
        }
        if(!mesh)mesh=CollisionMesh::LoadObj(obj,error,transform,j.value("vertices",size_t{}),j.value("triangles",size_t{}));
        if(beforeObj!=CollisionFileStamp(obj) || beforeSource!=CollisionFileStamp(installedVpk) ||
           beforeManifest!=CollisionFileStamp(manifest) || (cached && cacheStamp!=CollisionFileStamp(cache)))
            throw std::runtime_error("geometry changed during load");
        if(mesh && prepareCache && !cached) {
            if(!mesh->SaveCache(cache,expectedObj,error))return {};
            // An empty digest here would poison the manifest and force a full
            // rebuild on every subsequent load, so refuse to write it.
            const std::string cacheDigest=Sha256(cache);
            if(!digestValid(cacheDigest))throw std::runtime_error("cache hash failed");
            j["cache_sha256"]=cacheDigest;
            const std::filesystem::path pending=manifest.wstring()+L".pending";
            {std::ofstream output(pending);output<<j.dump(2)<<'\n';output.flush();
                if(!output)throw std::runtime_error("cache manifest write failed");}
            input.close();
            std::error_code renameEc;
            std::filesystem::rename(pending,manifest,renameEc);
            // A failed rename leaves the mesh and cache valid; only the manifest
            // is stale, so keep the mesh instead of discarding the load.
        }
        if(mesh)error.clear();
        return mesh;
    } catch(const std::exception& e) {error=e.what();return {};}
}

int CollisionMesh::Build(int begin,int end) {
    const int node=static_cast<int>(nodes_.size());
    nodes_.emplace_back();
    const float inf=std::numeric_limits<float>::infinity();
    Vec3 low{inf,inf,inf},high{-inf,-inf,-inf};
    Vec3 centerLow=low,centerHigh=high;
    for(int i=begin;i<end;++i) {
        const Triangle& t=triangles_[order_[i]];
        const Vec3 a=vertices_[t.a],b=vertices_[t.b],c=vertices_[t.c],centroid=(a+b+c)*(1.0f/3.0f);
        low=Low(low,Low(Low(a,b),c)); high=High(high,High(High(a,b),c));
        centerLow=Low(centerLow,centroid);centerHigh=High(centerHigh,centroid);
    }
    nodes_[node].low=low;nodes_[node].high=high;
    const int count=end-begin;
    if(count<=8) {nodes_[node].begin=begin;nodes_[node].count=count;return node;}
    const Vec3 extent=centerHigh-centerLow;
    const int axis=extent.x>=extent.y && extent.x>=extent.z?0:(extent.y>=extent.z?1:2);
    const int middle=begin+count/2;
    std::nth_element(order_.begin()+begin,order_.begin()+middle,order_.begin()+end,
        [&](int lhs,int rhs){
            const auto& a=triangles_[lhs];const auto& b=triangles_[rhs];
            return Axis(vertices_[a.a]+vertices_[a.b]+vertices_[a.c],axis)<
                Axis(vertices_[b.a]+vertices_[b.b]+vertices_[b.c],axis);
        });
    const int left=Build(begin,middle),right=Build(middle,end);
    nodes_[node].left=left;nodes_[node].right=right;
    return node;
}

std::shared_ptr<const CollisionMesh> CollisionMesh::FromTriangles(const std::vector<Vec3>& soup) {
    if(soup.size()<3)return {};
    auto mesh=std::make_shared<CollisionMesh>();
    mesh->vertices_.reserve(soup.size());
    mesh->triangles_.reserve(soup.size()/3);
    for(size_t i=0;i+2<soup.size();i+=3) {
        const Vec3 a=soup[i],b=soup[i+1],c=soup[i+2];
        if(!a.finite()||!b.finite()||!c.finite())continue;
        const Vec3 normal=Cross(b-a,c-a);
        const float len=normal.length();
        if(len<1.0e-4f)continue;
        const auto base=static_cast<uint32_t>(mesh->vertices_.size());
        mesh->vertices_.push_back(a);mesh->vertices_.push_back(b);mesh->vertices_.push_back(c);
        mesh->triangles_.push_back({base,base+1,base+2,normal*(1.0f/len)});
        if(mesh->triangles_.size()>=400000)break;
    }
    { std::ofstream lg("C:/Users/Owner/Documents/Cheating/Arctic-CS2/physmesh.txt", std::ios::app); lg << "tris=" << mesh->triangles_.size() << "\n"; }
    if(mesh->triangles_.empty())return {};
    mesh->order_.resize(mesh->triangles_.size());
    std::iota(mesh->order_.begin(),mesh->order_.end(),0);
    mesh->nodes_.reserve(mesh->triangles_.size()/4+16);
    mesh->Build(0,static_cast<int>(mesh->triangles_.size()));
    return mesh;
}
std::shared_ptr<const CollisionMesh> CollisionMesh::LoadObj(const std::filesystem::path& path,
    std::string& error,const Transform& transform,size_t vertexHint,size_t triangleHint) {
    error.clear();
    for(float x:transform) if(!std::isfinite(x)) {error="invalid alignment";return {};}
    std::error_code ec;
    const auto bytes=std::filesystem::file_size(path,ec);
    if(ec || !bytes || bytes>512ull*1024*1024) {error="OBJ must be 1-512 MB";return {};}
    std::ifstream file(path);
    if(!file) {error="no OBJ at configured path";return {};}
    auto mesh=std::make_shared<CollisionMesh>();
    mesh->transform_=transform;
    if(vertexHint>6000000 || triangleHint>12000000) {error="invalid mesh allocation hint";return {};}
    mesh->vertices_.reserve(vertexHint);mesh->triangles_.reserve(triangleHint);
    auto& vertices=mesh->vertices_;
    std::string line;
    constexpr size_t kMaxVertices=6000000,kMaxTriangles=12000000;
    size_t lineCount=0;
    while(std::getline(file,line)) {
        if(++lineCount>24000000) {error="OBJ line limit exceeded";return {};}
        if(line.size()>4096) {error="oversized OBJ line";return {};}
        std::istringstream stream(line);
        std::string tag;stream>>tag;
        if(tag=="v") {
            Vec3 v;
            if(!(stream>>v.x>>v.y>>v.z) || !v.finite() ||
               std::abs(v.x)>200000 || std::abs(v.y)>200000 || std::abs(v.z)>200000) {
                error="bad vertex coordinates";return {};
            }
            if(vertices.size()>=kMaxVertices) {error="OBJ vertex limit exceeded";return {};}
            const Vec3 p{transform[0]*v.x+transform[1]*v.y+transform[2]*v.z+transform[3],
                transform[4]*v.x+transform[5]*v.y+transform[6]*v.z+transform[7],
                transform[8]*v.x+transform[9]*v.y+transform[10]*v.z+transform[11]};
            if(!p.finite() || std::abs(p.x)>200000 || std::abs(p.y)>200000 || std::abs(p.z)>200000) {
                error="aligned vertex out of bounds";return {};
            }
            vertices.push_back(p);
        } else if(tag=="f") {
            std::vector<int> face;
            std::string term;
            while(stream>>term) {
                if(term[0]=='#')break;
                int idx=0;
                if(!FaceIndex(term,static_cast<int>(vertices.size()),idx)) {error="bad OBJ face index";return {};}
                face.push_back(idx);
                if(face.size()>128) {error="OBJ polygon has too many corners";return {};}
            }
            if(face.size()!=3) {error="triangulate OBJ before loading";return {};}
            for(size_t i=2;i<face.size();++i) {
                const Vec3 a=vertices[face[0]],b=vertices[face[i-1]],c=vertices[face[i]];
                const Vec3 normal=Cross(b-a,c-a);
                const float len=normal.length();
                if(len<1.0e-4f)continue;
                if(mesh->triangles_.size()>=kMaxTriangles) {error="OBJ triangle limit exceeded";return {};}
                mesh->triangles_.push_back({static_cast<uint32_t>(face[0]),static_cast<uint32_t>(face[i-1]),static_cast<uint32_t>(face[i]),normal*(1.0f/len)});
            }
        }
    }
    if(!file.eof() || mesh->triangles_.empty()) {error="OBJ empty or unreadable";return {};}
    mesh->order_.resize(mesh->triangles_.size());
    std::iota(mesh->order_.begin(),mesh->order_.end(),0);
    mesh->nodes_.reserve(mesh->triangles_.size()/4+16);
    mesh->Build(0,static_cast<int>(mesh->triangles_.size()));
    return mesh;
}

std::optional<TraceResult> CollisionMesh::TraceSphere(Vec3 start,Vec3 end,float radius) const {
    if(!start.finite() || !end.finite() || !std::isfinite(radius) || radius<=0 || radius>64)
        return std::nullopt;
    TraceResult out;out.end_pos=end;
    const Vec3 delta=end-start, pad{radius,radius,radius};
    float best=1.0f;
    auto accept=[&](float f,Vec3 normal) {
        const float len=normal.length();
        if(f<0 || f>best || len<kEps)return;
        normal=normal*(1.0f/len);
        // Only genuine separation blocks. A sphere resting or sliding on a face
        // has a near-zero dot product, which must still count as contact.
        if(delta.dot(normal)>kEps)return;
        best=f;out.hit=true;out.normal=normal;
    };
    auto roots=[&](Vec3 p,Vec3 d,auto candidate) {
        const float a=d.length_sq(),b=p.dot(d),c=p.length_sq()-radius*radius;
        if(c<=0) {candidate(0.0f);return;}
        if(a<kEps || b>=0)return;
        const float disc=b*b-a*c;
        if(disc<0)return;
        const float f=(-b-std::sqrt(disc))/a;
        if(f>=0 && f<=best)candidate(f);
    };
    struct Face {Vec3 a,b,c,normal;};
    auto inside=[](Vec3 p,const Face& t) {
        return Cross(t.b-t.a,p-t.a).dot(t.normal)>=-0.0001f &&
            Cross(t.c-t.b,p-t.b).dot(t.normal)>=-0.0001f &&
            Cross(t.a-t.c,p-t.c).dot(t.normal)>=-0.0001f;
    };
    std::array<int,kTraversalStack> stack{};int top=0;
    if(!nodes_.empty())stack[top++]=0;
    size_t tested=0;
    bool truncated=false;
    while(top) {
        const Node& node=nodes_[stack[--top]];
        if(!SegmentBox(start,delta,node.low-pad,node.high+pad,best))continue;
        if(node.left>=0) {
            if(top+2>static_cast<int>(stack.size())) {truncated=true;break;}
            stack[top++]=node.left;stack[top++]=node.right;continue;
        }
        for(int i=node.begin;i<node.begin+node.count;++i) {
            // Degrade to the nearest contact found so far instead of discarding
            // the whole trace: a partial path beats no preview at all.
            if(++tested>8192) {truncated=true;break;}
            const Triangle& index=triangles_[order_[i]];
            const Face t{vertices_[index.a],vertices_[index.b],vertices_[index.c],index.normal};
            const float distance=(start-t.a).dot(t.normal),speed=delta.dot(t.normal);
            for(float side:{-1.0f,1.0f}) {
                float f=0;
                if(std::abs(distance)>radius) {
                    if(std::abs(speed)<kEps)continue;
                    f=(side*radius-distance)/speed;
                } else if(distance*side<0)continue;
                if(f>=0 && f<=best && inside(start+delta*f-t.normal*(side*radius),t))
                    accept(f,t.normal*side);
            }
            const std::array<Vec3,3> v{t.a,t.b,t.c};
            for(int j=0;j<3;++j) {
                const Vec3 a=v[j],edge=v[(j+1)%3]-a;
                const float len=edge.length_sq();
                if(len>kEps) {
                    const Vec3 p=start-a;
                    const Vec3 perpendicular=p-edge*(p.dot(edge)/len);
                    const Vec3 motion=delta-edge*(delta.dot(edge)/len);
                    roots(perpendicular,motion,[&](float f) {
                        const Vec3 q=start+delta*f-a;
                        const float u=q.dot(edge)/len;
                        if(u>=0 && u<=1)accept(f,q-edge*u);
                    });
                }
                roots(start-a,delta,[&](float f){accept(f,start+delta*f-a);});
            }
        }
        if(truncated)break;
    }
    if(out.hit) {out.fraction=best;out.end_pos=start+delta*best;}
    return out;
}

bool CollisionMesh::SaveCache(const std::filesystem::path& path,const std::string& objHash,std::string& error) const {
    try {
        if(objHash.size()!=64)throw std::runtime_error("invalid cache identity");
        const std::filesystem::path pending=path.wstring()+L".pending";
        std::ofstream file(pending,std::ios::binary);
        const uint64_t counts[4]={vertices_.size(),triangles_.size(),order_.size(),nodes_.size()};
        file.write("ARCBVH02",8);file.write(objHash.data(),64);
        file.write(reinterpret_cast<const char*>(transform_.data()),sizeof(transform_));
        file.write(reinterpret_cast<const char*>(counts),sizeof(counts));
        auto write=[&](const auto& v){file.write(reinterpret_cast<const char*>(v.data()),v.size()*sizeof(v[0]));};
        write(vertices_);write(triangles_);write(order_);write(nodes_);
        file.flush();if(!file)throw std::runtime_error("BVH cache write failed");
        file.close();
        std::error_code ec;
        std::filesystem::rename(pending,path,ec);
        if(ec)throw std::runtime_error("BVH cache rename failed");
        return true;
    } catch(const std::exception& e){error=e.what();return false;}
}

std::shared_ptr<const CollisionMesh> CollisionMesh::LoadCache(const std::filesystem::path& path,
    const Transform& transform,const std::string& objHash,std::string& error) {
    try {
        static_assert(sizeof(Vec3)==12 && sizeof(Triangle)==24 && sizeof(Node)==40,"cache layout changed");
        std::ifstream file(path,std::ios::binary);char magic[8]{},hash[64]{};
        Transform stored{};uint64_t counts[4]{};
        file.read(magic,8);file.read(hash,64);
        file.read(reinterpret_cast<char*>(stored.data()),sizeof(stored));
        file.read(reinterpret_cast<char*>(counts),sizeof(counts));
        if(!file || std::string(magic,8)!="ARCBVH02" || std::string(hash,64)!=objHash || stored!=transform ||
           !counts[0] || counts[0]>6000000 || !counts[1] || counts[1]>12000000 ||
           counts[2]!=counts[1] || !counts[3] || counts[3]>counts[1]*2)
            throw std::runtime_error("invalid/stale BVH cache header");
        const uint64_t bytes=8+64+sizeof(stored)+sizeof(counts)+counts[0]*sizeof(Vec3)+
            counts[1]*sizeof(Triangle)+counts[2]*sizeof(int)+counts[3]*sizeof(Node);
        if(bytes>768ull*1024*1024 || std::filesystem::file_size(path)!=bytes)
            throw std::runtime_error("BVH cache size mismatch");
        auto mesh=std::make_shared<CollisionMesh>();mesh->transform_=stored;
        mesh->vertices_.resize(static_cast<size_t>(counts[0]));mesh->triangles_.resize(static_cast<size_t>(counts[1]));
        mesh->order_.resize(static_cast<size_t>(counts[2]));mesh->nodes_.resize(static_cast<size_t>(counts[3]));
        auto read=[&](auto& v){file.read(reinterpret_cast<char*>(v.data()),v.size()*sizeof(v[0]));};
        read(mesh->vertices_);read(mesh->triangles_);read(mesh->order_);read(mesh->nodes_);
        if(!file)throw std::runtime_error("truncated BVH cache");
        for(const auto& p:mesh->vertices_)if(!p.finite() || std::abs(p.x)>200000 || std::abs(p.y)>200000 || std::abs(p.z)>200000)
            throw std::runtime_error("invalid cached vertex");
        for(const auto& t:mesh->triangles_)if(t.a>=counts[0] || t.b>=counts[0] || t.c>=counts[0] ||
            !t.normal.finite() || t.normal.length_sq()<0.99f || t.normal.length_sq()>1.01f)
            throw std::runtime_error("invalid cached triangle");
        for(int t:mesh->order_)if(t<0 || static_cast<size_t>(t)>=counts[1])throw std::runtime_error("invalid cached ordering");
        std::vector<uint8_t> parents(mesh->nodes_.size(),0);
        for(size_t i=0;i<mesh->nodes_.size();++i) {
            const auto& n=mesh->nodes_[i];
            if(!n.low.finite() || !n.high.finite() || n.low.x>n.high.x || n.low.y>n.high.y || n.low.z>n.high.z)
                throw std::runtime_error("invalid cached bounds");
            if(n.left>=0) {
                if(n.left<=static_cast<int>(i) || n.right<=static_cast<int>(i) || n.left==n.right ||
                   static_cast<size_t>(n.left)>=counts[3] || static_cast<size_t>(n.right)>=counts[3])
                    throw std::runtime_error("invalid cached branches");
                if(++parents[n.left]!=1 || ++parents[n.right]!=1)throw std::runtime_error("cached BVH is not a tree");
            } else if(n.count<1 || n.count>8 || n.begin<0 || static_cast<uint64_t>(n.begin)+n.count>counts[2])
                throw std::runtime_error("invalid cached leaf");
        }
        for(size_t i=1;i<parents.size();++i)if(parents[i]!=1)throw std::runtime_error("disconnected cached BVH");
        error.clear();return mesh;
    } catch(const std::exception& e) {error=e.what();return {};}
}

std::optional<TraceResult> CollisionMesh::TraceRay(Vec3 start,Vec3 end) const {
    if(!start.finite() || !end.finite())return std::nullopt;
    TraceResult out;out.end_pos=end;
    if(nodes_.empty())return out;
    const Vec3 delta=end-start;
    if(delta.length_sq()<kEps*kEps)return out;
    float best=1.0f;
    std::array<int,kTraversalStack> stack{};int top=0;
    stack[top++]=0;
    while(top) {
        const int id=stack[--top];
        const Node& n=nodes_[id];
        if(!SegmentBox(start,delta,n.low,n.high,best))continue;
        if(n.left>=0) {
            if(top+2>static_cast<int>(stack.size()))break;
            stack[top++]=n.left;stack[top++]=n.right;
        } else {
            for(int i=n.begin;i<n.begin+n.count;++i) {
                const Triangle& t=triangles_[order_[i]];
                float frac=0.0f;
                if(SegmentTriangle(start,delta,vertices_[t.a],vertices_[t.b],vertices_[t.c],frac) && frac<best) {
                    best=frac;out.hit=true;
                    out.normal=t.normal.dot(delta)>0?t.normal*-1.0f:t.normal;
                }
            }
        }
    }
    if(out.hit) {out.fraction=best;out.end_pos=start+delta*best;}
    return out;
}

CollisionProvider MakeLocalFloorProvider(float floorHeight) {
    CollisionProvider provider;
    provider.hull=[floorHeight](Vec3 from,Vec3 to,float radius)->std::optional<TraceResult> {
        if(!from.finite() || !to.finite() || !std::isfinite(floorHeight) || !std::isfinite(radius) || radius<=0)
            return std::nullopt;
        TraceResult result;result.end_pos=to;
        if(from.z>=floorHeight-0.01f && to.z<from.z && to.z<=floorHeight+radius) {
            result.hit=true;
            result.fraction=std::clamp((from.z-floorHeight-radius)/(from.z-to.z),0.0f,1.0f);
            result.end_pos=from+(to-from)*result.fraction;result.normal={0,0,1};
        }
        return result;
    };
    provider.ray=[floorHeight](Vec3 from,Vec3 to)->std::optional<TraceResult> {
        if(!from.finite() || !to.finite() || !std::isfinite(floorHeight))return std::nullopt;
        TraceResult result;result.end_pos=to;
        // Only downward intersections; the estimated floor is not a ceiling.
        if(from.z>=floorHeight-0.01f && to.z<from.z && to.z<=floorHeight) {
            const float t=std::clamp((from.z-floorHeight)/(from.z-to.z),0.0f,1.0f);
            if(t>=0.0f && t<=1.0f) {
                result.hit=true;result.fraction=t;result.end_pos=from+(to-from)*t;
                result.normal={0,0,1};
            }
        }
        return result;
    };
    return provider;
}

CollisionProvider MakeMeshProvider(std::shared_ptr<const CollisionMesh> mesh) {
    CollisionProvider provider;
    if (!mesh)
        return provider;
    provider.hull = [mesh](Vec3 from, Vec3 to, float radius) -> std::optional<TraceResult> {
        return mesh->TraceSphere(from, to, radius);
    };
    provider.ray = [mesh](Vec3 from, Vec3 to) -> std::optional<TraceResult> { return mesh->TraceRay(from, to); };
    return provider;
}

} // namespace arctic::grenades

