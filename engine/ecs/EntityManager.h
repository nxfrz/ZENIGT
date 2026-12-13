#pragma once
#include <cstddef>
#include <cstdint>
#include <vector>

namespace zenigh {

// Identifiant d'entité avec génération : un ancien identifiant devient invalide
// quand l'entité est détruite, même si l'indice est réutilisé.
struct EntityId {
    static constexpr std::uint32_t kNull = 0xFFFFFFFFu;
    std::uint32_t index = kNull;
    std::uint32_t generation = 0;

    bool IsNull() const noexcept { return index == kNull; }
    std::uint64_t Key() const noexcept { return (std::uint64_t(generation) << 32) | index; }
    static EntityId FromKey(std::uint64_t k) noexcept {
        return EntityId{std::uint32_t(k & 0xFFFFFFFFu), std::uint32_t(k >> 32)};
    }
    friend bool operator==(const EntityId&, const EntityId&) = default;
};

class EntityManager {
public:
    EntityId Create();
    bool Destroy(EntityId id);
    bool IsAlive(EntityId id) const noexcept;
    std::size_t AliveCount() const noexcept { return m_aliveCount; }

private:
    std::vector<std::uint32_t> m_generations;
    std::vector<bool> m_alive;
    std::vector<std::uint32_t> m_free;
    std::size_t m_aliveCount = 0;
};

} // namespace zenigh
