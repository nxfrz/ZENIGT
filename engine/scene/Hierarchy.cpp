#include "scene/Hierarchy.h"
#include <algorithm>

namespace zenigh {
namespace {

bool HasParentCycle(const World& world, EntityId child, EntityId parent) {
    if (child == parent) return true;
    EntityId cur = parent;
    int guard = 0;
    while (!cur.IsNull() && guard++ < 100000) {
        if (cur == child) return true;
        const ParentComponent* pc = world.Get<ParentComponent>(cur);
        cur = pc ? pc->parent : EntityId{};
    }
    return false;
}

} // namespace

bool Hierarchy::SetParent(World& world, EntityId child, EntityId parent) {
    if (!world.IsAlive(child)) return false;
    if (!parent.IsNull() && !world.IsAlive(parent)) return false;
    if (!parent.IsNull() && HasParentCycle(world, child, parent)) return false;

    // Retire l'enfant de son ancien parent.
    if (ParentComponent* old = world.Get<ParentComponent>(child)) {
        if (ChildrenComponent* siblings = world.Get<ChildrenComponent>(old->parent)) {
            auto& list = siblings->children;
            for (std::size_t i = 0; i < list.size(); ++i)
                if (list[i] == child) { list.erase(list.begin() + static_cast<std::ptrdiff_t>(i)); break; }
        }
        world.Remove<ParentComponent>(child);
    }

    if (parent.IsNull()) return true;

    world.Add(child, ParentComponent{parent});
    if (ChildrenComponent* kids = world.Get<ChildrenComponent>(parent)) {
        for (EntityId c : kids->children) if (c == child) return true;
        kids->children.push_back(child);
    } else {
        world.Add(parent, ChildrenComponent{{child}});
    }
    return true;
}

EntityId Hierarchy::ParentOf(const World& world, EntityId child) {
    const ParentComponent* pc = world.Get<ParentComponent>(child);
    // Un parent détruit laisse un lien mort derrière lui ; le déclarer « aucun
    // parent » évite qu'un emplacement réutilisé fasse d'un enfant son propre
    // ancêtre dans l'éditeur.
    if (!pc || !world.IsAlive(pc->parent)) return EntityId{};
    return pc->parent;
}

const std::vector<EntityId>* Hierarchy::ChildrenOf(const World& world, EntityId parent) {
    const ChildrenComponent* cc = world.Get<ChildrenComponent>(parent);
    return cc ? &cc->children : nullptr;
}

bool Hierarchy::IsDescendant(const World& world, EntityId candidate, EntityId ancestor) {
    if (ancestor.IsNull() || candidate.IsNull()) return false;
    EntityId cur = candidate;
    int guard = 0;
    while (!cur.IsNull() && guard++ < 100000) {
        if (cur == ancestor) return true;
        const ParentComponent* pc = world.Get<ParentComponent>(cur);
        cur = pc ? pc->parent : EntityId{};
    }
    return false;
}

int Hierarchy::Depth(const World& world, EntityId id) {
    int depth = 0, guard = 0;
    EntityId cur = id;
    while (!cur.IsNull() && guard++ < 100000) {
        const ParentComponent* pc = world.Get<ParentComponent>(cur);
        if (!pc) break;
        cur = pc->parent;
        ++depth;
    }
    return depth;
}

Mat4 Hierarchy::WorldMatrix(const World& world, EntityId id) {
    const Transform* t = world.Get<Transform>(id);
    if (!t) return Mat4::Identity();
    Mat4 local = t->LocalMatrix();
    const ParentComponent* pc = world.Get<ParentComponent>(id);
    if (!pc) return local;
    return WorldMatrix(world, pc->parent) * local;
}

Vec3 Hierarchy::WorldPosition(const World& world, EntityId id) {
    return WorldMatrix(world, id).TransformPoint(Vec3{});
}

Vec3 Hierarchy::ToLocalPosition(const World& world, EntityId id, const Vec3& worldPosition) {
    const ParentComponent* pc = world.Get<ParentComponent>(id);
    if (!pc) return worldPosition;
    return WorldMatrix(world, pc->parent).Inverse().TransformPoint(worldPosition);
}

void Hierarchy::ComputeWorldMatrices(const World& world, const std::vector<EntityId>& order,
                                     std::unordered_map<std::uint64_t, Mat4>& out) {
    out.reserve(order.size());
    // Deux passes : les racines d'abord, puis les enfants (tri par profondeur
    // implicite via le parcours de la liste d'ordre, les parents étant créés
    // avant leurs enfants dans la pratique). Pour garantir l'ordre, on trie par
    // profondeur croissante.
    std::vector<std::pair<int, EntityId>> sorted;
    sorted.reserve(order.size());
    for (EntityId id : order) sorted.emplace_back(Depth(world, id), id);
    std::stable_sort(sorted.begin(), sorted.end(),
                     [](const auto& a, const auto& b) { return a.first < b.first; });
    for (const auto& [depth, id] : sorted) {
        const Transform* t = world.Get<Transform>(id);
        if (!t) continue;
        const Mat4 local = t->LocalMatrix();
        const ParentComponent* pc = world.Get<ParentComponent>(id);
        if (!pc) {
            out[id.Key()] = local;
        } else {
            auto it = out.find(pc->parent.Key());
            out[id.Key()] = (it != out.end() ? it->second : Mat4::Identity()) * local;
        }
    }
}

} // namespace zenigh
