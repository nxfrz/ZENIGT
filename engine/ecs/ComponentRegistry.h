#pragma once
#include <unordered_map>
#include <utility>
#include "ecs/EntityManager.h"

namespace zenigh {

struct IComponentPool {
    virtual ~IComponentPool() = default;
    virtual void Remove(EntityId id) = 0;
    virtual bool Has(EntityId id) const = 0;
};

// Stockage simple d'un type de composant (table de hachage par entité).
// Note V0.1 : pas encore optimisé pour le cache (sparse set / archetypes prévus).
// Ne pas ajouter/supprimer de composants de ce type pendant ForEach.
template <class T>
class ComponentPool final : public IComponentPool {
public:
    T* Add(EntityId id, T value) {
        auto [it, inserted] = m_data.try_emplace(id.Key(), std::move(value));
        if (!inserted) it->second = std::move(value);
        return &it->second;
    }
    T* Get(EntityId id) {
        auto it = m_data.find(id.Key());
        return it == m_data.end() ? nullptr : &it->second;
    }
    void Remove(EntityId id) override { m_data.erase(id.Key()); }
    bool Has(EntityId id) const override { return m_data.count(id.Key()) != 0; }
    template <class F>
    void ForEach(F&& f) {
        for (auto& [key, value] : m_data) f(EntityId::FromKey(key), value);
    }
    std::size_t Size() const noexcept { return m_data.size(); }

private:
    std::unordered_map<std::uint64_t, T> m_data;
};

} // namespace zenigh
