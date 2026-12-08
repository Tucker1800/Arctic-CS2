#pragma once
#include <cmath>
#include <cstdint>
#include <vector>
#include <climits>

    namespace rf {

    inline float Wrap180(float a) {
        while (a > 180.f)
            a -= 360.f;
        while (a < -180.f)
            a += 360.f;
        return a;
    }
    inline float Clampf(float v, float lo, float hi) {
        return v < lo ? lo : (v > hi ? hi : v);
    }

    struct Cfg {
        bool  resolver = false, backtrack = true, multipoint = true, autowall = true, autostop = true, dt = true;
        int resMode = 2, btTicks = 12, minDamage = 1, hitchance = 80, dtCharge = 2;
        float mpScale = 0.6f, stopSpeed = 34.f;
    };
    inline Cfg cfg;

    struct Samples {
        float yaw[8]{};
        int n = 0;      
    };
    inline void PushSample(Samples & s, float y) {
        if (s.n < 8) {
            s.yaw[s.n++] = y;
            return;
        }
        for (int i = 1; i < 8; i++)
            s.yaw[i - 1] = s.yaw[i];
        s.yaw[7] = y;
    }
    inline float g_lastBias = 0.f;
    inline float Resolve(float observedYaw, Samples& s, float vel2d = 999.f, bool onGround = false){
        const float realYaw = Wrap180(observedYaw - g_lastBias);
        g_lastBias = 0.f;
        PushSample(s, realYaw);
        if(!cfg.resolver || cfg.resMode == 0) return realYaw;
        if(onGround && vel2d < 1.f) return realYaw;
        int flips = 0;
        for(int i = 2; i < s.n; i++){
            const float a = Wrap180(s.yaw[i] - s.yaw[i-1]), b = Wrap180(s.yaw[i-1] - s.yaw[i-2]);
            if(a*b < 0.f && fabsf(a) > 2.f) flips++;
        }
        if(flips >= 3 && cfg.resMode >= 2) return realYaw;
        const float bias = cfg.resMode >= 3 ? (s.n & 1 ? 58.f : -58.f) : (realYaw >= 0.f ? -58.f : 58.f);
        g_lastBias = bias;
        return Wrap180(realYaw + bias);
    }

    struct Record {
        float origin[3];
        float yaw;
        int tick;
    };
    inline Record* PickRecord(std::vector<Record> & h, int now, int maxTicks) {
        if (!cfg.backtrack || h.empty())
            return nullptr;
        Record* best = nullptr;
        int bestD = INT32_MAX;
        for (auto& r : h) {
            const int d = now - r.tick;
            if (d < 0 || d > maxTicks)
                continue;
            if (d < bestD) {
                bestD = d;
                best = &r;
            }
        }
        return best;
    }

    struct Point {
        float x, y, z, scale;
    };
    inline void BuildPoints(const float mins[3], const float maxs[3], std::vector<Point>& out) {
        out.clear();
        if (!cfg.multipoint)
            return;
        const float s = Clampf(cfg.mpScale, 0.1f, 1.f) * 0.5f;
        for (int a = 0; a < 3; a++)
            for (int b = 0; b < 3; b++) {
                if (a == 1 && b == 1)
                    continue;
                float p[3];
                for (int k = 0; k < 3; k++) {
                    const float half = (maxs[k] - mins[k]) * 0.5f;
                    p[k] = mins[k] + half + ((k == 0 && a == 0) || (k == 2 && b == 0) ? -half * s : 0.f);
                }
                out.push_back({p[0], p[1], p[2], s});
            }
        out.push_back({(mins[0] + maxs[0]) * 0.5f, (mins[1] + maxs[1]) * 0.5f, (mins[2] + maxs[2]) * 0.5f, 0.f});
    }

    inline int EstimateDamage(int dmgIn, float thickness, int penCount) {
        if (!cfg.autowall)
            return 0;
        float d = (float)dmgIn;
        for (int i = 0; i < penCount; i++)
            d *= 0.72f;
        d -= thickness * 9.f;
        return d < 1.f ? 0 : (int)d;
    }
    inline bool PassesDamage(int dmg) {
        return dmg >= cfg.minDamage;
    }

    inline bool HitChance(float dist, float spreadDeg) {
        if (cfg.hitchance <= 0)
            return true;
        const float cone = spreadDeg * (1.f + dist / 2000.f);
        return cone <= 180.f * (1.f - (float)cfg.hitchance / 100.f) + 0.4f;
    }

    inline void AutoStop(float& fwd, float& side, float vel2d) {
        if (!cfg.autostop || vel2d <= cfg.stopSpeed)
            return;
        fwd = -fwd;
        side = -side;
    }

    inline bool DtReady(int tickbase, int now) {
        return cfg.dt && (now - tickbase) >= cfg.dtCharge;
    }

} // namespace rf




