#pragma once
#include "ecs/EntityManager.h"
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

struct CollisionPair { EntityId a, b; };

} // namespace zenigh
