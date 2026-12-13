#pragma once
#include <unordered_map>
#include <vector>
#include "ecs/World.h"
#include "math/Math.h"
#include "scene/Component.h"

namespace zenigh {

// Hiérarchie de scène : chaque entité peut avoir un parent et des enfants.
// Les transformations sont locales ; la matrice monde est le produit des
// matrices locales depuis la racine.
class Hierarchy {
public:
    // Attache child à parent (parent null = détache). Refuse les cycles.
    static bool SetParent(World& world, EntityId child, EntityId parent);
    static EntityId ParentOf(const World& world, EntityId child);
    static const std::vector<EntityId>* ChildrenOf(const World& world, EntityId parent);
    static bool IsDescendant(const World& world, EntityId candidate, EntityId ancestor);
    static int Depth(const World& world, EntityId id);

    // Matrice monde (TRS cumulés depuis la racine). O(profondeur).
    static Mat4 WorldMatrix(const World& world, EntityId id);
    static Vec3 WorldPosition(const World& world, EntityId id);
    // Position monde -> position locale dans le repère du parent.
    static Vec3 ToLocalPosition(const World& world, EntityId id, const Vec3& worldPosition);

    // Remplit un cache id.Key() -> matrice monde en parcourant la hiérarchie
    // depuis les racines (O(n)) au lieu de O(n * profondeur).
    static void ComputeWorldMatrices(const World& world, const std::vector<EntityId>& order,
                                     std::unordered_map<std::uint64_t, Mat4>& out);
};

} // namespace zenigh
