#pragma once
#include <memory>
#include <typeindex>
#include <unordered_map>
#include <vector>
#include "ecs/ComponentRegistry.h"
#include "ecs/EntityManager.h"
#include "ecs/System.h"

namespace zenigh {

class World {
public:
    EntityId CreateEntity() { return m_entities.Create(); }
    bool DestroyEntity(EntityId id);
    bool IsAlive(EntityId id) const noexcept { return m_entities.IsAlive(id); }
    std::size_t EntityCount() const noexcept { return m_entities.AliveCount(); }

    // Ajoute (ou remplace) un composant. Retourne nullptr si l'entité est morte.
    template <class T>
    T* Add(EntityId id, T component = {}) {
        if (!m_entities.IsAlive(id)) return nullptr;
        return GetOrCreatePool<T>().Add(id, std::move(component));
    }
    template <class T>
    T* Get(EntityId id) {
        auto* pool = FindPool<T>();
        return (pool && m_entities.IsAlive(id)) ? pool->Get(id) : nullptr;
    }
    template <class T>
    bool Has(EntityId id) const {
        auto it = m_pools.find(std::type_index(typeid(T)));
        return it != m_pools.end() && m_entities.IsAlive(id) && it->second->Has(id);
    }
    template <class T>
    bool Remove(EntityId id) {
        if (!Has<T>(id)) return false;
        FindPool<T>()->Remove(id);
        return true;
    }
    // f(EntityId, T&)
    template <class T, class F>
    void Each(F&& f) {
        if (auto* pool = FindPool<T>()) pool->ForEach(std::forward<F>(f));
    }

    void AddSystem(std::unique_ptr<System> system);
    void Update(double dt);

private:
    template <class T>
    ComponentPool<T>* FindPool() {
        auto it = m_pools.find(std::type_index(typeid(T)));
        return it == m_pools.end() ? nullptr : static_cast<ComponentPool<T>*>(it->second.get());
    }
    template <class T>
    ComponentPool<T>& GetOrCreatePool() {
        auto& slot = m_pools[std::type_index(typeid(T))];
        if (!slot) slot = std::make_unique<ComponentPool<T>>();
        return *static_cast<ComponentPool<T>*>(slot.get());
    }

    EntityManager m_entities;
    std::unordered_map<std::type_index, std::unique_ptr<IComponentPool>> m_pools;
    std::vector<std::unique_ptr<System>> m_systems;
};

} // namespace zenigh
