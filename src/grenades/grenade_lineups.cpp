#include "grenade_lineups.h"
#include <cmath>
#include <fstream>
#include <iomanip>
#include <limits>
#include <sstream>
#include <utility>

namespace arctic::grenades {
namespace {
constexpr std::size_t kMaxLineups = 5000;
constexpr std::size_t kMaxTextBytes = 160;

bool IsSafeText(const std::string& s) {
    return !s.empty() && s.size() <= kMaxTextBytes
        && s.find('\n') == std::string::npos && s.find('\r') == std::string::npos;
}

bool Valid(const Lineup& l) {
    return IsSafeText(l.name) && IsSafeText(l.map) && l.stand_position.finite()
        && l.aim_target.finite() && std::isfinite(l.aim_angles.pitch)
        && std::isfinite(l.aim_angles.yaw) && std::isfinite(l.aim_angles.roll);
}

void SetError(std::string* e, const char* msg) { if (e) *e = msg; }
}

bool LineupStore::Capture(std::string name, std::string map, Vec3 stand_position,
                          Vec3 eye_position, Angles aim, ThrowType type) {
    if (lineups_.size() >= kMaxLineups || !eye_position.finite()) return false;
    Lineup l;
    l.name = std::move(name);
    l.map = std::move(map);
    l.stand_position = stand_position;
    l.aim_angles = aim;
    l.aim_target = eye_position + ForwardFromAngles(aim)*8192.0f;
    l.throw_type = type;
    if (!Valid(l)) return false;
    lineups_.push_back(std::move(l));
    return true;
}

const Lineup* LineupStore::Nearest(const std::string& map, Vec3 pos, float max_distance) const {
    if (!pos.finite() || !std::isfinite(max_distance) || max_distance < 0.0f)
        return nullptr;
    const Lineup* result = nullptr;
    float best_dist_sq = max_distance*max_distance;
    for (const auto& l : lineups_) {
        if (l.map != map) continue;
        const float d = (pos - l.stand_position).length_sq();
        if (d < best_dist_sq) { best_dist_sq = d; result = &l; }
    }
    return result;
}

bool LineupStore::Remove(std::size_t index) {
    if (index >= lineups_.size()) return false;
    lineups_.erase(lineups_.begin() + static_cast<std::ptrdiff_t>(index));
    return true;
}

bool LineupStore::Save(const std::string& filepath, std::string* error) const {
    std::ofstream out(filepath, std::ios::binary | std::ios::trunc);
    if (!out) { SetError(error, "Couldn't open lineup file for writing"); return false; }
    out << "ARCTIC_GRENADE_LINEUPS_V1\n" << std::setprecision(9);
    for (const auto& l : lineups_) {
        out << std::quoted(l.name) << ' ' << std::quoted(l.map) << ' '
            << l.stand_position.x << ' ' << l.stand_position.y << ' ' << l.stand_position.z << ' '
            << l.aim_angles.pitch << ' ' << l.aim_angles.yaw << ' ' << l.aim_angles.roll << ' '
            << l.aim_target.x << ' ' << l.aim_target.y << ' ' << l.aim_target.z << ' '
            << static_cast<int>(l.throw_type) << '\n';
    }
    if (!out) { SetError(error, "Couldn't finish writing lineup file"); return false; }
    if (error) error->clear();
    return true;
}

bool LineupStore::Load(const std::string& filepath, std::string* error) {
    std::ifstream in(filepath, std::ios::binary);
    if (!in) { SetError(error, "Lineup file doesn't exist or can't be opened"); return false; }
    std::string header;
    if (!std::getline(in, header) || header != "ARCTIC_GRENADE_LINEUPS_V1") {
        SetError(error, "Invalid lineup file format"); return false;
    }
    std::vector<Lineup> parsed;
    std::string line;
    while (std::getline(in, line)) {
        if (line.empty()) continue;
        if (parsed.size() >= kMaxLineups || line.size() > 1024) {
            SetError(error, "Lineup file exceeds limits"); return false;
        }
        std::istringstream row(line);
        Lineup l;
        int throw_type = -1;
        if (!(row >> std::quoted(l.name) >> std::quoted(l.map)
              >> l.stand_position.x >> l.stand_position.y >> l.stand_position.z
              >> l.aim_angles.pitch >> l.aim_angles.yaw >> l.aim_angles.roll
              >> l.aim_target.x >> l.aim_target.y >> l.aim_target.z >> throw_type)
            || (throw_type != 0 && throw_type != 1) || !Valid(l)) {
            SetError(error, "Malformed lineup record"); return false;
        }
        row >> std::ws;
        if (!row.eof()) { SetError(error, "Extra data in lineup record"); return false; }
        l.throw_type = static_cast<ThrowType>(throw_type);
        parsed.push_back(std::move(l));
    }
    if (in.bad()) { SetError(error, "Read failure"); return false; }
    lineups_ = std::move(parsed); // preserve previous data if file was corrupt
    if (error) error->clear();
    return true;
}

} // namespace arctic::grenades
