#pragma once
#include "ecs/EntityManager.h"
#include "math/Math.h"
#include "scene/Transform.h"

namespace zenigh {

struct AABB { Vec3 min, max; };

inline AABB MakeAABB(const Vec3& center, const Vec3& half) {
    return {{center.x - half.x, center.y - half.y, center.z - half.z},
            {center.x + half.x, center.y + half.y, center.z + half.z}};
}

// Boîte englobante d'une OBB (utilisée par le broadphase).
AABB AabbOfObb(const Vec3& center, const Vec3& half, const class Rotation3& rotation);

// Chevauchement strict (deux boîtes qui se touchent seulement ne comptent pas).
inline bool Overlaps(const AABB& a, const AABB& b) {
    return a.min.x < b.max.x && a.max.x > b.min.x &&
           a.min.y < b.max.y && a.max.y > b.min.y &&
           a.min.z < b.max.z && a.max.z > b.min.z;
}
inline bool Contains(const AABB& box, const Vec3& p) {
    return p.x >= box.min.x && p.x <= box.max.x && p.y >= box.min.y &&
           p.y <= box.max.y && p.z >= box.min.z && p.z <= box.max.z;
}
inline AABB Union(const AABB& a, const AABB& b) {
    return {Min(a.min, b.min), Max(a.max, b.max)};
}

struct CollisionPair { EntityId a, b; bool trigger = false; };

// Phase d'un contact pour les événements de collision envoyés aux scripts et à
// l'éditeur. `Stay` est émis à chaque pas tant que le contact persiste.
enum class CollisionPhase { Enter, Stay, Exit };

// Événement de collision complet (paire + point/normale de contact quand elle
// existe). Les sorties de contact n'ont pas de point (les formes ne se touchent
// plus) : point et normale sont alors à zéro.
struct CollisionEvent {
    EntityId a{};
    EntityId b{};
    CollisionPhase phase = CollisionPhase::Enter;
    bool trigger = false;
    Vec3 point{};               // point de contact en monde
    Vec3 normal{0, 1, 0};       // normale de A vers B
    float penetration = 0.0f;
    float relativeSpeed = 0.0f; // vitesse d'approche au moment du contact
};

// Contact entre deux formes. `normal` pointe de A vers B ; `penetration` > 0.
struct Contact {  // (usage interne)
    Vec3 normal{0, 1, 0};
    float penetration = 0.0f;
    Vec3 point{};               // point d'application approximatif (monde)
};

// Manifold : un contact peut avoir jusqu'à 4 points (une face de cube posée sur
// une autre). Un seul point au centre ne permet pas d'empiler : le couple est
// absent et les piles s'effondrent.
struct Manifold {
    Vec3 normal{0, 1, 0};       // de A vers B
    float penetration = 0.0f;
    int count = 0;
    Vec3 points[4]{};
    float depths[4]{};
};

struct Ray {
    Vec3 origin;
    Vec3 direction;             // n'a pas besoin d'être normalisée
};

struct RaycastHit {
    EntityId entity;
    float distance = 0.0f;
    Vec3 point;
    Vec3 normal;
};

// Rotation d'un collider : matrice 3x3 (extrait de la matrice monde).
struct Rotation3 {
    Mat3 basis;                 // colonnes = axes locaux dans le monde
    static Rotation3 FromMat4(const Mat4& m) { return {Mat3::FromMat4(m)}; }
    Vec3 AxisX() const { return {basis.m[0], basis.m[3], basis.m[6]}; }
    Vec3 AxisY() const { return {basis.m[1], basis.m[4], basis.m[7]}; }
    Vec3 AxisZ() const { return {basis.m[2], basis.m[5], basis.m[8]}; }
};

// --- Détection, formes orientées -------------------------------------------
bool CollideSphereSphere(const Vec3& ca, float ra, const Vec3& cb, float rb, Contact& out);
// A = sphère, B = boîte orientée.
bool CollideSphereObb(const Vec3& cs, float r, const Vec3& cb, const Vec3& half, const Rotation3& rot,
                      Contact& out);
// Boîtes orientées (SAT avec axes + arêtes croisées).
bool CollideObbObb(const Vec3& ca, const Vec3& ha, const Rotation3& ra,
                   const Vec3& cb, const Vec3& hb, const Rotation3& rb, Contact& out);

// Variante multi-points (jusqu'à 4 points) pour les paires boîte/boîte : la
// résolution a besoin du couple réel pour que les piles tiennent.
bool CollideObbObbManifold(const Vec3& ca, const Vec3& ha, const Rotation3& ra, const Vec3& cb,
                           const Vec3& hb, const Rotation3& rb, Manifold& out);
// A = sphère, B = capsule verticale.
bool CollideSphereCapsule(const Vec3& cs, float r, const Vec3& cc, float halfHeight, float cr,
                          Contact& out);
bool CollideCapsuleCapsule(const Vec3& ca, float ha, float ra, const Vec3& cb, float hb, float rb,
                           Contact& out);

// --- Ancienne API (boîtes alignées) conservée pour compatibilité ------------
inline bool CollideBoxBox(const Vec3& ca, const Vec3& ha, const Vec3& cb, const Vec3& hb, Contact& out) {
    return CollideObbObb(ca, ha, Rotation3{}, cb, hb, Rotation3{}, out);
}
inline bool CollideSphereBox(const Vec3& cs, float r, const Vec3& cb, const Vec3& hb, Contact& out) {
    return CollideSphereObb(cs, r, cb, hb, Rotation3{}, out);
}

// --- Raycasting -------------------------------------------------------------
bool RayBox(const Ray& ray, const Vec3& center, const Vec3& half, float maxDist, float& t, Vec3& normal);
bool RaySphere(const Ray& ray, const Vec3& center, float radius, float maxDist, float& t, Vec3& normal);
bool RayObb(const Ray& ray, const Vec3& center, const Vec3& half, const Rotation3& rot, float maxDist,
            float& t, Vec3& normal);
bool RayCapsule(const Ray& ray, const Vec3& center, float halfHeight, float radius, float maxDist,
                float& t, Vec3& normal);

} // namespace zenigh
