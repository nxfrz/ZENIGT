#pragma once
#include <cstddef>
#include <memory>
#include <typeindex>
#include <unordered_map>
#include <utility>
#include <vector>
#include "ecs/ComponentRegistry.h"
#include "ecs/EntityManager.h"
#include "ecs/System.h"

namespace zenigh {

// Monde ECS : entités (indice + génération) et composants en sparse sets.
//
// Itération :
//   Each<T>(f)          -> f(EntityId, T&)
//   Each<A,B>(f)        -> f(EntityId, A&, B&)   (itère le plus petit pool, O(min))
//   Each<A,B,C>(f)      -> f(EntityId, A&, B&, C&)
//
// Les modifications structurelles (Create/Destroy/Add/Remove) doivent être
// différées pendant une itération ; les systèmes les appliquent hors de Each.
class World {
public:
    EntityId CreateEntity() { return m_entities.Create(); }
    bool DestroyEntity(EntityId id);
    bool IsAlive(EntityId id) const noexcept { return m_entities.IsAlive(id); }
    std::size_t EntityCount() const noexcept { return m_entities.AliveCount(); }
    void Clear();

    // Ajoute (ou remplace) un composant. Retourne nullptr si l'entité est morte.
    template <class T>
    T* Add(EntityId id, T component = T{}) {
        if (!m_entities.IsAlive(id)) return nullptr;
        return GetOrCreatePool<T>().Add(id, std::move(component));
    }

    template <class T>
    T* Get(EntityId id) {
        auto* pool = FindPool<T>();
        return (pool && m_entities.IsAlive(id)) ? pool->Get(id) : nullptr;
    }
    template <class T>
    const T* Get(EntityId id) const {
        auto* pool = FindPool<T>();
        return (pool && m_entities.IsAlive(id)) ? pool->Get(id) : nullptr;
    }

    template <class T>
    bool Has(EntityId id) const {
        const auto* pool = FindPool<T>();
        return pool != nullptr && m_entities.IsAlive(id) && pool->Has(id);
    }

    template <class T>
    bool Remove(EntityId id) {
        auto* pool = FindPool<T>();
        if (!pool || !m_entities.IsAlive(id)) return false;
        if (!pool->Has(id)) return false;
        pool->Remove(id);
        return true;
    }

    template <class T>
    std::size_t Count() const {
        const auto* pool = FindPool<T>();
        return pool ? pool->Size() : 0;
    }

    template <class T, class F>
    void Each(F&& f) {
        if (auto* pool = FindPool<T>()) pool->ForEach(std::forward<F>(f));
    }

    template <class A, class B, class F>
    void Each(F&& f) {
        ComponentPool<A>* pa = FindPool<A>();
        ComponentPool<B>* pb = FindPool<B>();
        if (!pa || !pb) return;
        if (pa->Size() <= pb->Size()) {
            pa->ForEach([&](EntityId id, A& a) {
                if (B* b = pb->Get(id)) f(id, a, *b);
            });
        } else {
            pb->ForEach([&](EntityId id, B& b) {
                if (A* a = pa->Get(id)) f(id, *a, b);
            });
        }
    }

    template <class A, class B, class C, class F>
    void Each(F&& f) {
        ComponentPool<A>* pa = FindPool<A>();
        ComponentPool<B>* pb = FindPool<B>();
        ComponentPool<C>* pc = FindPool<C>();
        if (!pa || !pb || !pc) return;
        pa->ForEach([&](EntityId id, A& a) {
            B* b = pb->Get(id);
            C* c = pc->Get(id);
            if (b && c) f(id, a, *b, *c);
        });
    }

    void AddSystem(std::unique_ptr<System> system);
    void Update(double dt);

private:
    template <class T>
    ComponentPool<T>* FindPool() const {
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
