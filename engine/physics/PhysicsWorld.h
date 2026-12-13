#pragma once
#include <vector>
#include "ecs/World.h"
#include "physics/Collision.h"
#include "scene/Transform.h"

namespace zenigh {

// V0.1 : intégration d'Euler + détection AABB O(n²).
// Pas encore de résolution de collision, de rotation ni de contraintes.
class PhysicsWorld {
public:
    Vec3 gravity{0.0f, -9.81f, 0.0f};

    void Step(World& world, double dt);
    const std::vector<CollisionPair>& Collisions() const noexcept { return m_collisions; }

private:
    std::vector<CollisionPair> m_collisions;
};

} // namespace zenigh
