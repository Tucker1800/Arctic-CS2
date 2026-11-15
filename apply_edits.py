#!/usr/bin/env python3
"""Applies the full humanisation / whiff change set. Dry run unless --write."""
import argparse, re, sys

EXACT = [
# ---------------------------------------------------------------- AimCore.hpp
("HumanParams: whiff field", "aimcore",
"""        float overshoot = 0.22f;   // fraction of error to pass the target by
        float tremor = 0.30f;   // deg of hand shake at strength 100""",
"""        float overshoot = 0.22f;   // fraction of error to pass the target by
        float whiff = 0.08f;     // 0..1 chance of landing short on the first flick
        float tremor = 0.30f;   // deg of hand shake at strength 100"""),

("RecoilState: true percentage", "aimcore",
"""    // Humans do not counter punch instantly or perfectly. Integrate toward the
    // punch instead of subtracting it in one frame.
    struct RecoilState {
        Angles cur{};
        void Update(Angles punch, float dt, float strength) {
            const float k = 1.f - std::exp(-16.f * std::clamp(dt, 0.f, .05f));
            const float s = std::clamp(strength, 0.f, 100.f) * .02f;""",
"""    // Humans do not counter punch instantly or perfectly. Integrate toward the
    // punch instead of subtracting it in one frame. Strength is a percentage:
    // 100 converges on the full punch, above 100 over-corrects.
    struct RecoilState {
        Angles cur{};
        void Update(Angles punch, float dt, float strength) {
            const float k = 1.f - std::exp(-16.f * std::clamp(dt, 0.f, .05f));
            const float s = std::clamp(strength, 0.f, 200.f) * .01f;"""),

("CompensateRecoil: match percentage", "aimcore",
"""        return { ClampPitch(target.pitch - punch.pitch * .02f * vertical),
                 Wrap(target.yaw - punch.yaw * .02f * horizontal) };""",
"""        return { ClampPitch(target.pitch - punch.pitch * .01f * vertical),
                 Wrap(target.yaw - punch.yaw * .01f * horizontal) };"""),

("Selection: order-independent hysteresis", "aimcore",
"""    struct Selection {
        float radius, bestError, margin;
        std::uint64_t locked = 0, chosen = 0;
        Selection(float coneRadius, std::uint64_t lock = 0, float switchMargin = 1.5f)
            : radius(coneRadius), bestError(coneRadius), margin(std::max(0.f, switchMargin)), locked(lock) {
        }
        bool Consider(std::uint64_t identity, float error) {
            if (!identity || !std::isfinite(error) || error < 0 || error >= radius) return false;
            if (identity == locked) {
                chosen = identity;
                bestError = std::min(bestError, error);
                return true;
            }
            if (error + (chosen == locked ? margin : 0.f) < bestError) {
                chosen = identity;
                bestError = error;
                return true;
            }
            return false;
        }
    };""",
"""    struct Selection {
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
                if (chosen == locked || error + margin < bestError) {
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
    };"""),

("Gate::Ready: double-gate note", "aimcore",
"""        bool Ready(std::uint64_t identity, std::uint64_t now, int delayMs) {
            if (!identity) { ClearTarget(); return false; }""",
"""        // Deterministic per-identity hold-off. Pass 0 when Humanizer::reactMs
        // already owns the acquisition delay, or the two compound.
        bool Ready(std::uint64_t identity, std::uint64_t now, int delayMs) {
            if (!identity) { ClearTarget(); return false; }"""),

("Humanizer: committed overshoot, whiff, return-home", "aimcore",
"""    // Reaction -> ballistic flick (with overshoot) -> corrective saccades -> settle.
    // Tracks its own base angle so tremor never feeds back into the error term.
    struct Humanizer {
        enum Phase : int { Idle, React, Ballistic, Corrective, Settled };

        Phase phase = Idle;
        Angles base{};
        float elapsed = 0, lastErr = 0, startErr = 0;
        float reactMs = 0, over = 0, speedScale = 1, dead = 0.15f, jitter = 1;
        float fYaw[3]{}, fPitch[3]{}, pYaw[3]{}, pPitch[3]{};
        Rng rng{ 0xC0FFEEull };

        void Reseed(std::uint64_t seed) { rng.Reseed(seed); }

        void Release() { phase = Idle; elapsed = 0; over = 0; }

        // Call when the caller writes the view angle itself (e.g. its own recoil
        // pass) so the humaniser does not fight the write next frame.
        void Resync(Angles cur) { base = cur; lastErr = 0; }

        void Acquire(Angles cur, const HumanParams& p) {
            base = cur;
            phase = React;
            elapsed = 0;
            lastErr = startErr = 0;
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
            const float s = std::clamp(p.strength, 0.f, 100.f) * .01f;
            if (s <= 0.f) { base = goal; return goal; }

            if (phase == Idle) Acquire(cur, p);
            else if (Error(base, cur) > 3.f) Resync(cur);   // external angle write

            elapsed += dt;

            const float ey = Wrap(goal.yaw - base.yaw);
            const float ep = goal.pitch - base.pitch;
            const float err = std::hypot(ey, ep);
            if (startErr <= 0.f) startErr = err;

            switch (phase) {
            case React:
                if (elapsed * 1000.f >= reactMs) {
                    phase = Ballistic;
                    over = std::max(0.f, p.overshoot) * rng.Range(0.35f, 1.35f);
                }
                break;
            case Ballistic:
                if (err <= dead) phase = Settled;
                else if (elapsed > 0.06f && err < startErr * 0.6f && err > lastErr + 0.02f) {
                    phase = Corrective;
                    over *= 0.5f;
                }
                break;
            case Corrective:
                if (err <= dead) phase = Settled;
                else if (err > dead * 2.6f) phase = Corrective;
                break;
            case Settled:
                if (err > dead * 2.6f) phase = Corrective;
                break;
            default: break;
            }

            // ---- desired velocity ----
            float aimY = ey, aimP = ep, speed = 0.f;
            if (phase == Ballistic) {
                aimY = ey * (1.f + over);
                aimP = ep * (1.f + over);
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

            const float eAim = std::hypot(aimY, aimP);
            if (speed > 0.f && eAim > 1e-4f) {
                const float k = std::min(1.f, (speed * dt) / eAim);
                base.yaw = Wrap(base.yaw + aimY * k);
                base.pitch = ClampPitch(base.pitch + aimP * k * std::clamp(p.pitchScale, 0.2f, 1.f));
            }

            // ---- tremor ----
            const float activity = phase == Ballistic ? 1.f : phase == Corrective ? 0.75f : 0.22f;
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
    };""",
"""    // Reaction -> ballistic flick (committed overshoot) -> corrective saccades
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
    };"""),

# ------------------------------------------------------------- AimProfiles.hpp
("AimSettings: whiff field", "profiles",
"""        float overshoot = 22.f;        // % of angular error travelled past the target
        float tremor = 0.30f;          // degrees of idle hand shake""",
"""        float overshoot = 22.f;        // % of angular error travelled past the target
        float whiff = 8.f;             // % chance of landing short on the first flick
        float tremor = 0.30f;          // degrees of idle hand shake"""),

# -------------------------------------------------------- AimSerialization.hpp
("visit: whiff", "ser",
"""        visit("aim.overshoot",aim.overshoot);
        visit("aim.tremor",aim.tremor);""",
"""        visit("aim.overshoot",aim.overshoot);
        visit("aim.whiff",aim.whiff);
        visit("aim.tremor",aim.tremor);"""),

("Read: tolerate absent keys", "ser",
"""            const nlohmann::json* found=nullptr;
            try { found=&values.at(key); }
            catch(const nlohmann::json::exception&) { throw std::runtime_error("Missing aim value: "+key); }
            const auto& v=*found;""",
"""            if(!values.contains(key))return;   // forward-compatible: keep the default
            const auto& v=values.at(key);"""),

("Read: whiff range", "ser",
"""|| key=="aim.settle" || key=="aim.reactionJitter" || key=="trigger.hitchance")high=100;""",
"""|| key=="aim.settle" || key=="aim.reactionJitter" || key=="aim.whiff" || key=="trigger.hitchance")high=100;"""),

# -------------------------------------------------------------- TriggerCore.hpp
("TriggerCore: include cmath", "trigger",
"""#include "src/aim/AimCore.hpp"

namespace trigger_core {""",
"""#include "src/aim/AimCore.hpp"
#include <cmath>

namespace trigger_core {"""),

("RayHitsSphere: normalisation note", "trigger",
"""// long range. The cross product measures perpendicular distance directly.
inline bool RayHitsSphere(""",
"""// long range. The cross product measures perpendicular distance directly.
// `ray` need not be normalised: |d x r|^2 / |r|^2 is the perpendicular
// distance squared, so the |r|^2 term on the right cancels it exactly.
inline bool RayHitsSphere("""),

# ---------------------------------------------------------------- Base_Menu.cpp
("search keyword", "menu",
"""{ 0,"Targeting","Aim movement","humanisation recoil x y horizontal vertical" }""",
"""{ 0,"Targeting","Aim movement","humanisation recoil x y horizontal vertical whiff first shot miss" }"""),

("preset struct", "menu",
"""                        static const struct { const char* name; float h, o, t, s, d, l, sp, rj; } presets[] = {
                            { "Off",0.f,22.f,.30f,55.f,15.f,18.f,900.f,50.f },
                            { "Subtle",30.f,12.f,.14f,70.f,8.f,10.f,1200.f,30.f },
                            { "Natural",60.f,24.f,.32f,50.f,15.f,20.f,800.f,55.f },
                            { "Sloppy",90.f,42.f,.55f,30.f,32.f,35.f,520.f,80.f }
                        };""",
"""                        static const struct { const char* name; float h, o, w, t, s, d, l, sp, rj; } presets[] = {
                            { "Off",0.f,22.f, 0.f,.30f,55.f,15.f,18.f,900.f,50.f },
                            { "Subtle",30.f,12.f, 5.f,.14f,70.f, 8.f,10.f,1200.f,30.f },
                            { "Natural",60.f,24.f, 9.f,.32f,50.f,15.f,20.f,800.f,55.f },
                            { "Sloppy",90.f,42.f,14.f,.55f,30.f,32.f,35.f,520.f,80.f }
                        };"""),

("preset apply", "menu",
"""aimSettings.humanisation = p.h;aimSettings.overshoot = p.o;aimSettings.tremor = p.t;""",
"""aimSettings.humanisation = p.h;aimSettings.overshoot = p.o;aimSettings.whiff = p.w;aimSettings.tremor = p.t;"""),

("whiff slider", "menu",
"""aimSlider("##overshoot", "Overshoot", aimSettings.overshoot, 0, 60, "%.0f%%", false);""",
"""aimSlider("##overshoot", "Overshoot", aimSettings.overshoot, 0, 60, "%.0f%%", false);
                        aimSlider("##whiff", "First-shot whiff", aimSettings.whiff, 0, 60, "%.0f%%", false);"""),

# ------------------------------------------------------------- Base_Menu_Aim.cpp
("getter init list", "aim",
"""a.recoilControl,a.targetLock,a.humanisation,a.recoilX,a.recoilY,a.recoilVisual,ImGui::ColorConvertFloat4ToU32(a.recoilVisualColour) };""",
"""a.recoilControl,a.targetLock,a.humanisation,a.recoilX,a.recoilY,a.recoilVisual,ImGui::ColorConvertFloat4ToU32(a.recoilVisualColour),
            a.overshoot,a.whiff,a.tremor,a.settle,a.deadzone,a.pitchLooseness,a.maxTurnSpeed,a.reactionJitter };"""),
]

