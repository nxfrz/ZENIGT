#pragma once
#include "scene/Transform.h"

namespace zenigh {

// Boîte alignée sur les axes du monde (la rotation de l'entité est ignorée).
struct BoxCollider {
    Vec3 halfExtents{0.5f, 0.5f, 0.5f};
    bool isTrigger = false;     // détecte sans réagir physiquement
};

struct SphereCollider {
    float radius = 0.5f;
    bool isTrigger = false;
};

} // namespace zenigh
