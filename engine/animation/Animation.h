#pragma once
#include <cstddef>
#include <vector>
#include "scene/Transform.h"

namespace zenigh {

struct Keyframe {
    double time = 0.0;
    Vec3 value{};
};

// Piste d'animation Vec3 avec interpolation linéaire.
class Animation {
public:
    void AddKeyframe(double time, const Vec3& value);
    double Duration() const noexcept { return m_keys.empty() ? 0.0 : m_keys.back().time; }
    std::size_t KeyframeCount() const noexcept { return m_keys.size(); }
    Vec3 Sample(double time) const;

private:
    std::vector<Keyframe> m_keys;   // triées par temps
};

} // namespace zenigh
