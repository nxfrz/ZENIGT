#include "scene/Entity.h"
#include "scene/Component.h"
#include "scene/Hierarchy.h"
#include "scene/Scene.h"

namespace zenigh {

std::string Entity::Name() const {
    if (!IsValid()) return {};
    const auto* n = m_world->Get<NameComponent>(m_id);
    return n ? n->name : std::string{};
}

void Entity::SetName(const std::string& name) {
    if (!IsValid()) return;
    m_world->Add(m_id, NameComponent{name});
}

Vec3 Entity::WorldPosition() const {
    return IsValid() ? Hierarchy::WorldPosition(*m_world, m_id) : Vec3{};
}

bool Entity::SetPosition(const Vec3& worldPosition) {
    if (!IsValid()) return false;
    Transform* t = GetTransform();
    if (!t) return false;
    const EntityId parent = Hierarchy::ParentOf(*m_world, m_id);
    t->position = parent.IsNull()
                      ? worldPosition
                      : Hierarchy::WorldMatrix(*m_world, parent).Inverse().TransformPoint(worldPosition);
    return true;
}

Entity Entity::Parent() const {
    if (!IsValid()) return {};
    return Entity(m_scene, m_world, Hierarchy::ParentOf(*m_world, m_id));
}

void Entity::SetParent(Entity parent) {
    if (!IsValid()) return;
    Hierarchy::SetParent(*m_world, m_id, parent.m_world == m_world ? parent.m_id : EntityId{});
}

std::vector<Entity> Entity::Children() const {
    std::vector<Entity> out;
    if (!IsValid()) return out;
    if (const auto* kids = Hierarchy::ChildrenOf(*m_world, m_id))
        for (EntityId c : *kids) out.emplace_back(m_scene, m_world, c);
    return out;
}

} // namespace zenigh
