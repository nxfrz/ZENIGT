#include "physics/PhysicsWorld.h"
#include <utility>
#include "physics/Collider.h"
#include "physics/RigidBody.h"

namespace zenigh {

void PhysicsWorld::Step(World& world, double dt) {
    const float fdt = static_cast<float>(dt);
    world.Each<RigidBody>([&](EntityId id, RigidBody& rb) {
        Transform* t = world.Get<Transform>(id);
        if (!t || rb.isStatic) return;
        if (rb.useGravity) {
            rb.velocity.x += gravity.x * fdt;
            rb.velocity.y += gravity.y * fdt;
            rb.velocity.z += gravity.z * fdt;
        }
        t->position.x += rb.velocity.x * fdt;
        t->position.y += rb.velocity.y * fdt;
        t->position.z += rb.velocity.z * fdt;
    });

    std::vector<std::pair<EntityId, AABB>> boxes;
    world.Each<BoxCollider>([&](EntityId id, BoxCollider& c) {
        if (Transform* t = world.Get<Transform>(id))
            boxes.emplace_back(id, MakeAABB(t->position, c.halfExtents));
    });

    m_collisions.clear();
    for (std::size_t i = 0; i < boxes.size(); ++i)
        for (std::size_t j = i + 1; j < boxes.size(); ++j)
            if (Overlaps(boxes[i].second, boxes[j].second))
                m_collisions.push_back({boxes[i].first, boxes[j].first});
}

} // namespace zenigh
