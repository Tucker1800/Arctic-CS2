#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

// Adapted from Vesta's bulk bone-cache reader and joint definitions.
// Modified for Arctic's bounded reads. See Licenses/Vesta-Apache-2.0.txt.
namespace skeleton_esp {
struct Vec3 {
    float x{}, y{}, z{};
};
struct Transform {
    Vec3 position;
    float scale;
    float rotation[4];
};
static_assert(sizeof(Transform) == 32);
struct Joint {
    int index;
    const char* name;
};
inline constexpr Joint joints[] = {
    {1, "pelvis"},       {2, "spine_0"},  {4, "spine_2"},      {6, "neck_0"},       {7, "head"},    {9, "arm_upper_L"},
    {10, "arm_lower_L"}, {11, "hand_L"},  {13, "arm_upper_R"}, {14, "arm_lower_R"}, {15, "hand_R"}, {17, "leg_upper_L"},
    {18, "leg_lower_L"}, {19, "ankle_L"}, {20, "leg_upper_R"}, {21, "leg_lower_R"}, {22, "ankle_R"}};
inline constexpr int links[][2] = {{4, 3}, {3, 2},  {2, 1},  {1, 0},   {3, 5},   {5, 6},  {6, 7},   {3, 8},
                                   {8, 9}, {9, 10}, {0, 11}, {11, 12}, {12, 13}, {0, 14}, {14, 15}, {15, 16}};
inline bool Finite(Vec3 p) {
    return std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z);
}
inline float DistanceSq(Vec3 a, Vec3 b) {
    const float x = a.x - b.x, y = a.y - b.y, z = a.z - b.z;
    return x * x + y * y + z * z;
}
struct Pose {
    std::array<Vec3, 17> points{};
    std::array<bool, 17> valid{};
    bool Link(int a, int b) const {
        return a >= 0 && b >= 0 && a < 17 && b < 17 && valid[a] && valid[b] &&
               DistanceSq(points[a], points[b]) > .001f && DistanceSq(points[a], points[b]) < 80.f * 80.f;
    }
};
template <class Reader> Pose Read(std::uintptr_t cache, Vec3 origin, const std::array<int, 17>& indices, Reader read) {
    Pose pose;
    if (!cache || !Finite(origin))
        return pose;
    int count = 0;
    for (const int index : indices)
        if (index >= 0 && index < 128)
            count = std::max(count, index + 1);
    if (!count)
        return pose;
    std::array<Transform, 128> snapshot{};
    // All joints come from one transfer, avoiding a pose assembled across frames.
    if (!read(cache, snapshot.data(), sizeof(Transform) * count))
        return pose;
    for (std::size_t i = 0; i < indices.size(); ++i) {
        const int index = indices[i];
        if (index < 0 || index >= count)
            continue;
        const auto p = snapshot[index].position;
        if (!Finite(p) || DistanceSq(p, origin) > 160.f * 160.f)
            continue;
        pose.points[i] = p;
        pose.valid[i] = true;
    }
    // Do not render a zeroed, collapsed or unrelated cache as a skeleton.
    if (!pose.valid[0] || !pose.valid[4] || DistanceSq(pose.points[0], pose.points[4]) < 8.f * 8.f)
        return {};
    return pose;
}
inline Vec3 ViewEnd(Vec3 head, float pitch, float yaw, float length) {
    constexpr float rad = .0174532925199433f;
    const float p = pitch * rad, y = yaw * rad;
    return {head.x + std::cos(p) * std::cos(y) * length, head.y + std::cos(p) * std::sin(y) * length,
            head.z - std::sin(p) * length};
}
} // namespace skeleton_esp
