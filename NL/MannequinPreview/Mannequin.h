#pragma once
// Original, procedural display mannequin. World units are approximate metres.
// Y points up, Z towards the viewer. No model assets or external data required.
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace form {
constexpr float pi = 3.14159265f;
struct V {
    float x, y, z;
    V operator+(V v) const { return {x + v.x, y + v.y, z + v.z}; }
    V operator-(V v) const { return {x - v.x, y - v.y, z - v.z}; }
    V operator*(float a) const { return {x * a, y * a, z * a}; }
};
inline V cross(V a, V b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
inline V unit(V v) {
    return v * (1.f / std::sqrt(std::max(1e-10f, v.x * v.x + v.y * v.y + v.z * v.z)));
}
struct Vertex {
    V pos, normal, color;
};
struct Ring {
    float y, w, d, z = 0;
};
enum Motion { Still, Breathe, Stride };
struct View {
    float yaw = -.36f, pitch = .075f, zoom = 1;
    V camera(V p) const {
        float c = std::cos(yaw), s = std::sin(yaw);
        V q = {c * p.x + s * p.z, p.y - .96f, c * p.z - s * p.x};
        float a = std::cos(pitch), b = std::sin(pitch);
        return {q.x, q.y * a - q.z * b, q.z * a + q.y * b};
    }
    // Same transform for draw vertices and label attachment points.
    V clip(V point, float aspect) const {
        V q = camera(point);
        float scale = .87f * zoom;
        return {q.x * scale / aspect, q.y * scale, .5f - .21f * q.z};
    }
};

struct Mannequin {
    std::vector<Vertex> vertices;
    std::vector<unsigned> indices;
    std::array<V, 3> anchors{};
    const V pearl = {.77f, .81f, .87f}, joint = {.115f, .137f, .17f}, glass = {.036f, .054f, .078f};
    const V accent = {1, .015f, .35f}, trim = {.34f, .38f, .45f};
    // Loft elliptical cross-sections on a local axis. Normals follow the profile.
    void loft(V base, V axis, V color, const Ring *rings, int count, float arc = pi, int sides = 28) {
        V up = unit(axis), right = unit(cross(up, {0, 0, 1})), front = cross(right, up);
        unsigned start = (unsigned)vertices.size();
        for (int r = 0; r < count; r++) {
            auto a = rings[std::max(0, r - 1)], b = rings[std::min(count - 1, r + 1)], h = rings[r];
            for (int j = 0; j <= sides; j++) {
                float phi = arc * (2.f * j / sides - 1), s = std::sin(phi), c = std::cos(phi);
                V p = base + up * h.y + right * (h.w * s) + front * (h.z + h.d * c);
                V along =
                    up * (b.y - a.y) + right * ((b.w - a.w) * s) + front * ((b.d - a.d) * c + b.z - a.z);
                V tangent = right * (h.w * c) - front * (h.d * s);
                vertices.push_back({p, unit(cross(tangent, along)), color});
                if (j && r) {
                    unsigned i = start + r * (sides + 1) + j;
                    indices.insert(indices.end(),
                                   {i - sides - 2, i - sides - 1, i, i - sides - 2, i, i - 1});
                }
            }
        }
    }
    void shell(V base, V color, std::initializer_list<Ring> profile, float arc = pi) {
        loft(base, {0, 1, 0}, color, profile.begin(), (int)profile.size(), arc);
    }
    void oval(V center, V radii, V color) {
        Ring rows[13];
        for (int i = 0; i <= 12; i++) {
            float a = pi * (i / 12.f - .5f), k = std::max(.001f, std::cos(a));
            rows[i] = {radii.y * std::sin(a), radii.x * k, radii.z * k};
        }
        loft(center, {0, 1, 0}, color, rows, 13, pi, 20);
    }
    void segment(V low, V high, float w, float top, V color, float depth = 1) {
        V delta = high - low;
        float h = std::sqrt(delta.x * delta.x + delta.y * delta.y + delta.z * delta.z);
        Ring rows[] = {{0, .001f, .001f},
                       {.02f * h, w * .84f, w * depth * .84f},
                       {.10f * h, w, w * depth},
                       {.65f * h, top, top * depth},
                       {.91f * h, top * .94f, top * depth * .94f},
                       {h, top * .76f, top * depth * .76f},
                       {h, .001f, .001f}};
        loft(low, delta, color, rows, 7);
    }
    void build(Motion pose, float t) {
        vertices.clear();
        indices.clear();
        float gait = pose == Stride ? std::sin(3.2f * t) : 0;
        float rise = pose == Breathe ? .009f * std::sin(2.4f * t) : .012f * gait * gait;
        V body = {0, 1.03f + rise, 0}, head = body + V{0, .675f, 0};
        oval({0, 1.01f, 0}, {.171f, .115f, .115f}, joint);
        shell(body, joint, {{-.05f, .14f, .09f}, {.08f, .135f, .095f}, {.29f, .145f, .098f}});
        shell(body, pearl,
              {{-.088f, .105f, .089f}, {-.03f, .171f, .118f}, {.04f, .174f, .12f}, {.066f, .15f, .11f}});
        shell(body, trim, {{.072f, .15f, .102f}, {.088f, .15f, .102f}});
        shell(body, pearl,
              {{.115f, .132f, .099f}, {.126f, .148f, .109f}, {.215f, .16f, .114f}, {.23f, .144f, .10f}});
        shell(body, pearl,
              {{.238f, .145f, .11f},
               {.267f, .17f, .127f},
               {.388f, .207f, .143f},
               {.45f, .212f, .129f},
               {.493f, .186f, .105f},
               {.536f, .089f, .078f},
               {.54f, .062f, .060f}});
        shell(body, joint, {{.53f, .069f, .064f}, {.635f, .066f, .061f}});
        shell(body, accent, {{.544f, .071f, .067f}, {.551f, .071f, .067f}});
        shell(body, joint, {{.38f, .21f, .147f}, {.417f, .216f, .142f}}, .285f);
        shell(body, accent, {{.393f, .215f, .149f}, {.402f, .216f, .148f}}, .176f);
        // Helmet and inset visor.
        shell(head, pearl,
              {{-.128f, .004f, .004f, .043f},
               {-.119f, .057f, .064f, .043f},
               {-.078f, .089f, .099f, .019f},
               {-.014f, .108f, .12f},
               {.057f, .106f, .114f},
               {.091f, .091f, .098f},
               {.122f, .061f, .063f},
               {.134f, .001f, .001f}});
        shell(
            head, glass,
            {{-.063f, .10f, .125f}, {-.034f, .111f, .127f}, {.038f, .113f, .126f}, {.056f, .108f, .118f}},
            1.37f);
        shell(head, accent, {{-.004f, .114f, .129f}, {.005f, .114f, .129f}}, .65f);
        anchors[0] = head + V{.065f, 0, .106f};
        anchors[1] = body + V{-.138f, .392f, .11f};
        for (float sign : {-1.f, 1.f}) {
            float swing = gait * sign;
            oval(head + V{sign * .104f, -.012f, -.014f}, {.017f, .047f, .047f}, trim);
            V shoulder = body + V{sign * .229f, .421f, 0};
            V elbow = shoulder + V{sign * .069f, -.30f + .019f * swing * swing, -.038f - .11f * swing};
            V wrist = elbow + V{sign * .033f, -.254f + .027f * swing * swing, .073f - .10f * swing};
            oval(shoulder, {.084f, .092f, .089f}, joint);
            segment(elbow + (shoulder - elbow) * .115f, shoulder + (elbow - shoulder) * .257f, .056f,
                    .073f, pearl);
            oval(shoulder + V{sign * .019f, .026f, 0}, {.086f, .075f, .098f}, pearl);
            oval(elbow, {.054f, .063f, .055f}, joint);
            segment(wrist + (elbow - wrist) * .07f, elbow + (wrist - elbow) * .14f, .043f, .064f, pearl);
            oval(wrist, {.04f, .045f, .043f}, joint);
            oval(wrist + V{sign * .003f, -.084f, .018f}, {.043f, .087f, .06f}, trim);
            oval(wrist + V{-sign * .031f, -.068f, .062f}, {.021f, .047f, .028f}, joint);
            V hip = {sign * .105f, .961f, 0};
            V knee = {sign * .142f, .54f + .04f * std::max(swing, 0.f), .02f + .145f * swing};
            V foot = {sign * .167f, .108f + .08f * std::max(-swing, 0.f), .24f * swing};
            oval(hip, {.082f, .095f, .098f}, joint);
            segment(knee + (hip - knee) * .116f, hip + (knee - hip) * .045f, .074f, .095f, pearl, 1.14f);
            oval(knee, {.067f, .09f, .071f}, joint);
            oval(knee + V{0, .004f, .057f}, {.059f, .066f, .03f}, trim);
            segment(foot + (knee - foot) * .095f, knee + (foot - knee) * .15f, .047f, .074f, pearl,
                    1.12f);
            oval(foot, {.049f, .055f, .055f}, joint);
            shell(foot, joint,
                  {{-.106f, .065f, .133f, .061f},
                   {-.083f, .071f, .144f, .061f},
                   {-.058f, .071f, .142f, .06f},
                   {-.017f, .061f, .097f, .029f},
                   {.012f, .053f, .06f}});
            shell(foot, trim, {{-.082f, .073f, .146f, .061f}, {-.073f, .073f, .146f, .061f}});
            if (sign > 0)
                anchors[2] = knee + V{.034f, 0, .085f};
        }
    }
};
} // namespace form
