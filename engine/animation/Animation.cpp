#include "animation/Animation.h"
#include <algorithm>

namespace zenigh {

void Animation::AddKeyframe(double time, const Vec3& value) {
    auto it = std::upper_bound(m_keys.begin(), m_keys.end(), time,
                               [](double t, const Keyframe& k) { return t < k.time; });
    m_keys.insert(it, Keyframe{time, value});
}

Vec3 Animation::Sample(double time) const {
    if (m_keys.empty()) return {};
    if (time <= m_keys.front().time) return m_keys.front().value;
    if (time >= m_keys.back().time) return m_keys.back().value;
    auto hi = std::upper_bound(m_keys.begin(), m_keys.end(), time,
                               [](double t, const Keyframe& k) { return t < k.time; });
    auto lo = hi - 1;
    const double span = hi->time - lo->time;
    const float a = span > 0.0 ? static_cast<float>((time - lo->time) / span) : 0.0f;
    return {lo->value.x + (hi->value.x - lo->value.x) * a,
            lo->value.y + (hi->value.y - lo->value.y) * a,
            lo->value.z + (hi->value.z - lo->value.z) * a};
}

} // namespace zenigh
