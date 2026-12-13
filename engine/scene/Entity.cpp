#include "scene/Entity.h"
#include "scene/Component.h"
#include "scene/Scene.h"

namespace zenigh {

bool Entity::IsValid() const { return m_scene && m_scene->GetWorld().IsAlive(m_id); }

std::string Entity::Name() const {
    if (!IsValid()) return {};
    auto* n = m_scene->GetWorld().Get<NameComponent>(m_id);
    return n ? n->name : std::string{};
}

void Entity::SetName(const std::string& name) {
    if (!IsValid()) return;
    m_scene->GetWorld().Add(m_id, NameComponent{name});
}

Transform* Entity::GetTransform() {
    return IsValid() ? m_scene->GetWorld().Get<Transform>(m_id) : nullptr;
}

} // namespace zenigh
