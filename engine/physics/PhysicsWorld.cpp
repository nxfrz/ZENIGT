#include "physics/PhysicsWorld.h"
#include <algorithm>
#include <limits>

namespace zenigh {

namespace {

struct Body {
    EntityId id;
    Transform* t = nullptr;
    RigidBody* rb = nullptr;    // nullptr = collider statique
    bool isBox = true;
    Vec3 half;
    float radius = 0.0f;
    bool trigger = false;
    float invMass = 0.0f;
};

bool Generate(const Body& a, const Body& b, Contact& c) {
    if (a.isBox && b.isBox)   return CollideBoxBox(a.t->position, a.half, b.t->position, b.half, c);
    if (!a.isBox && !b.isBox) return CollideSphereSphere(a.t->position, a.radius, b.t->position, b.radius, c);
    if (!a.isBox)             return CollideSphereBox(a.t->position, a.radius, b.t->position, b.half, c);
    if (!CollideSphereBox(b.t->position, b.radius, a.t->position, a.half, c)) return false;
    c.normal = -c.normal;                                   // on veut A -> B
    return true;
}

Vec3 VelocityOf(const Body& b) { return b.rb ? b.rb->velocity : Vec3{}; }

void Resolve(Body& a, Body& b, const Contact& c) {
    const float invSum = a.invMass + b.invMass;
    if (invSum <= 0.0f) return;

    // Correction de position (retire la pénétration, avec une petite tolérance).
    const float kSlop = 0.005f, kPercent = 0.8f;
    const float corr = std::max(c.penetration - kSlop, 0.0f) / invSum * kPercent;
    a.t->position -= c.normal * (corr * a.invMass);
    b.t->position += c.normal * (corr * b.invMass);

    const Vec3 rv = VelocityOf(b) - VelocityOf(a);
    const float vn = Dot(rv, c.normal);
    if (vn > 0.0f) return;                                   // déjà en séparation

    const float ra = a.rb ? a.rb->restitution : 0.0f, rb = b.rb ? b.rb->restitution : 0.0f;
    const float e = (-vn > 1.0f) ? std::max(ra, rb) : 0.0f;  // pas de rebond à faible vitesse
    const float jn = -(1.0f + e) * vn / invSum;
    const Vec3 impulse = c.normal * jn;
    if (a.rb && a.invMass > 0.0f) a.rb->velocity -= impulse * a.invMass;
    if (b.rb && b.invMass > 0.0f) b.rb->velocity += impulse * b.invMass;

    // Frottement de Coulomb.
    const Vec3 rv2 = VelocityOf(b) - VelocityOf(a);
    const Vec3 tangentVel = rv2 - c.normal * Dot(rv2, c.normal);
    const float tl = Length(tangentVel);
    if (tl < 1e-6f) return;
    const Vec3 tangent = tangentVel * (1.0f / tl);
    const float fa = a.rb ? a.rb->friction : 0.3f, fb = b.rb ? b.rb->friction : 0.3f;
    const float mu = std::sqrt(fa * fb);
    float jt = -Dot(rv2, tangent) / invSum;
    jt = std::clamp(jt, -jn * mu, jn * mu);
    const Vec3 fimp = tangent * jt;
    if (a.rb && a.invMass > 0.0f) a.rb->velocity -= fimp * a.invMass;
    if (b.rb && b.invMass > 0.0f) b.rb->velocity += fimp * b.invMass;
}

} // namespace

void PhysicsWorld::Step(World& world, double dt) {
    const float fdt = static_cast<float>(dt);

    // 1. Intégration (Euler semi-implicite : vitesse puis position).
    world.Each<RigidBody>([&](EntityId id, RigidBody& rb) {
        Transform* t = world.Get<Transform>(id);
        if (!t || rb.isStatic) return;
        if (rb.useGravity) rb.velocity += gravity * fdt;
        if (rb.linearDamping > 0.0f)
            rb.velocity = rb.velocity * std::max(0.0f, 1.0f - rb.linearDamping * fdt);
    });

    // 2. Joints : ressorts (forces) avant l'intégration des positions.
    for (auto it = m_joints.begin(); it != m_joints.end();) {
        if (!world.IsAlive(it->a) || !world.IsAlive(it->b)) { it = m_joints.erase(it); continue; }
        if (it->type == JointType::Spring && fdt > 0.0f) {
            Transform* ta = world.Get<Transform>(it->a);
            Transform* tb = world.Get<Transform>(it->b);
            RigidBody* ra = world.Get<RigidBody>(it->a);
            RigidBody* rb = world.Get<RigidBody>(it->b);
            if (ta && tb) {
                const Vec3 d = tb->position - ta->position;
                const float len = Length(d);
                if (len > 1e-6f) {
                    const Vec3 n = d * (1.0f / len);
                    const bool da = ra && !ra->isStatic, db = rb && !rb->isStatic;
                    const float relV = Dot((rb ? rb->velocity : Vec3{}) - (ra ? ra->velocity : Vec3{}), n);
                    const float f = it->stiffness * (len - it->length) + it->damping * relV;
                    if (da) ra->velocity += n * (f / ra->mass * fdt);
                    if (db) rb->velocity -= n * (f / rb->mass * fdt);
                }
            }
        }
        ++it;
    }

    world.Each<RigidBody>([&](EntityId id, RigidBody& rb) {
        Transform* t = world.Get<Transform>(id);
        if (!t || rb.isStatic) return;
        t->position += rb.velocity * fdt;
    });

    // 3. Collecte des colliders.
    std::vector<Body> bodies;
    auto fill = [&](Body& b, EntityId id) {
        b.id = id;
        b.t = world.Get<Transform>(id);
        b.rb = world.Get<RigidBody>(id);
        if (b.rb && !b.rb->isStatic && b.rb->mass > 0.0f) b.invMass = 1.0f / b.rb->mass;
    };
    world.Each<BoxCollider>([&](EntityId id, BoxCollider& c) {
        Body b; fill(b, id);
        if (!b.t) return;
        b.isBox = true; b.half = c.halfExtents; b.trigger = c.isTrigger;
        bodies.push_back(b);
    });
    world.Each<SphereCollider>([&](EntityId id, SphereCollider& c) {
        Body b; fill(b, id);
        if (!b.t) return;
        b.isBox = false; b.radius = c.radius; b.trigger = c.isTrigger;
        bodies.push_back(b);
    });

    // 4. Détection (rapport des paires) puis résolution itérative.
    m_collisions.clear();
    for (int iter = 0; iter < std::max(1, solverIterations); ++iter) {
        for (std::size_t i = 0; i < bodies.size(); ++i) {
            for (std::size_t j = i + 1; j < bodies.size(); ++j) {
                Body& a = bodies[i];
                Body& b = bodies[j];
                Contact c;
                if (!Generate(a, b, c)) continue;
                const bool trig = a.trigger || b.trigger;
                if (iter == 0) m_collisions.push_back({a.id, b.id, trig});
                if (!trig) Resolve(a, b, c);
            }
        }
        // Joints rigides : ramène la distance à `length`.
        for (const Joint& jt : m_joints) {
            if (jt.type != JointType::Distance) continue;
            Transform* ta = world.Get<Transform>(jt.a);
            Transform* tb = world.Get<Transform>(jt.b);
            if (!ta || !tb) continue;
            RigidBody* ra = world.Get<RigidBody>(jt.a);
            RigidBody* rb = world.Get<RigidBody>(jt.b);
            const float ima = (ra && !ra->isStatic && ra->mass > 0) ? 1.0f / ra->mass : 0.0f;
            const float imb = (rb && !rb->isStatic && rb->mass > 0) ? 1.0f / rb->mass : 0.0f;
            const float sum = ima + imb;
            if (sum <= 0.0f) continue;
            const Vec3 d = tb->position - ta->position;
            const float len = Length(d);
            if (len < 1e-6f) continue;
            const Vec3 n = d * (1.0f / len);
            const float err = len - jt.length;
            ta->position += n * (err * ima / sum);
            tb->position -= n * (err * imb / sum);
            // Annule la vitesse relative le long de la tige.
            const float relV = Dot((rb ? rb->velocity : Vec3{}) - (ra ? ra->velocity : Vec3{}), n);
            const float j = -relV / sum;
            if (ima > 0.0f) ra->velocity -= n * (j * ima);
            if (imb > 0.0f) rb->velocity += n * (j * imb);
        }
    }
}

bool PhysicsWorld::Raycast(World& world, const Ray& ray, float maxDistance, RaycastHit& hit,
                           bool includeTriggers) const {
    bool found = false;
    float best = maxDistance;
    auto consider = [&](EntityId id, bool hitOk, float t, const Vec3& n) {
        if (!hitOk || t > best) return;
        best = t; found = true;
        hit.entity = id; hit.distance = t; hit.normal = n;
    };
    world.Each<BoxCollider>([&](EntityId id, BoxCollider& c) {
        Transform* tr = world.Get<Transform>(id);
        if (!tr || (c.isTrigger && !includeTriggers)) return;
        float t = 0.0f; Vec3 n;
        const bool ok = RayBox(ray, tr->position, c.halfExtents, best, t, n);
        consider(id, ok, t, n);
    });
    world.Each<SphereCollider>([&](EntityId id, SphereCollider& c) {
        Transform* tr = world.Get<Transform>(id);
        if (!tr || (c.isTrigger && !includeTriggers)) return;
        float t = 0.0f; Vec3 n;
        const bool ok = RaySphere(ray, tr->position, c.radius, best, t, n);
        consider(id, ok, t, n);
    });
    if (found) hit.point = ray.origin + Normalized(ray.direction) * hit.distance;
    return found;
}

int PhysicsWorld::AddDistanceJoint(World& world, EntityId a, EntityId b, float length) {
    if (!world.IsAlive(a) || !world.IsAlive(b) || a == b || length < 0.0f) return 0;
    Joint j; j.handle = m_nextHandle++; j.type = JointType::Distance; j.a = a; j.b = b; j.length = length;
    m_joints.push_back(j);
    return j.handle;
}

int PhysicsWorld::AddSpringJoint(World& world, EntityId a, EntityId b, float restLength,
                                 float stiffness, float damping) {
    if (!world.IsAlive(a) || !world.IsAlive(b) || a == b || restLength < 0.0f) return 0;
    Joint j; j.handle = m_nextHandle++; j.type = JointType::Spring; j.a = a; j.b = b;
    j.length = restLength; j.stiffness = stiffness; j.damping = damping;
    m_joints.push_back(j);
    return j.handle;
}

bool PhysicsWorld::RemoveJoint(int handle) {
    auto it = std::remove_if(m_joints.begin(), m_joints.end(),
                             [&](const Joint& j) { return j.handle == handle; });
    if (it == m_joints.end()) return false;
    m_joints.erase(it, m_joints.end());
    return true;
}

} // namespace zenigh
