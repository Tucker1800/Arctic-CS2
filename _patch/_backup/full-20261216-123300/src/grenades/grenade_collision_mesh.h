#pragma once
// Offline triangle-mesh collision. No pattern scanning or game-engine function calls.
#include "grenade_prediction.h"
#include <array>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace arctic::grenades {

// OBJ vertices must be expressed in the same world coordinates / units as CS2.
// OBJ export is an approximation of collision; it may contain decorative geometry.
class CollisionMesh {
public:
    // Row-major affine transform: exported coordinates -> Source world units.
    using Transform = std::array<float,12>;
    static constexpr Transform Identity{1,0,0,0, 0,1,0,0, 0,0,1,0};
    // Build directly from a flat triangle soup (three vertices per face).
    static std::shared_ptr<const CollisionMesh> FromTriangles(const std::vector<Vec3>& soup);
    static std::shared_ptr<const CollisionMesh> LoadObj(const std::filesystem::path& path,
                                                         std::string& error,
                                                         const Transform& transform = Identity,
                                                         size_t vertexHint=0,size_t triangleHint=0);
    bool SaveCache(const std::filesystem::path& path,const std::string& objHash,std::string& error) const;
    static std::shared_ptr<const CollisionMesh> LoadCache(const std::filesystem::path& path,
        const Transform& transform,const std::string& objHash,std::string& error);
    std::optional<TraceResult> TraceRay(Vec3 start, Vec3 end) const;
    // Continuous sphere vs faces, edges and vertices (not five sample rays).
    std::optional<TraceResult> TraceSphere(Vec3 start, Vec3 end, float radius) const;
    size_t TriangleCount() const { return triangles_.size(); }
    std::array<Vec3,2> Bounds() const { return nodes_.empty()?std::array<Vec3,2>{}:std::array<Vec3,2>{nodes_[0].low,nodes_[0].high}; }
private:
    struct Triangle { uint32_t a,b,c; Vec3 normal; };
    struct Node { Vec3 low{},high{}; int left=-1,right=-1,begin=0,count=0; };
    std::vector<Triangle> triangles_;
    std::vector<Vec3> vertices_;
    std::vector<int> order_;
    std::vector<Node> nodes_;
    Transform transform_=Identity;
    int Build(int begin,int end);
};

// Deliberately labelled as an approximation. Floor height uses local player origin.
CollisionProvider MakeLocalFloorProvider(float floorHeight);

// ARCTIC-GRENADE-FIX: mesh-backed and auto (map-or-floor) providers.
CollisionProvider MakeAutoProvider(float floorHeight, std::string* error = nullptr);
// Wraps a real triangle mesh as a trace provider: hull -> TraceSphere, ray -> TraceRay.
CollisionProvider MakeMeshProvider(std::shared_ptr<const CollisionMesh> mesh);

// Requires an adjacent .obj.json manifest, matching map + SHA256 of OBJ and
// installed VPK, plus an explicit world alignment. Never trusts a bare OBJ.
std::shared_ptr<const CollisionMesh> LoadVerifiedMapObj(const std::filesystem::path& obj,
    const std::filesystem::path& installedVpk,const std::string& map,std::string& error,bool prepareCache=false);
std::string CollisionFileStamp(const std::filesystem::path& path);
bool SafeMapName(const std::string& map);
bool LocalGeometryPath(const std::filesystem::path& path);

} // namespace arctic::grenades

