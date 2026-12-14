#include "input/PlayerCamera.h"

#include <algorithm>
#include <cmath>

#include "scene/Component.h"

namespace zenigh {

PlayerCamera::PlayerCamera() = default;
PlayerCamera::PlayerCamera(PlayerCameraSettings settings) : m_settings(settings) {}

void PlayerCamera::SetYawPitch(float yawDeg, float pitchDeg) {
    m_yaw = yawDeg;
    m_pitch = std::clamp(pitchDeg, m_settings.minPitch, m_settings.maxPitch);
}

Vec3 PlayerCamera::Forward() const {
    const float yaw = m_yaw * kDegToRad;
    const float pitch = m_pitch * kDegToRad;
    // Convention du moteur : lacet 0 => l'axe -Z (comme les caméras de scène,
    // dont la rotation est déduite de la direction par atan2(-x, -z)).
    return Normalized(Vec3{std::sin(yaw) * std::cos(pitch), std::sin(pitch),
                           -std::cos(yaw) * std::cos(pitch)});
}

Vec3 PlayerCamera::Right() const {
    return Normalized(Cross(Forward(), Vec3{0, 1, 0}));
}

void PlayerCamera::Look(float dxPixels, float dyPixels) {
    m_yaw += dxPixels * m_settings.mouseSensitivity;
    m_pitch -= dyPixels * m_settings.mouseSensitivity;
    m_pitch = std::clamp(m_pitch, m_settings.minPitch, m_settings.maxPitch);
    // Garde le lacet dans [-180, 180] pour rester lisible dans l'éditeur.
    if (m_yaw > 180.0f) m_yaw -= 360.0f;
    if (m_yaw < -180.0f) m_yaw += 360.0f;
}

void PlayerCamera::Update(const InputManager& input, double dt) {
    if (dt <= 0.0) return;
    const float fdt = static_cast<float>(dt);
    float speed = m_settings.moveSpeed;
    if (input.IsDown(key::LeftShift) || input.IsDown(key::RightShift))
        speed *= m_settings.boostMultiplier;

    Vec3 move{};
    const Vec3 fwd = Forward();
    const Vec3 right = Right();
    if (input.IsDown(key::W)) move += fwd;
    if (input.IsDown(key::S)) move -= fwd;
    if (input.IsDown(key::D)) move += right;
    if (input.IsDown(key::A)) move -= right;
    if (m_settings.flyMode) {
        if (input.IsDown(key::Space)) move += Vec3{0, 1, 0};
        if (input.IsDown(key::LeftCtrl) || input.IsDown(key::RightCtrl))
            move -= Vec3{0, 1, 0};
    }
    const float len = Length(move);
    if (len > 1e-6f) m_position += (move * (1.0f / len)) * (speed * fdt);
}

void PlayerCamera::ApplyTo(World& world, EntityId cameraEntity) const {
    Transform* t = world.Get<Transform>(cameraEntity);
    if (!t) return;
    t->position = m_position;
    // Les rotations de scène sont en degrés (Euler), convention lacet/tangage.
    t->rotation = {m_pitch, m_yaw, 0.0f};
}

EntityId PlayerCamera::AttachTo(Scene& scene, const std::string& name) {
    Entity camera = scene.CreateEntity(name);
    scene.GetWorld().Add(camera.Id(), CameraComponent{});
    ApplyTo(scene.GetWorld(), camera.Id());
    return camera.Id();
}

void PlayerCamera::SyncFrom(const Transform& t) {
    m_position = t.position;
    m_yaw = t.rotation.y;
    m_pitch = std::clamp(t.rotation.x, m_settings.minPitch, m_settings.maxPitch);
}

} // namespace zenigh
