#pragma once
#include <string>

#include "ecs/World.h"
#include "input/InputManager.h"
#include "math/Math.h"
#include "scene/Scene.h"

namespace zenigh {

// Codes de touche indépendants de la plateforme. Le runner natif (SDL/GLFW) et
// le terminal convertissent leurs évènements vers ces valeurs.
namespace key {
inline constexpr int Unknown = -1;
inline constexpr int A = 'A', B = 'B', C = 'C', D = 'D', E = 'E', F = 'F';
inline constexpr int G = 'G', H = 'H', I = 'I', J = 'J', K = 'K', L = 'L';
inline constexpr int M = 'M', N = 'N', O = 'O', P = 'P', Q = 'Q', R = 'R';
inline constexpr int S = 'S', T = 'T', U = 'U', V = 'V', W = 'W', X = 'X';
inline constexpr int Y = 'Y', Z = 'Z';
inline constexpr int Num0 = '0', Num1 = '1', Num2 = '2', Num3 = '3', Num4 = '4';
inline constexpr int Num5 = '5', Num6 = '6', Num7 = '7', Num8 = '8', Num9 = '9';
inline constexpr int Space = ' ';
inline constexpr int Escape = 256, Enter = 257, Tab = 258, Backspace = 259;
inline constexpr int LeftShift = 340, RightShift = 344;
inline constexpr int LeftCtrl = 341, RightCtrl = 345;
inline constexpr int Up = 265, Down = 264, Left = 263, Right = 262;
} // namespace key

// Caméra controlable au clavier/souris : mode « vol » libre ou mode FPS posé au
// sol. Sert de caméra de prévisualisation du runner ; une scène peut fournir sa
// propre CameraComponent et être pilotée par script à la place.
struct PlayerCameraSettings {
    float moveSpeed = 8.0f;          // unités par seconde
    float boostMultiplier = 3.0f;    // avec Maj
    float mouseSensitivity = 0.12f;  // degrés par pixel de souris
    float minPitch = -89.0f, maxPitch = 89.0f;
    bool flyMode = true;             // false = marche au sol (Y verrouillé)
};

class PlayerCamera {
public:
    PlayerCamera();
    explicit PlayerCamera(PlayerCameraSettings settings);

    void SetPosition(const Vec3& p) { m_position = p; }
    const Vec3& Position() const noexcept { return m_position; }
    void SetYawPitch(float yawDeg, float pitchDeg);
    float Yaw() const noexcept { return m_yaw; }
    float Pitch() const noexcept { return m_pitch; }

    // Direction de visée normalisée.
    Vec3 Forward() const;
    Vec3 Right() const;

    // Mouvement souris (delta en pixels) : tourne la caméra.
    void Look(float dxPixels, float dyPixels);

    // Avance la caméra selon l'état des touches WASD/espace/ctrl.
    void Update(const InputManager& input, double dt);

    // Applique la transformation à une entité caméra (Transform + CameraComponent)
    // pour que le rendu l'utilise comme n'importe quelle caméra de scène.
    void ApplyTo(World& world, EntityId cameraEntity) const;
    EntityId AttachTo(Scene& scene, const std::string& name = "Camera libre");

    // Synchronise depuis une caméra de scène existante (mode « suivre la scène »).
    void SyncFrom(const Transform& t);

    const PlayerCameraSettings& Settings() const noexcept { return m_settings; }

private:
    Vec3 m_position{0.0f, 2.0f, 6.0f};
    float m_yaw = 180.0f;            // degrés, 0 = -Z
    float m_pitch = 0.0f;
    PlayerCameraSettings m_settings;
};

} // namespace zenigh
