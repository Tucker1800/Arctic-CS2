#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>


// Portable targeting math and activation state. No process or input access.
namespace aim_core {
    struct Vec3 { float x = 0, y = 0, z = 0; };
    struct Angles { float pitch = 0, yaw = 0; };

    inline bool Finite(Vec3 p) { return std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z); }
    inline float Wrap(float d) { return std::remainder(d, 360.f); }
    inline float ClampPitch(float p) { return std::clamp(p, -89.f, 89.f); }
    inline Angles ClampAngles(Angles a) { return { ClampPitch(a.pitch), Wrap(a.yaw) }; }

    inline bool LookAt(Vec3 eye, Vec3 target, Angles& out) {
        if (!Finite(eye) || !Finite(target)) return false;
        const float x = target.x - eye.x, y = target.y - eye.y, z = target.z - eye.z;
        const float flat = std::hypot(x, y);
        if (!std::isfinite(flat) || std::hypot(flat, z) < .01f) return false;
        constexpr float toDegrees = 57.2957795131f;
        out = { std::clamp(-std::atan2(z, flat) * toDegrees, -89.f, 89.f), Wrap(std::atan2(y, x) * toDegrees) };
        return std::isfinite(out.pitch) && std::isfinite(out.yaw);
    }

    inline float Error(Angles from, Angles to) {
        return std::hypot(to.pitch - from.pitch, Wrap(to.yaw - from.yaw));
    }
    inline bool WithinCone(Angles from, Angles to, float radius) { return Error(from, to) < radius; }

    // ---------------------------------------------------------------- rng
    // Small deterministic PRNG. Same seed => same humanisation, so behaviour
    // is reproducible for a given target instead of reshuffling every frame.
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
        // Roughly bell-shaped in [-1,1], mean 0. Sum-of-uniforms, no libm cost.
        float Bell() { return (Unit() + Unit() + Unit()) * 0.6666667f - 1.f; }
        void Reseed(std::uint64_t seed) { state = seed ? seed : 1ull; }
    };

    // ------------------------------------------------------------ legacy lerp
    inline Angles Smooth(Angles from, Angles to, float amount, float seconds) {
        const float a = amount <= 1.f ? 1.f
            : 1.f - std::exp(-60.f * std::clamp(seconds, 0.f, .05f) / std::clamp(amount, 1.f, 10.f));
        return { ClampPitch(from.pitch + (to.pitch - from.pitch) * a),
                 Wrap(from.yaw + Wrap(to.yaw - from.yaw) * a) };
    }

    // Stateless variant, kept for callers that cannot hold state. Adds an
    // ease-in-out curve and distance-scaled damping so short moves are not
    // as snappy as long ones. Prefer Humanizer below.
    inline Angles HumanisedSmooth(Angles from, Angles to, float smoothness, float seconds, float strength) {
        if (strength <= 0.f) return Smooth(from, to, smoothness, seconds);
        const float s = std::clamp(strength, 0.f, 100.f) * .01f;
        const float err = Error(from, to);
        const float proximity = 1.f - std::clamp(err / 10.f, 0.f, 1.f);
        const float damping = std::clamp(smoothness, 1.f, 10.f) + s * (2.5f + 5.5f * proximity);
        float a = 1.f - std::exp(-60.f * std::clamp(seconds, 0.f, .05f) / damping);
        a = a * a * (3.f - 2.f * a);                       // smoothstep
        if (err < .02f) return to;
        return { ClampPitch(from.pitch + (to.pitch - from.pitch) * a),
                 Wrap(from.yaw + Wrap(to.yaw - from.yaw) * a) };
    }

    // --------------------------------------------------------- recoil, lagged
    // Humans do not counter punch instantly or perfectly. Integrate toward the
    // punch instead of subtracting it in one frame. Strength is a percentage:
    // 100 converges on the full punch, above 100 over-corrects.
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
        return { ClampPitch(target.pitch - punch.pitch * .01f * vertical),
                 Wrap(target.yaw - punch.yaw * .01f * horizontal) };
    }

    inline bool TeamAllowed(bool players, bool enemiesOnly, bool includeTeam, int local, int target) {
        return players && (local == 2 || local == 3) && (target == 2 || target == 3) &&
            (target != local || (includeTeam && !enemiesOnly));
    }

    // ------------------------------------------------------------- selection
    // Keeps the lock while it stays in the cone, but requires a challenger to be
    // strictly better by `margin` degrees so two near-equal targets cannot flicker.
    struct Selection {
        float radius, bestError, margin, lockedError;
        std::uint64_t locked = 0, chosen = 0;
        Selection(float coneRadius, std::uint64_t lock = 0, float switchMargin = 1.5f)
            : radius(coneRadius), bestError(coneRadius), margin(std::max(0.f, switchMargin)),
              lockedError(coneRadius), locked(lock) {
        }
        bool Consider(std::uint64_t identity, float error) {
            if (!identity || !std::isfinite(error) || error < 0 || error >= radius) return false;
            if (identity == locked) {
                lockedError = error;
                // Preserve the locked target unless the best challenger
                // is better by more than the configured switch threshold.
                // This works regardless of candidate iteration order.
                if (chosen == locked || error <= bestError + margin) {
                    chosen = locked;
                    bestError = error;
                    return true;
                }
                return false;
            }
            if (error + (lockedError < radius ? margin : 0.f) < bestError) {
                chosen = identity;
                bestError = error;
                return true;
            }
            return false;
        }
    };

    // ------------------------------------------------------------------ gate
    struct Gate {
        bool down = false, latched = false;
        int previousMode = -1;
        std::uint64_t target = 0, since = 0;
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
        // Deterministic per-identity hold-off. Pass 0 when Humanizer::reactMs
        // already owns the acquisition delay, or the two compound.
        bool Ready(std::uint64_t identity, std::uint64_t now, int delayMs) {
            if (!identity) { ClearTarget(); return false; }
            if (target != identity || now < since) { target = identity; since = now; }
            return now - since >= std::uint64_t(std::clamp(delayMs, 0, 500));
        }
    };

    // ------------------------------------------------------------- humaniser
    struct HumanParams {
        float strength = 55.f;    // 0 = raw snap, 100 = very loose
        float maxSpeed = 900.f;   // deg/s ballistic ceiling
        float reactionMs = 85.f;    // base acquisition delay
        float reactionSpread = 0.5f; // 0 = fixed delay, 1 = wide spread
        float overshoot = 0.22f;   // fraction of error to pass the target by
        float whiff = 0.08f;     // 0..1 chance of landing short on the first flick
        float tremor = 0.30f;   // deg of hand shake at strength 100
        float deadzone = 0.15f;   // deg; stop chasing inside this
        float pitchScale = 0.82f;   // pitch is slower and looser than yaw
        float settle = 0.55f;  // corrective pass damping
    };

    // Reaction -> ballistic flick (committed overshoot) -> corrective saccades
    // -> settle -> return home on release. Tracks its own base angle so tremor
    // never feeds back into the error term.
    struct Humanizer {
        enum Phase : int { Idle, React, Ballistic, Corrective, Settled, Returning };

        Phase phase = Idle;
        Angles base{};
        Angles ballisticGoal{};   // latched at Ballistic entry; the flick commits
        Angles home{};            // captured on Release, the return target
        Angles lastGoal{};
        float elapsed = 0, lastErr = 0, startErr = 0, returnMs = 0;
        float reactMs = 0, over = 0, speedScale = 1, dead = 0.15f, jitter = 1;
        float fYaw[3]{}, fPitch[3]{}, pYaw[3]{}, pPitch[3]{};
        Rng rng{ 0xC0FFEEull };

        void Reseed(std::uint64_t seed) { rng.Reseed(seed); }

        // Capture where we are and glide back. Mandatory on target loss, so the
        // crosshair is never parked off-centre with a hard stop.
        void Release() {
            if (phase == Returning) return;
            home = base;
            returnMs = rng.Range(120.f, 250.f);
            phase = Returning;
            elapsed = 0;
            over = 0;
        }

        // Call when the caller writes the view angle itself (e.g. its own recoil
        // pass) so the humaniser does not fight the write next frame. Shifts the
        // latched goal with the base so an in-flight flick survives.
        void Resync(Angles cur) {
            const float dy = Wrap(cur.yaw - base.yaw), dp = cur.pitch - base.pitch;
            ballisticGoal = { ClampPitch(ballisticGoal.pitch + dp), Wrap(ballisticGoal.yaw + dy) };
            base = cur;
            lastErr = 0;
        }

        void Acquire(Angles cur, const HumanParams& p) {
            base = cur;
            ballisticGoal = cur;
            phase = React;
            elapsed = 0;
            lastErr = startErr = 0;
            over = 0;
            const float spread = std::clamp(p.reactionSpread, 0.f, 1.f);
            reactMs = std::max(0.f, p.reactionMs) * rng.Range(1.f - .45f * spread, 1.f + .75f * spread);
            speedScale = rng.Range(0.85f, 1.18f);
            dead = std::max(0.02f, p.deadzone) * rng.Range(0.6f, 1.5f);
            jitter = rng.Range(0.6f, 1.4f);
            for (int i = 0; i < 3; ++i) {
                fYaw[i] = rng.Range(1.4f, 7.5f);
                fPitch[i] = rng.Range(1.1f, 6.2f);
                pYaw[i] = rng.Range(0.f, 6.2831853f);
                pPitch[i] = rng.Range(0.f, 6.2831853f);
            }
        }

        Angles Update(Angles cur, Angles goal, float dt, const HumanParams& p) {
            if (!std::isfinite(goal.pitch) || !std::isfinite(goal.yaw)) return cur;
            dt = std::clamp(dt, 0.f, 0.05f);
            lastGoal = goal;
            const float s = std::clamp(p.strength, 0.f, 100.f) * .01f;
            if (s <= 0.f) { base = goal; phase = Settled; return goal; }

            if (phase == Idle) Acquire(cur, p);
            else if (phase != React && phase != Ballistic && Error(base, cur) > 6.f) Resync(cur);

            elapsed += dt;

            const float ey = Wrap(goal.yaw - base.yaw);
            const float ep = goal.pitch - base.pitch;
            const float err = std::hypot(ey, ep);
            const float hErr = Error(base, home);

            switch (phase) {
            case React:
                if (elapsed * 1000.f >= reactMs) {
                    phase = Ballistic;
                    startErr = err;
                    over = std::max(0.f, p.overshoot) * rng.Range(0.35f, 1.35f);
                    // A whiff latches short; the corrective pass then closes the
                    // gap, which is how a human recovers from an undershoot.
                    const float reach = rng.Unit() < std::clamp(p.whiff, 0.f, 1.f)
                        ? rng.Range(0.55f, 0.80f) : (1.f + over);
                    ballisticGoal = { ClampPitch(base.pitch + ep * reach), Wrap(base.yaw + ey * reach) };
                }
                break;
            case Ballistic:
                if (err <= dead) phase = Settled;
                else if (startErr > 0.f && err < startErr * 0.6f && err > lastErr + 0.02f) {
                    phase = Corrective;
                    over *= 0.5f;
                }
                break;
            case Corrective:
                if (err <= dead) phase = Settled;
                break;
            case Settled:
                if (err > dead * 2.6f) phase = Corrective;
                break;
            case Returning:
                if (hErr <= dead || elapsed * 1000.f >= returnMs) phase = Idle;
                break;
            default: break;
            }

            // ---- desired velocity ----
            float aimY = ey, aimP = ep, speed = 0.f;
            if (phase == Ballistic) {
                // committed destination, not the receding live error
                aimY = Wrap(ballisticGoal.yaw - base.yaw);
                aimP = ballisticGoal.pitch - base.pitch;
                const float e = std::hypot(aimY, aimP);
                const float ramp = std::clamp(elapsed / 0.09f, 0.f, 1.f);
                speed = std::min(p.maxSpeed * speedScale, e * 14.f) * (0.35f + 0.65f * ramp);
            }
            else if (phase == Corrective) {
                over *= std::exp(-dt * 7.f);
                speed = std::min(p.maxSpeed * 0.5f * speedScale, err * 9.f) * (0.3f + 0.7f * std::clamp(p.settle, 0.f, 1.f));
            }
            else if (phase == Settled) {
                speed = std::min(6.f, err * 3.f);
            }
            else if (phase == Returning) {
                aimY = Wrap(home.yaw - base.yaw);
                aimP = home.pitch - base.pitch;
                speed = std::min(180.f, hErr * 4.f);
            }

            const float eAim = std::hypot(aimY, aimP);
            if (speed > 0.f && eAim > 1e-4f) {
                const float k = std::min(1.f, (speed * dt) / eAim);
                base.yaw = Wrap(base.yaw + aimY * k);
                base.pitch = ClampPitch(base.pitch + aimP * k * std::clamp(p.pitchScale, 0.2f, 1.f));
            }

            // ---- tremor ----
            const float activity = phase == Ballistic ? 1.f
                : phase == Corrective ? 0.75f
                : phase == Returning ? 0.35f : 0.22f;
            const float amp = p.tremor * s * (0.3f + 0.7f * activity) * jitter;
            float ty = 0, tp = 0;
            for (int i = 0; i < 3; ++i) {
                ty += std::sin(elapsed * fYaw[i] * 6.2831853f + pYaw[i]);
                tp += std::sin(elapsed * fPitch[i] * 6.2831853f + pPitch[i]);
            }
            ty *= amp * 0.3333f;
            tp *= amp * 0.45f;

            lastErr = err;
            return { ClampPitch(base.pitch + tp), Wrap(base.yaw + ty) };
        }
    };
}