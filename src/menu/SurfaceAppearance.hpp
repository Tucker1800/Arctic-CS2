#pragma once
#include <cmath>
#include <istream>
#include <ostream>

namespace surface_appearance {
struct Settings {
    float opacity = 1.f, glow = .5f, rounding = 10.f;
    int background = 0, border = 0;
};
inline bool Valid(const Settings& s) {
    return std::isfinite(s.opacity) && s.opacity >= .35f && s.opacity <= 1.f && std::isfinite(s.glow) && s.glow >= 0 &&
           s.glow <= 1 && std::isfinite(s.rounding) && s.rounding >= 0 && s.rounding <= 20 && s.background >= 0 &&
           s.background <= 3 && s.border >= 0 && s.border <= 2;
}
inline void Write(std::ostream& out, const Settings& s) {
    out << s.opacity << ' ' << s.glow << ' ' << s.rounding << ' ' << s.background << ' ' << s.border;
}
inline bool Read(std::istream& in, Settings& result) {
    Settings s;
    if (!(in >> s.opacity >> s.glow >> s.rounding >> s.background >> s.border) || !Valid(s))
        return false;
    in >> std::ws;
    if (!in.eof())
        return false;
    result = s;
    return true;
}
} // namespace surface_appearance
