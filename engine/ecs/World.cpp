#include "ecs/World.h"

namespace zenigh {

bool World::DestroyEntity(EntityId id) {
    if (!m_entities.IsAlive(id)) return false;
    for (auto& [type, pool] : m_pools) pool->Remove(id);
    return m_entities.Destroy(id);
}

void World::AddSystem(std::unique_ptr<System> system) {
    if (system) m_systems.push_back(std::move(system));
}

void World::Update(double dt) {
    for (std::size_t i = 0; i < m_systems.size(); ++i) m_systems[i]->Update(*this, dt);
}

void World::Clear() {
    m_systems.clear();
    for (auto& [type, pool] : m_pools) pool->Clear();
    m_entities = EntityManager{};
}

} // namespace zenigh
