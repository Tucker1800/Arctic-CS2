#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>

// Portable targeting math and activation state. No process or input access.
namespace aim_core {
    struct Vec3 { float x = 0, y = 0, z = 0; };
    struct Angles { float pitch = 0, yaw = 0; };

    constexpr float kDeg = 57.2957795131f;
    constexpr float kRad = 0.0174532925f;

    inline bool Finite(Vec3 p) { return std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z); }
    inline float Wrap(float d) { return std::remainder(d, 360.f); }
    inline float ClampPitch(float p) { return std::clamp(p, -89.f, 89.f); }
    inline Angles ClampAngles(Angles a) { return { ClampPitch(a.pitch), Wrap(a.yaw) }; }

    inline Vec3 Forward(Angles a) {
        const float p = a.pitch * kRad, y = a.yaw * kRad, cp = std::cos(p);
        return { cp * std::cos(y), cp * std::sin(y), -std::sin(p) };
    }

    inline bool LookAt(Vec3 eye, Vec3 target, Angles& out) {
        if (!Finite(eye) || !Finite(target)) return false;
        const float x = target.x - eye.x, y = target.y - eye.y, z = target.z - eye.z;
        const float flat = std::hypot(x, y);
        if (!std::isfinite(flat) || std::hypot(flat, z) < .01f) return false;
        out = { std::clamp(-std::atan2(z, flat) * kDeg, -89.f, 89.f), Wrap(std::atan2(y, x) * kDeg) };
        return std::isfinite(out.pitch) && std::isfinite(out.yaw);
    }

    // True spherical separation. The flat hypot(pitch, yaw) version understates
    // error near the poles and makes the cone lopsided.
    inline float AngularError(Angles a, Angles b) {
        const Vec3 f = Forward(a), g = Forward(b);
        const float dot = std::clamp(f.x * g.x + f.y * g.y + f.z * g.z, -1.f, 1.f);
        const Vec3 c{f.y * g.z - f.z * g.y, f.z * g.x - f.x * g.z, f.x * g.y - f.y * g.x};
        return std::atan2(std::sqrt(c.x * c.x + c.y * c.y + c.z * c.z), dot) * kDeg;
    }
    inline float Error(Angles from, Angles to) { return AngularError(from, to); }
    inline bool WithinCone(Angles from, Angles to, float radius) { return AngularError(from, to) < radius; }

    // Angular diameter of a sphere of `radius` at `target`. Bigger = easier.
    inline float AngularSize(Vec3 eye, Vec3 target, float radius) {
        const float d = std::hypot(std::hypot(target.x - eye.x, target.y - eye.y), target.z - eye.z);
        if (!std::isfinite(d) || d <= radius) return 180.f;
        return 2.f * std::atan2(radius, d) * kDeg;
    }

    // Lead a moving target. Feed this the shot latency plus part of the reaction
    // window, then scale it: perfect lead looks robotic.
    inline bool Lead(Vec3 eye, Vec3 target, Vec3 vel, float seconds, Angles& out) {
        const Vec3 p{ target.x + vel.x * seconds, target.y + vel.y * seconds, target.z + vel.z * seconds };
        return LookAt(eye, p, out);
    }


    // ---------------------------------------------------------------- rng
    // Same seed => same humanisation, reproducible per target.
    // Smooth per-tick velocity before feeding Lead; raw per-tick samples spike.
    struct VelFilter {
        Vec3 vel{};
        void Update(Vec3 measured, float dt) {
            const float a = 1.f - std::exp(-12.f * dt);
            vel.x += (measured.x - vel.x) * a;
            vel.y += (measured.y - vel.y) * a;
            vel.z += (measured.z - vel.z) * a;
        }
    };

    struct Rng {
        std::uint64_t state;
        explicit Rng(std::uint64_t seed = 0x9E3779B97F4A7C15ull) : state(seed ? seed : 1ull) {}
        std::uint64_t Next() {
            std::uint64_t x = state;
            x ^= x >> 12; x ^= x << 25; x ^= x >> 27;
            state = x;
            return x * 0x2545F4914F6CDD1Dull;
        }
        float Unit() { return float((Next() >> 40) & 0xFFFFFFu) * (1.f / 16777215.f); }
        float Range(float a, float b) { return a + (b - a) * Unit(); }
        float Bell() { return (Unit() + Unit() + Unit()) * 0.6666667f - 1.f; }
        void Reseed(std::uint64_t seed) { state = seed ? seed : 1ull; }
    };

    // ------------------------------------------------------------ motion
    // Minimum-jerk reach: the standard model of human limb transport. Position
    // and its derivative; the derivative is the bell-shaped velocity profile.
    inline float MinJerkPos(float t) { return t*t*t*(10.f - 15.f*t + 6.f*t*t); }
    inline float MinJerkVel(float t) { const float u = 1.f - t; return 30.f*t*t*u*u; } // peak 1.875 at t=.5

    // Two-octave physiological tremor plus slow postural sway. Not a sine bank:
    // summed fixed sines phase-lock and read as a buzz.
    struct Hand {
        float slow = 0, fast = 0, drift = 0;
        void Step(float dt, Rng& r) {
            slow += (r.Bell() - slow) * std::min(1.f, 59.7f * dt);   // ~9.5 Hz
            fast += (r.Bell() - fast) * std::min(1.f, 106.8f * dt);  // ~17 Hz
            drift += (r.Bell() - drift) * std::min(1.f, 3.46f * dt); // ~0.55 Hz
        }
        float Sample() const { return slow * 0.62f + fast * 0.34f + drift * 1.15f; }
    };

    // ------------------------------------------------------------ legacy lerp
    inline Angles Smooth(Angles from, Angles to, float amount, float seconds) {
        const float a = amount <= 1.f ? 1.f
            : 1.f - std::exp(-60.f * std::clamp(seconds, 0.f, .05f) / std::clamp(amount, 1.f, 10.f));
        return { ClampPitch(from.pitch + (to.pitch - from.pitch) * a),
                 Wrap(from.yaw + Wrap(to.yaw - from.yaw) * a) };
    }


    // --------------------------------------------------------- recoil, lagged
    struct RecoilState {
        Angles cur{};
        void Update(Angles punch, float dt, float strength) {
            const float k = 1.f - std::exp(-16.f * std::clamp(dt, 0.f, .05f));
            const float s = std::clamp(strength, 0.f, 200.f) * .01f;
            cur.pitch += (punch.pitch * s - cur.pitch) * k;
            cur.yaw += (punch.yaw * s - cur.yaw) * k;
        }
        Angles Apply(Angles t) const { return { ClampPitch(t.pitch - cur.pitch), Wrap(t.yaw - cur.yaw) }; }
        void Reset() { cur = {}; }
    };

    inline Angles CompensateRecoil(Angles target, Angles punch, float horizontal, float vertical) {
        return { ClampPitch(target.pitch - punch.pitch * .02f * vertical),
                 Wrap(target.yaw - punch.yaw * .02f * horizontal) };
    }

    inline bool TeamAllowed(bool players, bool enemiesOnly, bool includeTeam, int local, int target) {
        return players && (local == 2 || local == 3) && (target == 2 || target == 3) &&
            (target != local || (includeTeam && !enemiesOnly));
    }

    // ------------------------------------------------------------- selection
    // Scores by angular error, discounted by angular size so a nearer, bigger
    // target wins a near-tie. Lock is kept until a challenger beats it by
    // `margin`, so two close targets cannot flicker.
    struct Selection {
        float radius, bestScore, margin, lockedScore;
        float occlusionPenalty = 4.f;
        std::uint64_t locked = 0, chosen = 0;
        Selection(float coneRadius, std::uint64_t lock = 0, float switchMargin = 1.5f)
            : radius(coneRadius), bestScore(coneRadius), margin(std::max(0.f, switchMargin)),
              lockedScore(coneRadius), locked(lock) {}

        bool Consider(std::uint64_t identity, float error, float sizeDeg, bool occluded = false) {
            if (!identity || !std::isfinite(error) || error < 0.f || error >= radius) return false;
            const float score = error - std::clamp(sizeDeg, 0.f, 8.f) * 0.30f
                + (occluded ? occlusionPenalty : 0.f);
            if (identity == locked) {
                lockedScore = score;
                if (chosen == locked || score <= bestScore + margin) {
                    chosen = locked;
                    bestScore = score;
                    return true;
                }
                return false;
            }
            if (score + (lockedScore < radius ? margin : 0.f) < bestScore) {
                chosen = identity;
                bestScore = score;
                return true;
            }
            return false;
        }
        bool Consider(std::uint64_t identity, float error) { return Consider(identity, error, 0.f); }
    };

    // ------------------------------------------------------------------ gate
    struct Gate {
        bool down = false, latched = false;
        int previousMode = -1;
        std::uint64_t target = 0, since = 0, jitterMs = 0, reacquireAt = 0;
        Rng reacquireRng{ 0xD1CEB0BAull };
        void ClearTarget() { target = since = 0; }
        void Reset(bool held = false) { down = held; latched = false; previousMode = -1; ClearTarget(); }
        bool Active(bool allowed, bool held, int mode) {
            if (!allowed || (mode != 0 && mode != 1)) { Reset(held); return false; }
            if (previousMode != mode) { latched = false; ClearTarget(); previousMode = mode; }
            if (mode == 1 && held && !down) latched = !latched;
            down = held;
            const bool active = mode == 0 ? held : latched;
            if (!active) ClearTarget();
            return active;
        }
        // Brief human re-acquisition pause after the locked target is lost.
        void OnTargetLost(std::uint64_t now) {
            ClearTarget();
            reacquireAt = now + 90 + (reacquireRng.Next() % 180); // 90-270 ms
        }

        bool Ready(std::uint64_t identity, std::uint64_t now, int delayMs) {
            if (!identity) { ClearTarget(); return false; }
            if (now < reacquireAt) return false;
            if (target != identity || now < since) { target = identity; since = now; jitterMs = 40 + (identity * 0x9E3779B97F4A7C15ull >> 33) % 160; }
            return now - since >= std::uint64_t(std::clamp(delayMs, 0, 500)) + jitterMs;
        }
    };

    // ------------------------------------------------------------- humaniser
    struct HumanParams {
        float strength = 55.f;      // 0 = raw snap, 100 = very loose
        float maxSpeed = 900.f;     // deg/s ballistic ceiling
        float reactionMs = 85.f;    // base acquisition delay
        float reactionSpread = 0.5f;
        float overshoot = 0.22f;    // fraction of error passed beyond the target
        float whiff = 0.08f;        // chance of a short first flick instead
        float tremor = 0.30f;       // deg at strength 100; a floor remains at 0
        float deadzone = 0.15f;     // deg
        float pitchScale = 0.82f;   // pitch is slower and looser than yaw
        float settle = 0.55f;       // corrective damping
        float leadScale = 0.75f;    // fraction of true lead to apply
        float latencyMs = 18.f;     // shot/network latency fed to the lead
        float fittsA = 0.055f;      // movement-time intercept, seconds
        float fittsB = 0.105f;      // movement-time slope per bit, seconds
    };

    // React -> flick -> converge -> track -> return. The flick is a committed
    // minimum-jerk reach whose endpoint re-attaches to the live target over its
    // last third, so it stays fast without dead-reckoning into empty air.
    struct Humanizer {
        enum Phase : int { Idle, React, Flick, Converge, Track, Return };

        Phase phase = Idle;
        Angles base{}, flickGoal{}, home{}, returnStart{};
        float elapsed = 0, startErr = 0, reactMs = 0, flickT = 0.14f;
        float overFrac = 0, speedScale = 1, dead = 0.15f, jitter = 1, leadScale = 1;
        float velYaw = 0, velPitch = 0;
        float microYaw = 0, microPitch = 0, microTimer = 0, returnMs = 0;
        Rng rng{ 0xC0FFEEull };
        Hand hand{};

        void Reseed(std::uint64_t seed) { rng.Reseed(seed); }

        void Shift(float dy, float dp) {
            base        = { ClampPitch(base.pitch + dp),        Wrap(base.yaw + dy) };
            flickGoal   = { ClampPitch(flickGoal.pitch + dp),   Wrap(flickGoal.yaw + dy) };
            home        = { ClampPitch(home.pitch + dp),        Wrap(home.yaw + dy) };
            returnStart = { ClampPitch(returnStart.pitch + dp), Wrap(returnStart.yaw + dy) };
        }

        void Release() {
            if (phase == Return) return;
            returnStart = base;
            if (phase == Idle) home = base;
            returnMs = rng.Range(110.f, 240.f);
            velYaw = velPitch = 0;
            phase = Return;
            elapsed = 0;
            overFrac = 0;
        }

        // Call when the caller writes the view itself so the two do not fight.
        void Resync(Angles cur) {
            Shift(Wrap(cur.yaw - base.yaw), cur.pitch - base.pitch);
            velYaw = velPitch = 0;
        }

        void Acquire(Angles cur, const HumanParams& p) {
            base = flickGoal = home = returnStart = cur;
            phase = React;
            elapsed = 0;
            overFrac = 0;
            velYaw = velPitch = 0;
            microYaw = microPitch = 0;
            microTimer = 0;
            const float spread = std::clamp(p.reactionSpread, 0.f, 1.f);
            reactMs = std::max(0.f, p.reactionMs) * rng.Range(1.f - .45f * spread, 1.f + .75f * spread);
            speedScale = rng.Range(0.88f, 1.16f);
            dead = std::max(0.02f, p.deadzone) * rng.Range(0.6f, 1.5f);
            jitter = rng.Range(0.6f, 1.4f);
            leadScale = std::clamp(p.leadScale, 0.f, 1.5f) * rng.Range(0.75f, 1.15f);
        }

        // `goal` must already carry lead. Use UpdateTo when you have the target.
        Angles Update(Angles cur, Angles goal, float sizeDeg, float dt, const HumanParams& p) {
            if (!std::isfinite(goal.pitch) || !std::isfinite(goal.yaw)) return cur;
            dt = std::clamp(dt, 0.f, 0.05f);
            const float s = std::clamp(p.strength, 0.f, 100.f) * .01f;
            if (s <= 0.f) { base = goal; phase = Track; return goal; }

            if (phase == Idle) Acquire(cur, p);
            else if (phase != React && phase != Flick && AngularError(base, cur) > 6.f) Resync(cur);

            elapsed += dt;
            hand.Step(dt, rng);

            const float ey = Wrap(goal.yaw - base.yaw);
            const float ep = goal.pitch - base.pitch;
            const float err = std::hypot(ey, ep);

            switch (phase) {
            case React:
                if (elapsed * 1000.f >= reactMs) {
                    phase = Flick;
                    elapsed = 0;
                    startErr = err;
                    // Fitts: time scales with log(distance / width).
                    const float W = std::clamp(sizeDeg, 0.3f, 12.f);
                    flickT = std::clamp(p.fittsA + p.fittsB *
                        std::log2(2.f * std::max(err, 0.05f) / W + 1.f), 0.07f, 0.40f);
                    overFrac = rng.Unit() < std::clamp(p.whiff, 0.f, 1.f)
                        ? -rng.Range(0.12f, 0.38f)
                        : std::max(0.f, p.overshoot) * rng.Range(0.3f, 1.4f);
                    flickGoal = { ClampPitch(base.pitch + ep * (1.f + overFrac)),
                                  Wrap(base.yaw + ey * (1.f + overFrac)) };
                }
                break;
            case Flick:
                if (elapsed >= flickT || err <= dead) { phase = Converge; velYaw = velPitch = 0; }
                break;
            case Converge:
                if (err <= dead && std::hypot(velYaw, velPitch) < 12.f) phase = Track;
                break;
            case Track:
                if (err > dead * 2.5f) { phase = Converge; velYaw = velPitch = 0; }
                break;
            case Return: {
                const float hErr = AngularError(base, home);
                if (hErr <= dead || elapsed * 1000.f >= returnMs) phase = Idle;
                break;
            }
            default: break;
            }

            // ---- drive ----
            if (phase == Flick) {
                const float t = std::clamp(elapsed / flickT, 0.f, 1.f);
                // Endpoint re-attaches to the live goal over the last 45%.
                const float b = std::clamp((t - .55f) / .45f, 0.f, 1.f);
                const float dy = Wrap(flickGoal.yaw - base.yaw) * (1.f - b) + Wrap(goal.yaw - base.yaw) * b;
                const float dp = (flickGoal.pitch - base.pitch) * (1.f - b) + (goal.pitch - base.pitch) * b;
                float vScale = startErr / flickT;
                const float ceiling = std::max(1.f, p.maxSpeed * speedScale);
                if (1.875f * vScale > ceiling) vScale = ceiling / 1.875f;
                const float dist = std::hypot(dy, dp);
                if (dist > 1e-4f) {
                    const float k = std::min(1.f, (vScale * MinJerkVel(t) * dt) / dist);
                    base.yaw = Wrap(base.yaw + dy * k);
                    base.pitch = ClampPitch(base.pitch + dp * k * std::clamp(p.pitchScale, 0.2f, 1.f));
                }
            }
            else if (phase == Converge || phase == Track) {
                const float w = (phase == Converge ? 26.f : 11.f) *
                    (0.55f + 0.9f * std::clamp(p.settle, 0.f, 1.f));
                if (err > dead * 0.5f) {
                    velYaw   += (ey * w * w * dt) - (velYaw   * 2.f * w * dt);
                    velPitch += (ep * w * w * dt) - (velPitch * 2.f * w * dt);
                } else {
                    const float d = std::exp(-dt * 18.f);
                    velYaw *= d; velPitch *= d;
                }
                base.yaw = Wrap(base.yaw + velYaw * dt);
                base.pitch = ClampPitch(base.pitch + velPitch * dt * std::clamp(p.pitchScale, 0.2f, 1.f));
            }
            else if (phase == Return) {
                const float t = std::clamp((elapsed * 1000.f) / std::max(1.f, returnMs), 0.f, 1.f);
                const float pos = MinJerkPos(t);
                base = { ClampPitch(returnStart.pitch + (home.pitch - returnStart.pitch) * pos),
                         Wrap(returnStart.yaw + Wrap(home.yaw - returnStart.yaw) * pos) };
            }

            // ---- micro-saccades: intermittent tiny corrections while on target
            if (phase == Track || phase == Converge) {
                microTimer -= dt;
                if (microTimer <= 0.f) {
                    microTimer = rng.Range(0.10f, 0.30f);
                    microYaw   = rng.Bell() * 0.30f * (0.35f + 0.65f * s) * jitter;
                    microPitch = rng.Bell() * 0.24f * (0.35f + 0.65f * s) * jitter;
                }
            }
            const float microDecay = std::exp(-dt * 13.f);
            microYaw *= microDecay;
            microPitch *= microDecay;

            // ---- tremor, always present, louder while moving
            const float activity = phase == Flick ? 1.f
                : phase == Converge ? 0.75f
                : phase == Return ? 0.4f : 0.25f;
            const float amp = p.tremor * (0.25f + 0.9f * activity) * jitter * (0.4f + 0.6f * s);
            const float n = hand.Sample();
            return { ClampPitch(base.pitch + n * amp * 0.85f + microPitch),
                     Wrap(base.yaw + n * amp + microYaw) };
        }

        Angles Update(Angles cur, Angles goal, float dt, const HumanParams& p) {
            return Update(cur, goal, 1.2f, dt, p);
        }

        // Preferred entry: leads the target itself.
        bool UpdateTo(Angles cur, Vec3 eye, Vec3 target, Vec3 vel, float sizeDeg,
                      float dt, const HumanParams& p, Angles& out) {
            const float leadT = (std::clamp(p.latencyMs, 0.f, 200.f) +
                                 std::clamp(p.reactionMs, 0.f, 300.f) * 0.5f) * 0.001f * leadScale;
            Angles goal{};
            if (!Lead(eye, target, vel, leadT, goal) && !LookAt(eye, target, goal)) return false;
            out = Update(cur, goal, sizeDeg, dt, p);
            return true;
        }
    };
} // namespace aim_core
