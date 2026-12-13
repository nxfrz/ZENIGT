#pragma once
#include "scene/Transform.h"

namespace zenigh::editor {

// Caméra orbitale autour d'une cible (logique pure, sans Qt).
class CameraController {
public:
    void Orbit(float deltaYawDeg, float deltaPitchDeg);
    void Zoom(float delta);
    void SetTarget(const Vec3& target) { m_target = target; }
    Vec3 Position() const;
    float Yaw() const noexcept { return m_yaw; }
    float Pitch() const noexcept { return m_pitch; }
    float Distance() const noexcept { return m_distance; }

private:
    Vec3 m_target{};
    float m_yaw = 0.0f, m_pitch = 20.0f, m_distance = 10.0f;
};

} // namespace zenigh::editor
