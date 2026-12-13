#pragma once
#include "math/Math.h"
#include "scene/Transform.h"

namespace zenigh {

// Boîte orientée (OBB) : les demi-dimensions sont exprimées dans le repère
// local. La rotation de l'entité est prise en compte par PhysicsWorld.
struct BoxCollider {
    Vec3 halfExtents{0.5f, 0.5f, 0.5f};
    bool isTrigger = false;     // détecte sans réagir physiquement
};

struct SphereCollider {
    float radius = 0.5f;
    bool isTrigger = false;
};

// Capsule verticale (personnages). Axe Y, demi-hauteur du cylindre + rayon.
struct CapsuleCollider {
    float halfHeight = 0.5f;    // partie cylindrique (sans les calottes)
    float radius = 0.3f;
    bool isTrigger = false;
};

} // namespace zenigh
