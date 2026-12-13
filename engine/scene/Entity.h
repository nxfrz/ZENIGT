#pragma once
#include <string>
#include "ecs/EntityManager.h"
#include "scene/Transform.h"

namespace zenigh {

class Scene;

// Poignée légère vers une entité d'une scène.
class Entity {
public:
    Entity() = default;
    Entity(Scene* scene, EntityId id) : m_scene(scene), m_id(id) {}

    bool IsValid() const;
    EntityId Id() const noexcept { return m_id; }
    std::string Name() const;
    void SetName(const std::string& name);
    Transform* GetTransform();

private:
    Scene* m_scene = nullptr;
    EntityId m_id{};
};

} // namespace zenigh
