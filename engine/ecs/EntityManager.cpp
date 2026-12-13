#include "ecs/EntityManager.h"

namespace zenigh {

EntityId EntityManager::Create() {
    std::uint32_t index;
    if (!m_free.empty()) {
        index = m_free.back();
        m_free.pop_back();
        m_alive[index] = true;
    } else {
        index = static_cast<std::uint32_t>(m_generations.size());
        m_generations.push_back(0);
        m_alive.push_back(true);
    }
    ++m_aliveCount;
    return EntityId{index, m_generations[index]};
}

bool EntityManager::IsAlive(EntityId id) const noexcept {
    return !id.IsNull() && id.index < m_generations.size() &&
           m_alive[id.index] && m_generations[id.index] == id.generation;
}

bool EntityManager::Destroy(EntityId id) {
    if (!IsAlive(id)) return false;
    m_alive[id.index] = false;
    ++m_generations[id.index];
    m_free.push_back(id.index);
    --m_aliveCount;
    return true;
}

} // namespace zenigh
