#pragma once
#include "math/Math.h"
#include "scene/Transform.h"

namespace zenigh {

// Corps rigide 3D : translation + rotation (vitesse angulaire), gravité,
// rebond, frottement et amortissement. L'inertie angulaire est approchée par
// une sphère de rayon équivalent (stable et sans explosion numérique).
struct RigidBody {
    Vec3 velocity{};
    Vec3 angularVelocity{};     // radians/seconde
    float mass = 1.0f;          // doit être > 0 pour un corps dynamique
    bool useGravity = true;
    bool isStatic = false;
    float restitution = 0.0f;   // 0 = pas de rebond, 1 = rebond parfait
    float friction = 0.3f;      // coefficient de Coulomb
    float linearDamping = 0.0f; // amortissement par seconde
    float angularDamping = 0.05f;
    float gravityScale = 1.0f;
    bool lockRotation = false;  // utile pour les personnages (capsule verticale)

    // Orientation courante. La physique intègre ce quaternion puis l'écrit dans
    // Transform::rotation (Euler) : évite l'explosion des angles quand un corps
    // roule librement.
    Quat orientation{};
    bool hasOrientation = false;
};

} // namespace zenigh
