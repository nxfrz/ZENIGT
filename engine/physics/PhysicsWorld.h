#pragma once
#include <vector>
#include "ecs/World.h"
#include "physics/Collider.h"
#include "physics/Collision.h"
#include "physics/Joint.h"
#include "physics/RigidBody.h"
#include "scene/Transform.h"

namespace zenigh {

// Physique en translation : gravité, corps rigides, boîtes (AABB) et sphères,
// résolution de collisions par impulsions (rebond + frottement), triggers,
// raycasting et joints (distance, ressort). Pas de rotation des corps.
// Détection O(n²) sans broadphase.
class PhysicsWorld {
public:
    Vec3 gravity{0.0f, -9.81f, 0.0f};
    int solverIterations = 8;

    void Step(World& world, double dt);
    // Paires en chevauchement au dernier Step (triggers inclus, `trigger` == true).
    const std::vector<CollisionPair>& Collisions() const noexcept { return m_collisions; }

    // Rayon contre tous les colliders : retourne l'impact le plus proche.
    bool Raycast(World& world, const Ray& ray, float maxDistance, RaycastHit& hit,
                 bool includeTriggers = false) const;

    // Retournent un identifiant de joint (> 0), ou 0 si une entité est invalide.
    int AddDistanceJoint(World& world, EntityId a, EntityId b, float length);
    int AddSpringJoint(World& world, EntityId a, EntityId b, float restLength,
                       float stiffness, float damping);
    bool RemoveJoint(int handle);
    std::size_t JointCount() const noexcept { return m_joints.size(); }

private:
    std::vector<CollisionPair> m_collisions;
    std::vector<Joint> m_joints;
    int m_nextHandle = 1;
};

} // namespace zenigh