STRUCT_MEMBER = "    float overshoot, whiff, tremor, settle, deadzone, pitchLooseness, maxTurnSpeed, reactionJitter;"


def read(p):
    with open(p, newline="") as f:
        return f.read()


def write(p, t):
    with open(p, "w", newline="") as f:
        f.write(t)


def run(paths, commit):
    unique = {}
    for p in paths.values():
        unique[p] = read(p)
    done, fails = [], []

    for label, key, old, new in EXACT:
        p = paths[key]
        n = unique[p].count(old)
        if n == 1:
            unique[p] = unique[p].replace(old, new)
            done.append((label, p))
        elif n == 0 and new in unique[p]:
            done.append((label + " (already applied)", p))
        else:
            fails.append(f"{label}: {n} match(es) in {p}")

    sp = paths["state"]
    st = unique[sp]
    if STRUCT_MEMBER.strip() in st:
        done.append(("LiveAimSettings member (already applied)", sp))
    else:
        m = re.search(r"^([ \t]*)(?:[A-Za-z_][\w:<>]*[ \t]+)+recoilVisualColour[^;]*;", st, re.MULTILINE)
        if not m:
            fails.append("LiveAimSettings member: no recoilVisualColour declaration")
        else:
            unique[sp] = st[:m.end()] + "\n" + STRUCT_MEMBER + st[m.end():]
            done.append(("LiveAimSettings member", sp))

    if fails:
        print("ABORTED - nothing written:")
        for f in fails:
            print("  " + f)
        return 1
    for label, p in done:
        print(f"ok  {label}  ->  {p}")
    if commit:
        for p, t in unique.items():
            write(p, t)
        print(f"written ({len(done)} edits).")
    else:
        print("dry run; re-run with --write")
    return 0


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    for flag in ("aimcore", "profiles", "ser", "trigger", "menu", "aim", "state"):
        ap.add_argument("--" + flag, required=True)
    ap.add_argument("--write", action="store_true")
    a = ap.parse_args()
    sys.exit(run({k: getattr(a, k) for k in ("aimcore", "profiles", "ser", "trigger", "menu", "aim", "state")}, a.write))
