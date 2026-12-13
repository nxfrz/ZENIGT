#pragma once
#include "scene/Transform.h"

namespace zenigh {

// Corps rigide en translation uniquement (pas de rotation ni de moment d'inertie).
struct RigidBody {
    Vec3 velocity{};
    float mass = 1.0f;          // doit être > 0 pour un corps dynamique
    bool useGravity = true;
    bool isStatic = false;
    float restitution = 0.0f;   // 0 = pas de rebond, 1 = rebond parfait
    float friction = 0.3f;      // coefficient de Coulomb
    float linearDamping = 0.0f; // amortissement par seconde
};

} // namespace zenigh
