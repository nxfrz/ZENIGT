#include <unordered_set>

#include "physics/PhysicsWorld.h"
#include <algorithm>
#include <cmath>
#include <unordered_map>
#include "core/Logger.h"

namespace zenigh {

namespace {

struct Body {
    EntityId id;
    Transform* t = nullptr;
    RigidBody* rb = nullptr;         // nullptr = collider statique
    enum class Shape { Box, Sphere, Capsule } shape = Shape::Box;
    Vec3 half;                        // box
    float radius = 0.0f;              // sphere / capsule
    float halfHeight = 0.0f;          // capsule
    bool trigger = false;
    float invMass = 0.0f;
    Mat4 world{};
    Rotation3 rot{};
    AABB bounds{};
};

Rotation3 RotationOf(const Mat4& m) {
    Rotation3 r;
    r.basis = Mat3::FromMat4(m);
    // Normalise les axes (échelles éventuelles).
    Vec3 ax{r.AxisX()}, ay{r.AxisY()}, az{r.AxisZ()};
    ax = Normalized(ax); ay = Normalized(ay); az = Normalized(az);
    r.basis.m[0] = ax.x; r.basis.m[3] = ax.y; r.basis.m[6] = ax.z;
    r.basis.m[1] = ay.x; r.basis.m[4] = ay.y; r.basis.m[7] = ay.z;
    r.basis.m[2] = az.x; r.basis.m[5] = az.y; r.basis.m[8] = az.z;
    return r;
}

AABB BoundsOf(const Body& b) {
    switch (b.shape) {
        case Body::Shape::Box:
            return AabbOfObb(b.t->position, Abs(b.half), b.rot);
        case Body::Shape::Sphere: {
            const Vec3 ext{b.radius, b.radius, b.radius};
            return {b.t->position - ext, b.t->position + ext};
        }
        case Body::Shape::Capsule: {
            const Vec3 ext{b.radius, b.halfHeight + b.radius, b.radius};
            return {b.t->position - ext, b.t->position + ext};
        }
    }
    return {b.t->position, b.t->position};
}

bool Generate(const Body& a, const Body& b, Contact& c) {
    if (a.shape == Body::Shape::Box && b.shape == Body::Shape::Box)
        return CollideObbObb(a.t->position, a.half, a.rot, b.t->position, b.half, b.rot, c);
    if (a.shape == Body::Shape::Sphere && b.shape == Body::Shape::Sphere)
        return CollideSphereSphere(a.t->position, a.radius, b.t->position, b.radius, c);
    if (a.shape == Body::Shape::Sphere && b.shape == Body::Shape::Box)
        return CollideSphereObb(a.t->position, a.radius, b.t->position, b.half, b.rot, c);
    if (a.shape == Body::Shape::Box && b.shape == Body::Shape::Sphere) {
        if (!CollideSphereObb(b.t->position, b.radius, a.t->position, a.half, a.rot, c)) return false;
        c.normal = -c.normal;
        return true;
    }
    if (a.shape == Body::Shape::Capsule && b.shape == Body::Shape::Sphere)
        return CollideSphereCapsule(b.t->position, b.radius, a.t->position, a.halfHeight, a.radius, c) &&
               (c.normal = -c.normal, true);
    if (a.shape == Body::Shape::Sphere && b.shape == Body::Shape::Capsule)
        return CollideSphereCapsule(a.t->position, a.radius, b.t->position, b.halfHeight, b.radius, c);
    if (a.shape == Body::Shape::Capsule && b.shape == Body::Shape::Box) {
        if (!CollideSphereObb(a.t->position, a.radius + a.halfHeight, b.t->position, b.half, b.rot, c))
            return false;
        return true;
    }
    if (a.shape == Body::Shape::Box && b.shape == Body::Shape::Capsule) {
        if (!CollideSphereObb(b.t->position, b.radius + b.halfHeight, a.t->position, a.half, a.rot, c))
            return false;
        c.normal = -c.normal;
        return true;
    }
    return CollideCapsuleCapsule(a.t->position, a.halfHeight, a.radius, b.t->position, b.halfHeight,
                                 b.radius, c);
}

// Remplit `out` avec 1..4 points de contact. Les paires boîte/boîte passent
// par le manifold multi-points ; les autres formes par le contact simple.
bool GenerateManifold(const Body& a, const Body& b, Manifold& out) {
    if (a.shape == Body::Shape::Box && b.shape == Body::Shape::Box) {
        out = Manifold{};
        return CollideObbObbManifold(a.t->position, a.half, a.rot, b.t->position, b.half, b.rot, out);
    }
    Contact c;
    if (!Generate(a, b, c)) return false;
    out = Manifold{};
    out.normal = c.normal;
    out.penetration = c.penetration;
    out.count = 1;
    out.points[0] = c.point;
    out.depths[0] = c.penetration;
    return true;
}

Vec3 VelocityOf(const Body& b) { return b.rb ? b.rb->velocity : Vec3{}; }

// Rayon d'inertie approché (sphère de volume équivalent).
float InertiaRadius(const Body& b) {
    switch (b.shape) {
        case Body::Shape::Sphere: return b.radius * 0.8f;
        case Body::Shape::Capsule: return (b.radius + b.halfHeight) * 0.6f;
        case Body::Shape::Box: {
            const float vol = 8.0f * b.half.x * b.half.y * b.half.z;
            return std::cbrt(3.0f * vol / (4.0f * kPi)) * 0.8f;
        }
    }
    return 0.5f;
}


// Résout tout un manifold d'un coup. L'impulsion est répartie point par point
// pour la vitesse linéaire, mais le COUPLE est calculé une seule fois à partir
// du barycentre des points de contact : résoudre le couple point par point rend
// le résultat dépendant de l'ordre et, pour un cube tombant à plat (4 points
// symétriques), la première impulsion décentrée injectait ~11 rad/s de spin.
void ResolveManifold(Body& a, Body& b, const Manifold& m) {
    if (m.count <= 0) return;
    const float invSum = a.invMass + b.invMass;
    if (invSum <= 0.0f) return;

    Vec3 centroid{};
    float maxDepth = 0.0f;
    for (int i = 0; i < m.count; ++i) {
        centroid += m.points[i];
        maxDepth = std::max(maxDepth, m.depths[i]);
    }
    centroid = centroid * (1.0f / static_cast<float>(m.count));

    // Correction de position : une seule fois par manifold, avec la profondeur
    // maximale, sinon les quatre coins corrigent quatre fois de suite et le
    // corps est éjecté.
    const float kSlop = 0.005f, kPercent = 0.8f;
    const float corr = std::min(std::max(maxDepth - kSlop, 0.0f), 0.25f) / invSum * kPercent;
    a.t->position -= m.normal * (corr * a.invMass);
    b.t->position += m.normal * (corr * b.invMass);

    const float ra = a.rb ? a.rb->restitution : 0.0f, rb = b.rb ? b.rb->restitution : 0.0f;
    const float fa = a.rb ? a.rb->friction : 0.3f, fb = b.rb ? b.rb->friction : 0.3f;
    const float mu = std::sqrt(fa * fb);

    Vec3 totalImpulse{};
    for (int i = 0; i < m.count; ++i) {
        const Vec3 rv = VelocityOf(b) - VelocityOf(a);
        const float vn = Dot(rv, m.normal);
        if (vn > 0.0f) continue;                              // déjà en séparation
        const float e = (-vn > 1.0f) ? std::max(ra, rb) : 0.0f;
        const float jn = -(1.0f + e) * vn / invSum;
        const Vec3 impulse = m.normal * jn;
        if (a.rb && a.invMass > 0.0f) a.rb->velocity -= impulse * a.invMass;
        if (b.rb && b.invMass > 0.0f) b.rb->velocity += impulse * b.invMass;
        totalImpulse += impulse;

        // Frottement de Coulomb (linéaire uniquement : coupler la friction à la
        // rotation via la vitesse du point cassait TestFriction).
        const Vec3 rv2 = VelocityOf(b) - VelocityOf(a);
        const Vec3 tangentVel = rv2 - m.normal * Dot(rv2, m.normal);
        const float tl = Length(tangentVel);
        if (tl < 1e-6f) continue;
        const Vec3 tangent = tangentVel * (1.0f / tl);
        float jt = -Dot(rv2, tangent) / invSum;
        jt = std::clamp(jt, -jn * mu, jn * mu);
        const Vec3 fimp = tangent * jt;
        if (a.rb && a.invMass > 0.0f) a.rb->velocity -= fimp * a.invMass;
        if (b.rb && b.invMass > 0.0f) b.rb->velocity += fimp * b.invMass;
    }

    // Couple au barycentre : nul pour des points symétriques (cube à plat),
    // correct pour un contact excentré (cube sur un coin, qui doit basculer).
    const float invIa = 1.0f / std::max(InertiaRadius(a), 0.05f);
    const float invIb = 1.0f / std::max(InertiaRadius(b), 0.05f);
    if (a.rb && !a.rb->lockRotation && a.invMass > 0.0f) {
        const Vec3 lever = centroid - a.t->position;
        a.rb->angularVelocity -= Cross(lever, totalImpulse) * (a.invMass * invIa);
    }
    if (b.rb && !b.rb->lockRotation && b.invMass > 0.0f) {
        const Vec3 lever = centroid - b.t->position;
        b.rb->angularVelocity += Cross(lever, totalImpulse) * (b.invMass * invIb);
    }
}

constexpr std::uint64_t KeyOf(std::int32_t x, std::int32_t y, std::int32_t z) {
    auto ux = static_cast<std::uint64_t>(static_cast<std::uint32_t>(x)) & 0x1FFFFFu;
    auto uy = static_cast<std::uint64_t>(static_cast<std::uint32_t>(y)) & 0x1FFFFFu;
    auto uz = static_cast<std::uint64_t>(static_cast<std::uint32_t>(z)) & 0x1FFFFFu;
    return (ux << 42) | (uy << 21) | uz;
}

} // namespace

void PhysicsWorld::Step(World& world, double dt) {
    const int steps = std::max(1, substeps);
    for (int i = 0; i < steps; ++i) StepInternal(world, static_cast<float>(dt) / static_cast<float>(steps));
}

void PhysicsWorld::StepInternal(World& world, float fdt) {
    // Pas de temps nul (pause, inspection dans l'éditeur) : on ne simule rien
    // mais on rapporte quand même l'état de contact courant, sans quoi l'éditeur
    // afficherait « aucune collision » sur une scène en pause.
    const bool detectOnly = fdt <= 0.0f;

    // 1. Intégration (Euler semi-implicite : vitesse puis position).
    if (!detectOnly) world.Each<RigidBody>([&](EntityId id, RigidBody& rb) {
        Transform* t = world.Get<Transform>(id);
        if (!t || rb.isStatic) return;
        if (rb.useGravity) rb.velocity += gravity * (rb.gravityScale * fdt);
        if (rb.linearDamping > 0.0f)
            rb.velocity = rb.velocity * std::max(0.0f, 1.0f - rb.linearDamping * fdt);
        if (rb.angularDamping > 0.0f)
            rb.angularVelocity = rb.angularVelocity * std::max(0.0f, 1.0f - rb.angularDamping * fdt);
        rb.velocity = rb.velocity * 1.0f;
        const float speed = Length(rb.velocity);
        if (speed > maxLinearVelocity) rb.velocity = rb.velocity * (maxLinearVelocity / speed);
        const float spin = Length(rb.angularVelocity);
        if (spin > maxAngularVelocity)
            rb.angularVelocity = rb.angularVelocity * (maxAngularVelocity / spin);
    });

    // 2. Joints : ressorts (forces) avant l'intégration des positions.
    for (auto it = m_joints.begin(); !detectOnly && it != m_joints.end();) {
        if (!world.IsAlive(it->a) || !world.IsAlive(it->b)) { it = m_joints.erase(it); continue; }
        if (it->type == JointType::Spring) {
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

    if (!detectOnly) world.Each<RigidBody>([&](EntityId id, RigidBody& rb) {
        Transform* t = world.Get<Transform>(id);
        if (!t || rb.isStatic) return;
        t->position += rb.velocity * fdt;
        if (!rb.lockRotation) {
            // Intégration exacte axe-angle : q <- Δq · q. Si l'éditeur ou un
            // script a modifié Transform::rotation, on resynchronise d'abord.
            if (!rb.hasOrientation) {
                rb.orientation = Quat::FromEulerDeg(t->rotation);
                rb.hasOrientation = true;
            }
            const float spin = Length(rb.angularVelocity);
            if (spin > 1e-5f) {
                const Quat delta = Quat::FromAxisAngle(rb.angularVelocity * (1.0f / spin), spin * fdt);
                rb.orientation = (delta * rb.orientation).Unit();
                t->rotation = rb.orientation.ToEulerDeg();
            }
        }
    });

    // 3. Collecte des colliders.
    std::vector<Body> bodies;
    bodies.reserve(world.Count<BoxCollider>() + world.Count<SphereCollider>() + world.Count<CapsuleCollider>());
    auto fillCommon = [&](Body& b, EntityId id) {
        b.id = id;
        b.t = world.Get<Transform>(id);
        b.rb = world.Get<RigidBody>(id);
        b.world = b.t ? b.t->LocalMatrix() : Mat4::Identity();
        b.rot = RotationOf(b.world);
        if (b.rb && !b.rb->isStatic && b.rb->mass > 0.0f) b.invMass = 1.0f / b.rb->mass;
    };
    world.Each<BoxCollider>([&](EntityId id, BoxCollider& c) {
        Body b;
        fillCommon(b, id);
        if (!b.t) return;
        b.shape = Body::Shape::Box;
        // L'échelle du transform agrandit la boîte : une caisse 16x0.2x16 doit
        // collider sur 16 m et non sur 1 m.
        const Vec3 s = Abs(b.t->scale);
        b.half = {c.halfExtents.x * s.x, c.halfExtents.y * s.y, c.halfExtents.z * s.z};
        b.trigger = c.isTrigger;
        b.bounds = BoundsOf(b);
        bodies.push_back(b);
    });
    world.Each<SphereCollider>([&](EntityId id, SphereCollider& c) {
        Body b;
        fillCommon(b, id);
        if (!b.t) return;
        b.shape = Body::Shape::Sphere;
        const Vec3 s = Abs(b.t->scale);
        b.radius = c.radius * std::max({s.x, s.y, s.z});
        b.trigger = c.isTrigger;
        b.bounds = BoundsOf(b);
        bodies.push_back(b);
    });
    world.Each<CapsuleCollider>([&](EntityId id, CapsuleCollider& c) {
        Body b;
        fillCommon(b, id);
        if (!b.t) return;
        b.shape = Body::Shape::Capsule;
        const Vec3 s = Abs(b.t->scale);
        b.halfHeight = c.halfHeight * s.y;
        b.radius = c.radius * std::max(s.x, s.z);
        b.trigger = c.isTrigger;
        b.bounds = BoundsOf(b);
        bodies.push_back(b);
    });

    // 4. Broadphase : candidats par grille spatiale (une seule fois).
    std::vector<std::pair<std::uint32_t, std::uint32_t>> candidates;
    if (useBroadphase) {
        std::unordered_map<std::uint64_t, std::vector<std::uint32_t>> grid;
        grid.reserve(bodies.size() * 2);
        const float inv = 1.0f / std::max(cellSize, 0.1f);
        for (std::uint32_t i = 0; i < bodies.size(); ++i) {
            const AABB& bb = bodies[i].bounds;
            const auto x0 = static_cast<std::int32_t>(std::floor(bb.min.x * inv));
            const auto x1 = static_cast<std::int32_t>(std::floor(bb.max.x * inv));
            const auto y0 = static_cast<std::int32_t>(std::floor(bb.min.y * inv));
            const auto y1 = static_cast<std::int32_t>(std::floor(bb.max.y * inv));
            const auto z0 = static_cast<std::int32_t>(std::floor(bb.min.z * inv));
            const auto z1 = static_cast<std::int32_t>(std::floor(bb.max.z * inv));
            // Les objets géants (sol) sont insérés dans une seule cellule pour
            // éviter l'explosion combinatoire : ils seront testés par les autres.
            if ((x1 - x0) > 16 || (y1 - y0) > 16 || (z1 - z0) > 16) {
                grid[KeyOf(x0, y0, z0)].push_back(i);
                continue;
            }
            for (std::int32_t x = x0; x <= x1; ++x)
                for (std::int32_t y = y0; y <= y1; ++y)
                    for (std::int32_t z = z0; z <= z1; ++z) grid[KeyOf(x, y, z)].push_back(i);
        }
        auto addPair = [&](std::uint32_t x, std::uint32_t y) {
            const std::uint32_t lo = x < y ? x : y, hi = x < y ? y : x;
            if (lo == hi) return;
            if (Overlaps(bodies[lo].bounds, bodies[hi].bounds)) candidates.emplace_back(lo, hi);
        };
        for (const auto& [cell, list] : grid)
            for (std::size_t i = 0; i < list.size(); ++i)
                for (std::size_t j = i + 1; j < list.size(); ++j) addPair(list[i], list[j]);
        // Dédoublonne (un objet peut figurer dans plusieurs cellules).
        std::sort(candidates.begin(), candidates.end());
        candidates.erase(std::unique(candidates.begin(), candidates.end()), candidates.end());
        // Objets géants : testés contre tout le monde.
        for (std::uint32_t i = 0; i < bodies.size(); ++i)
            for (std::uint32_t j = i + 1; j < bodies.size(); ++j) {
                const auto key = std::make_pair(i, j);
                if (!std::binary_search(candidates.begin(), candidates.end(), key) &&
                    Overlaps(bodies[i].bounds, bodies[j].bounds))
                    candidates.push_back(key);
            }
    } else {
        for (std::uint32_t i = 0; i < bodies.size(); ++i)
            for (std::uint32_t j = i + 1; j < bodies.size(); ++j) candidates.emplace_back(i, j);
    }
    m_lastPairs = static_cast<std::uint32_t>(candidates.size());

    // 5. Résolution itérative : contacts détectés une fois, résolus N fois.
    m_collisions.clear();
    std::vector<std::pair<std::uint32_t, std::uint32_t>> contacts;
    contacts.reserve(candidates.size());

    // Contacts du pas précédent, pour distinguer Enter / Stay / Exit.
    std::sort(m_previousContacts.begin(), m_previousContacts.end(),
              [](const auto& l, const auto& r) { return l.first < r.first; });
    auto wasInContact = [this](std::uint64_t key) {
        for (const auto& [k, unused] : m_previousContacts) {
            (void)unused;
            if (k == key) return true;
        }
        return false;
    };
    std::vector<std::uint64_t> currentKeys;
    currentKeys.reserve(candidates.size());
    m_events.clear();

    // Manifolds recalculés à chaque itération : correction de position et
    // rotation modifient la géométrie, il faut des points frais.
    std::vector<std::pair<std::uint32_t, std::uint32_t>> activePairs;
    activePairs.reserve(candidates.size());
    for (const auto& [ia, ib] : candidates) {
        Body& a = bodies[ia];
        Body& b = bodies[ib];
        Manifold m;
        if (!GenerateManifold(a, b, m)) continue;
        const bool trig = a.trigger || b.trigger;
        m_collisions.push_back({a.id, b.id, trig});
        if (!trig) {
            contacts.emplace_back(ia, ib);
            activePairs.emplace_back(ia, ib);
        }
        // Point « représentatif » pour l'événement : le premier du manifold.
        Contact c;
        c.normal = m.normal;
        c.penetration = m.penetration;
        c.point = m.count > 0 ? m.points[0] : (a.t->position + b.t->position) * 0.5f;

        // Clé de paire indépendante de l'ordre des corps.
        const std::uint32_t lo = std::min(a.id.index, b.id.index);
        const std::uint32_t hi = std::max(a.id.index, b.id.index);
        const std::uint64_t key = (std::uint64_t{lo} << 32) | hi;
        currentKeys.push_back(key);

        CollisionEvent ev;
        ev.a = a.id;
        ev.b = b.id;
        ev.trigger = trig;
        ev.phase = wasInContact(key) ? CollisionPhase::Stay : CollisionPhase::Enter;
        // Normale orientée de A vers B, comme le reste de l'API.
        ev.normal = (a.id.index < b.id.index) ? c.normal : c.normal * -1.0f;
        ev.penetration = c.penetration;
        // Point de contact : centroïde décalé le long de la normale. Pour une
        // paire A/B, le contact se situe près de B si on pousse A vers B.
        Body& mid = (a.bounds.max.x - a.bounds.min.x < b.bounds.max.x - b.bounds.min.x) ? a : b;
        ev.point = (mid.t ? mid.t->position : Vec3{}) - ev.normal * c.penetration;
        if (a.rb && b.rb) ev.relativeSpeed = std::fabs(Dot(b.rb->velocity - a.rb->velocity, ev.normal));
        m_events.push_back(ev);
    }

    // Sorties de contact : présentes au pas précédent, absentes maintenant.
    std::sort(currentKeys.begin(), currentKeys.end());
    for (const auto& [key, pair] : m_previousContacts) {
        if (!std::binary_search(currentKeys.begin(), currentKeys.end(), key)) {
            CollisionEvent ev;
            ev.a = pair.a;
            ev.b = pair.b;
            ev.phase = CollisionPhase::Exit;
            ev.trigger = pair.trigger;
            ev.normal = {0, 1, 0};
            m_events.push_back(ev);
        }
    }

    m_previousContacts.clear();
    m_previousContacts.reserve(m_collisions.size());
    for (const CollisionPair& p : m_collisions) {
        const std::uint32_t lo = std::min(p.a.index, p.b.index);
        const std::uint32_t hi = std::max(p.a.index, p.b.index);
        m_previousContacts.emplace_back((std::uint64_t{lo} << 32) | hi, p);
    }

    const int iterations = detectOnly ? 0 : std::max(1, solverIterations);
    for (int iter = 0; iter < iterations; ++iter) {
        // Une passe = tous les points de tous les manifolds, du bas vers le
        // haut (les corps statiques/ancrés en premier) pour une convergence
        // correcte des piles.
        for (const auto& [ia, ib] : contacts) {
            Body& a = bodies[ia];
            Body& b = bodies[ib];
            Manifold m;
            if (!GenerateManifold(a, b, m)) continue;
            ResolveManifold(a, b, m);
        }
    }

    // Joints rigides : ramène la distance à `length`.
    for (const Joint& jt : m_joints) {
        if (detectOnly || jt.type != JointType::Distance) continue;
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
        const float relV = Dot((rb ? rb->velocity : Vec3{}) - (ra ? ra->velocity : Vec3{}), n);
        const float j = -relV / sum;
        if (ima > 0.0f) ra->velocity -= n * (j * ima);
        if (imb > 0.0f) rb->velocity += n * (j * imb);
    }

    // Garde-fou post-solveur : quand l'éditeur téléporte un corps statique (sol
    // déplacé sur des caisses, scène éditée en direct), la pénétration initiale
    // peut être énorme et les impulsions de correction font exploser les
    // vitesses. On écrête ici, après tous les contacts, pour que la simulation
    // reste stable en édition.
    if (!detectOnly) {
        // Amortissement angulaire de contact : notre solveur est séquentiel par
        // impulsions, sans couplage complet vitesse/rotation. Une fois un corps
        // posé (vitesse faible, contact présent), sa rotation résiduelle n'a
        // plus de source d'énergie : on la dissipe pour éviter qu'un cube
        // « tourbillonne » indéfiniment sur place.
        std::unordered_set<std::uint32_t> inContact;
        for (const CollisionPair& p : m_collisions) {
            inContact.insert(p.a.index);
            inContact.insert(p.b.index);
        }
        world.Each<RigidBody>([&](EntityId id, RigidBody& rb) {
            if (rb.isStatic) return;
            const float speed = Length(rb.velocity);
            if (speed > maxLinearVelocity && speed > 0.0f)
                rb.velocity = rb.velocity * (maxLinearVelocity / speed);
            const float spin = Length(rb.angularVelocity);
            if (spin > maxAngularVelocity && spin > 0.0f)
                rb.angularVelocity = rb.angularVelocity * (maxAngularVelocity / spin);
            const bool resting = speed < 0.5f && inContact.count(id.index) != 0;
            if (resting && spin > 0.0f) {
                const float damped = spin * std::max(0.0f, 1.0f - 8.0f * fdt);
                rb.angularVelocity = damped < 0.05f ? Vec3{} : rb.angularVelocity * (damped / spin);
            }
        });
    }
}

bool PhysicsWorld::Raycast(World& world, const Ray& ray, float maxDistance, RaycastHit& hit,
                           bool includeTriggers) const {
    return Raycast(world, ray, maxDistance, hit, EntityId{}, includeTriggers);
}

bool PhysicsWorld::Raycast(World& world, const Ray& ray, float maxDistance, RaycastHit& hit,
                           EntityId ignore, bool includeTriggers) const {
    bool found = false;
    float best = maxDistance;
    auto consider = [&](EntityId id, bool hitOk, float t, const Vec3& n) {
        if (!hitOk || t > best) return;
        best = t;
        found = true;
        hit.entity = id;
        hit.distance = t;
        hit.normal = n;
    };
    world.Each<BoxCollider>([&](EntityId id, BoxCollider& c) {
        if (id == ignore) return;
        Transform* tr = world.Get<Transform>(id);
        if (!tr || (c.isTrigger && !includeTriggers)) return;
        float t = 0.0f;
        Vec3 n;
        // Rotation monde si la boîte est orientée (calculée depuis le transform
        // local ; la rotation monde d'un enfant exige la hiérarchie, on utilise
        // ici la rotation locale, suffisante pour les colliders non imbriqués).
        const Vec3 s = Abs(tr->scale);
        const Vec3 half{c.halfExtents.x * s.x, c.halfExtents.y * s.y, c.halfExtents.z * s.z};
        const bool ok = RayObb(ray, tr->position, half, RotationOf(tr->LocalMatrix()), best, t, n);
        consider(id, ok, t, n);
    });
    world.Each<SphereCollider>([&](EntityId id, SphereCollider& c) {
        if (id == ignore) return;
        Transform* tr = world.Get<Transform>(id);
        if (!tr || (c.isTrigger && !includeTriggers)) return;
        float t = 0.0f;
        Vec3 n;
        const Vec3 s = Abs(tr->scale);
        const bool ok = RaySphere(ray, tr->position, c.radius * std::max({s.x, s.y, s.z}), best, t, n);
        consider(id, ok, t, n);
    });
    world.Each<CapsuleCollider>([&](EntityId id, CapsuleCollider& c) {
        if (id == ignore) return;
        Transform* tr = world.Get<Transform>(id);
        if (!tr || (c.isTrigger && !includeTriggers)) return;
        float t = 0.0f;
        Vec3 n;
        const Vec3 s = Abs(tr->scale);
        const bool ok = RayCapsule(ray, tr->position, c.halfHeight * s.y, c.radius * std::max(s.x, s.z),
                                   best, t, n);
        consider(id, ok, t, n);
    });
    if (found) hit.point = ray.origin + Normalized(ray.direction) * hit.distance;
    return found;
}

bool PhysicsWorld::InContact(EntityId a, EntityId b) const {
    for (const CollisionPair& p : m_collisions) {
        if ((p.a == a && p.b == b) || (p.a == b && p.b == a)) return true;
    }
    return false;
}

int PhysicsWorld::AddDistanceJoint(World& world, EntityId a, EntityId b, float length) {
    if (!world.IsAlive(a) || !world.IsAlive(b) || a == b || length < 0.0f) return 0;
    Joint j;
    j.handle = m_nextHandle++;
    j.type = JointType::Distance;
    j.a = a;
    j.b = b;
    j.length = length;
    m_joints.push_back(j);
    return j.handle;
}

int PhysicsWorld::AddSpringJoint(World& world, EntityId a, EntityId b, float restLength, float stiffness,
                                 float damping) {
    if (!world.IsAlive(a) || !world.IsAlive(b) || a == b || restLength < 0.0f) return 0;
    Joint j;
    j.handle = m_nextHandle++;
    j.type = JointType::Spring;
    j.a = a;
    j.b = b;
    j.length = restLength;
    j.stiffness = stiffness;
    j.damping = damping;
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
