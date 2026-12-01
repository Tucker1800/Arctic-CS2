#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

// Reaction variance, first-shot whiff and re-acquire hold-off for the trigger.
// Mirrors the aimbot humaniser so the two do not disagree about how fast a
// human reacts.
namespace trigger_human {
struct Params {
    float reactionMs = 120.f;
    float spread = .5f;
    float whiff = .06f;
    float reacquireMs = 140.f;
};

struct State {
    bool armed = false, firing = false;
    float delay = 0.f;
    std::uint64_t armedAt = 0, lostAt = 0;
    void Reset() { armed = firing = false; delay = 0.f; armedAt = lostAt = 0; }
};

inline float Rand(std::uint32_t& s) {
    s = s * 1664525u + 1013904223u;
    return float((s >> 8) & 0xFFFFFFu) / 16777215.f;
}

// onTarget: the ray currently resolves to a valid target.
// Returns true on the ticks where the trigger should pull.
inline bool Update(State& st, bool onTarget, std::uint64_t now, const Params& p, std::uint32_t& rng) {
    if (!onTarget) {
        if (st.armed || st.firing) { st.lostAt = now; st.armed = st.firing = false; }
        return false;
    }
    if (!st.armed && !st.firing) {
        if (st.lostAt && now - st.lostAt < std::uint64_t(std::max(0.f, p.reacquireMs)))
            return false;
        st.armed = true;
        st.armedAt = now;
        const float s = std::clamp(p.spread, 0.f, 1.f);
        float d = std::max(0.f, p.reactionMs) * (1.f - .5f * s + s * Rand(rng));
        if (Rand(rng) < std::clamp(p.whiff, 0.f, 1.f))
            d += std::max(0.f, p.reactionMs) * .8f;
        st.delay = d;
        return false;
    }
    if (now - st.armedAt < std::uint64_t(st.delay)) return false;
    st.armed = false;
    st.firing = true;
    return true;
}
} // namespace trigger_human
