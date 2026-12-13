#pragma once
#include <string>
#include <vector>
#include "ecs/World.h"
#include "scene/Component.h"
#include "scene/Entity.h"
#include "scene/Hierarchy.h"
#include "scene/Transform.h"

namespace zenigh {

// Une scène = un World + un nom + l'ordre de création des entités.
//
// Format de sauvegarde (texte, séparateur tabulation, version 2) :
//   ZENIGH_SCENE <TAB> 2 <TAB> <nom de scène>
//   E   <TAB> <id> <TAB> <nom> <TAB> <parentId|0> <TAB> px py pz <TAB> rx ry rz <TAB> sx sy sz
//   M   <TAB> <id> <TAB> <primitive> <TAB> r g b <TAB> roughness <TAB> metallic <TAB> emR emG emB <TAB> visible [<TAB> meshPath]
//   L   <TAB> <id> <TAB> <type> <TAB> r g b <TAB> intensity <TAB> dx dy dz <TAB> range <TAB> enabled
//   C   <TAB> <id> <TAB> fovY <TAB> near <TAB> far <TAB> active
//   B   <TAB> <id> <TAB> hx hy hz <TAB> trigger
//   S   <TAB> <id> <TAB> radius <TAB> trigger
//   R   <TAB> <id> <TAB> vx vy vz <TAB> mass <TAB> gravity <TAB> static <TAB> restitution <TAB> friction <TAB> damping
// Les identifiants internes de sauvegarde sont des entiers séquentiels (le
// EntityId du runtime dépend des générations et n'est pas stable).
// Un fichier invalide est rejeté en entier : la scène en mémoire reste inchangée.
class Scene {
public:
    explicit Scene(std::string name = "Sans titre") : m_name(std::move(name)) {}

    static constexpr int kFormatVersion = 2;

    const std::string& Name() const noexcept { return m_name; }
    void SetName(std::string name) { m_name = std::move(name); }

    Entity CreateEntity(const std::string& name, EntityId parent = EntityId{});
    Entity MakeEntity(EntityId id);
    bool DestroyEntity(EntityId id);                  // détruit aussi les descendants
    Entity Find(const std::string& name);
    Entity Wrap(EntityId id) { return Entity(this, &m_world, id); }
    const std::vector<EntityId>& Entities() const noexcept { return m_order; }
    void Clear();

    bool SetParent(EntityId child, EntityId parent) { return Hierarchy::SetParent(m_world, child, parent); }
    Mat4 WorldMatrix(EntityId id) const { return Hierarchy::WorldMatrix(m_world, id); }

    World& GetWorld() noexcept { return m_world; }
    const World& GetWorld() const noexcept { return m_world; }

    bool Save(const std::string& path) const;
    bool Load(const std::string& path);

    // Crée une copie d'une entité et de ses descendants sous `parent`.
    // Les composants copiés sont : nom, Transform, rendu, lumière, caméra,
    // colliders, corps rigide, données de script, audio, animation.
    Entity Instantiate(const Entity& source, EntityId parent = EntityId{});

    // Reconstruit l'ordre de création à partir des composants (après chargement).
    void RebuildOrder();

private:
    Entity CreateEntityInternal(const std::string& name);

    std::string m_name;
    World m_world;
    std::vector<EntityId> m_order;
};

} // namespace zenigh
