#pragma once
#include <string>
#include <vector>
#include "ecs/World.h"
#include "scene/Component.h"
#include "scene/Entity.h"
#include "scene/Transform.h"

namespace zenigh {

// Une scène = un World + un nom + l'ordre de création des entités.
// Format de sauvegarde V0.1 : texte (voir ARCHITECTURE.md), versionné.
class Scene {
public:
    explicit Scene(std::string name = "Sans titre") : m_name(std::move(name)) {}

    const std::string& Name() const noexcept { return m_name; }
    void SetName(std::string name) { m_name = std::move(name); }

    Entity CreateEntity(const std::string& name);
    bool DestroyEntity(EntityId id);
    Entity Find(const std::string& name);
    Entity Wrap(EntityId id) { return Entity(this, id); }
    const std::vector<EntityId>& Entities() const noexcept { return m_order; }
    void Clear();

    World& GetWorld() noexcept { return m_world; }

    bool Save(const std::string& path) const;
    // En cas d'erreur, retourne false et laisse la scène inchangée.
    bool Load(const std::string& path);

private:
    std::string m_name;
    World m_world;
    std::vector<EntityId> m_order;
};

} // namespace zenigh
