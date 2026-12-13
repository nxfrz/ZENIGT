#include "viewport/CameraController.h"
#include <algorithm>
#include <cmath>

namespace zenigh::editor {

void CameraController::Orbit(float dYaw, float dPitch) {
    m_yaw += dYaw;
    m_pitch = std::clamp(m_pitch + dPitch, -89.0f, 89.0f);
}

void CameraController::Zoom(float delta) {
    m_distance = std::clamp(m_distance - delta, 0.5f, 1000.0f);
}

Vec3 CameraController::Position() const {
    constexpr float kDeg = 3.14159265358979f / 180.0f;
    const float yaw = m_yaw * kDeg, pitch = m_pitch * kDeg;
    return {m_target.x + m_distance * std::cos(pitch) * std::sin(yaw),
            m_target.y + m_distance * std::sin(pitch),
            m_target.z + m_distance * std::cos(pitch) * std::cos(yaw)};
}

} // namespace zenigh::editor
