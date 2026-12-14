#pragma once
#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>
#include "ecs/EntityManager.h"

namespace zenigh {

struct IComponentPool {
    virtual ~IComponentPool() = default;
    virtual void Remove(EntityId id) = 0;
    virtual bool Has(EntityId id) const = 0;
    virtual std::size_t Size() const noexcept = 0;
    virtual void Clear() = 0;
};

// Pool en « sparse set » : stockage dense contigu (bonne localité de cache),
// index inverse creux pour retrouver un composant en O(1).
//   sparse[entityIndex] = position dans le tableau dense + 1 (0 = absent)
// La génération de l'identifiant est vérifiée : un EntityId périmé ne retrouve
// jamais le composant d'une entité qui a réutilisé son indice.
// Ne pas ajouter/supprimer de composants de ce type pendant ForEach : les
// systèmes doivent différer leurs modifications (voir World::Each).
template <class T>
class ComponentPool final : public IComponentPool {
public:
    T* Add(EntityId id, T value) {
        if (id.IsNull()) return nullptr;
        const std::uint32_t index = id.index;
        if (sparse_.size() <= index) sparse_.resize(static_cast<std::size_t>(index) + 1, 0);
        const std::uint32_t slot = sparse_[index];
        if (slot != 0) {
            const std::size_t d = slot - 1;
            if (generation_[d] == id.generation) {
                dense_[d] = std::move(value);     // remplacement en place
                return &dense_[d];
            }
            removeAt(d);                          // entité recyclée : on remplace l'ancien
            sparse_[index] = 0;
        }
        dense_.push_back(std::move(value));
        entity_.push_back(index);
        generation_.push_back(id.generation);
        sparse_[index] = static_cast<std::uint32_t>(dense_.size());
        return &dense_.back();
    }

    T* Get(EntityId id) {
        const std::size_t d = findDense(id);
        return d == kNpos ? nullptr : &dense_[d];
    }
    const T* Get(EntityId id) const {
        const std::size_t d = findDense(id);
        return d == kNpos ? nullptr : &dense_[d];
    }

    void Remove(EntityId id) override {
        const std::size_t d = findDense(id);
        if (d == kNpos) return;
        removeAt(d);
        sparse_[id.index] = 0;
    }

    bool Has(EntityId id) const override { return findDense(id) != kNpos; }
    std::size_t Size() const noexcept override { return dense_.size(); }

    void Clear() override {
        sparse_.clear();
        dense_.clear();
        entity_.clear();
        generation_.clear();
    }

    // f(EntityId, T&) sur les composants vivants, dans l'ordre du stockage dense.
    template <class F>
    void ForEach(F&& f) {
        const std::size_t n = dense_.size();
        for (std::size_t i = 0; i < n; ++i)
            f(EntityId{entity_[i], generation_[i]}, dense_[i]);
    }

    // Accès direct au stockage dense (rendu, sérialisation, debug).
    const std::vector<EntityId> EntityIds() const {
        std::vector<EntityId> ids;
        ids.reserve(dense_.size());
        for (std::size_t i = 0; i < dense_.size(); ++i) ids.push_back(EntityId{entity_[i], generation_[i]});
        return ids;
    }
    const std::vector<T>& Data() const noexcept { return dense_; }
    std::vector<T>& Data() noexcept { return dense_; }

private:
    static constexpr std::size_t kNpos = static_cast<std::size_t>(-1);

    std::size_t findDense(EntityId id) const {
        if (id.IsNull() || id.index >= sparse_.size()) return kNpos;
        const std::uint32_t slot = sparse_[id.index];
        if (slot == 0) return kNpos;
        const std::size_t d = slot - 1;
        if (d >= dense_.size() || generation_[d] != id.generation) return kNpos;
        return d;
    }

    void removeAt(std::size_t d) {
        const std::size_t last = dense_.size() - 1;
        if (d != last) {
            dense_[d] = std::move(dense_[last]);
            entity_[d] = entity_[last];
            generation_[d] = generation_[last];
            sparse_[entity_[d]] = static_cast<std::uint32_t>(d + 1);
        }
        dense_.pop_back();
        entity_.pop_back();
        generation_.pop_back();
    }

    std::vector<std::uint32_t> sparse_;      // indice d'entité -> position dense + 1
    std::vector<std::uint32_t> entity_;      // dense -> indice d'entité
    std::vector<std::uint32_t> generation_;  // dense -> génération
    std::vector<T> dense_;                   // dense -> composant
};

} // namespace zenigh
