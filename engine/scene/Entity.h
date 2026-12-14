#pragma once
#include <string>
#include <vector>
#include "ecs/EntityManager.h"
#include "ecs/World.h"
#include "math/Math.h"
#include "scene/Transform.h"

namespace zenigh {

class Scene;

// Poignée légère vers une entité d'une scène. Clé par valeur (EntityId), pas
// par pointeur : sûr face aux rechargements de scène et aux copies. Les accès
// aux composants passent par le World, ce qui permet d'utiliser Entity depuis
// n'importe quel module sans inclure Scene.
class Entity {
public:
    Entity() = default;
    Entity(Scene* scene, World* world, EntityId id) : m_scene(scene), m_world(world), m_id(id) {}

    bool IsValid() const { return m_world && m_world->IsAlive(m_id); }
    EntityId Id() const noexcept { return m_id; }
    Scene* GetScene() const noexcept { return m_scene; }

    std::string Name() const;
    void SetName(const std::string& name);

    Transform* GetTransform() {
        return IsValid() ? m_world->Get<Transform>(m_id) : nullptr;
    }
    const Transform* GetTransform() const {
        return IsValid() ? m_world->Get<Transform>(m_id) : nullptr;
    }
    bool SetPosition(const Vec3& worldPosition);
    Vec3 WorldPosition() const;

    Entity Parent() const;
    void SetParent(Entity parent);
    std::vector<Entity> Children() const;

    template <class T>
    T* Get() const {
        return IsValid() ? m_world->Get<T>(m_id) : nullptr;
    }
    template <class T>
    T* Add(T component = T{}) {
        return IsValid() ? m_world->Add(m_id, std::move(component)) : nullptr;
    }
    template <class T>
    bool Has() const {
        return IsValid() && m_world->Has<T>(m_id);
    }
    template <class T>
    bool Remove() {
        return IsValid() && m_world->Remove<T>(m_id);
    }

    bool operator==(const Entity& other) const noexcept {
        return m_world == other.m_world && m_id == other.m_id;
    }

private:
    Scene* m_scene = nullptr;
    World* m_world = nullptr;
    EntityId m_id{};
};

} // namespace zenigh
