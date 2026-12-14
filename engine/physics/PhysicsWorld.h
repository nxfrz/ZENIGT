#pragma once
#include <cstdint>
#include <vector>
#include "ecs/World.h"
#include "physics/Collider.h"
#include "physics/Collision.h"
#include "physics/Joint.h"
#include "physics/RigidBody.h"
#include "scene/Transform.h"

namespace zenigh {

// Physique 3D : gravité, corps rigides (translation + rotation), boîtes
// orientées (OBB), sphères, capsules, résolution par impulsions (rebond +
// frottement), triggers, raycasting, joints (distance, ressort) et
// broadphase par grille spatiale (au lieu de O(n²)).
//
// Limites assumées : pas de CCD (objets très rapides peuvent traverser),
// inertie angulaire approximée par une sphère équivalente.
class PhysicsWorld {
public:
    Vec3 gravity{0.0f, -9.81f, 0.0f};
    int solverIterations = 8;
    int substeps = 1;                 // sous-pas de simulation par Step
    bool useBroadphase = true;        // false = O(n²) (utile pour comparer)
    float cellSize = 2.0f;            // taille de cellule de la grille
    float maxLinearVelocity = 200.0f; // garde-fou anti-explosion
    float maxAngularVelocity = 40.0f;

    void Step(World& world, double dt);
    // Paires en chevauchement au dernier Step (triggers inclus, `trigger` == true).
    const std::vector<CollisionPair>& Collisions() const noexcept { return m_collisions; }
    // Nombre de paires testées au dernier Step (statistiques éditeur).
    std::uint32_t LastPairCount() const noexcept { return m_lastPairs; }

    // Événements de collision du dernier Step : Enter (nouveau contact),
    // Stay (contact persistant, avec point/normale) et Exit (contact terminé).
    const std::vector<CollisionEvent>& Events() const noexcept { return m_events; }
    // `true` si les deux entités étaient en contact au dernier Step.
    bool InContact(EntityId a, EntityId b) const;

    // Rayon contre tous les colliders : retourne l'impact le plus proche.
    bool Raycast(World& world, const Ray& ray, float maxDistance, RaycastHit& hit,
                 bool includeTriggers = false) const;
    // Variante filtrée par entité (utile pour ignorer le joueur).
    bool Raycast(World& world, const Ray& ray, float maxDistance, RaycastHit& hit, EntityId ignore,
                 bool includeTriggers = false) const;

    // Retournent un identifiant de joint (> 0), ou 0 si une entité est invalide.
    int AddDistanceJoint(World& world, EntityId a, EntityId b, float length);
    int AddSpringJoint(World& world, EntityId a, EntityId b, float restLength, float stiffness,
                       float damping);
    bool RemoveJoint(int handle);
    std::size_t JointCount() const noexcept { return m_joints.size(); }

private:
    void StepInternal(World& world, float dt);

    std::vector<CollisionPair> m_collisions;
    std::vector<CollisionEvent> m_events;
    // Contacts du pas précédent, indexés par paire ordonnée : permet Enter/Exit.
    std::vector<std::pair<std::uint64_t, CollisionPair>> m_previousContacts;
    std::vector<Joint> m_joints;
    std::uint32_t m_lastPairs = 0;
    int m_nextHandle = 1;
};

} // namespace zenigh
