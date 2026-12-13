#pragma once
#include "ecs/EntityManager.h"
#include "physics/PhysicsMath.h"
#include "scene/Transform.h"

namespace zenigh {

struct AABB { Vec3 min, max; };

inline AABB MakeAABB(const Vec3& center, const Vec3& half) {
    return {{center.x - half.x, center.y - half.y, center.z - half.z},
            {center.x + half.x, center.y + half.y, center.z + half.z}};
}

// Chevauchement strict (deux boîtes qui se touchent seulement ne comptent pas).
inline bool Overlaps(const AABB& a, const AABB& b) {
    return a.min.x < b.max.x && a.max.x > b.min.x &&
           a.min.y < b.max.y && a.max.y > b.min.y &&
           a.min.z < b.max.z && a.max.z > b.min.z;
}

struct CollisionPair { EntityId a, b; bool trigger = false; };

// Contact entre deux formes. `normal` pointe de A vers B ; `penetration` > 0.
struct Contact { Vec3 normal; float penetration = 0.0f; };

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

bool CollideBoxBox(const Vec3& ca, const Vec3& ha, const Vec3& cb, const Vec3& hb, Contact& out);
bool CollideSphereSphere(const Vec3& ca, float ra, const Vec3& cb, float rb, Contact& out);
// A = sphère, B = boîte.
bool CollideSphereBox(const Vec3& cs, float r, const Vec3& cb, const Vec3& hb, Contact& out);

// Intersection rayon/forme, distance mesurée le long d'une direction normalisée.
bool RayBox(const Ray& ray, const Vec3& center, const Vec3& half, float maxDist, float& t, Vec3& normal);
bool RaySphere(const Ray& ray, const Vec3& center, float radius, float maxDist, float& t, Vec3& normal);

} // namespace zenigh
