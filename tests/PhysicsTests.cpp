#include <cmath>
#include "TestUtil.h"
#include "physics/PhysicsWorld.h"
#include "scene/Scene.h"

using namespace zenigh;

static bool Near(float a, float b, float eps) { return std::fabs(a - b) <= eps; }

static EntityId Make(Scene& s, const char* n, Vec3 pos) {
    Entity e = s.CreateEntity(n);
    e.GetTransform()->position = pos;
    return e.Id();
}
static EntityId Floor(Scene& s) {      // dessus du sol à y = 0
    EntityId f = Make(s, "Sol", {0, -0.5f, 0});
    s.GetWorld().Add(f, BoxCollider{{20, 0.5f, 20}});
    RigidBody rb; rb.isStatic = true;
    s.GetWorld().Add(f, rb);
    return f;
}
static void Run(PhysicsWorld& ph, Scene& s, double seconds, double dt = 1.0 / 60.0) {
    for (double t = 0; t < seconds; t += dt) ph.Step(s.GetWorld(), dt);
}

static void TestBoxRestsOnFloor() {
    Scene s; Floor(s);
    EntityId b = Make(s, "Boite", {0, 3, 0});
    s.GetWorld().Add(b, BoxCollider{});
    s.GetWorld().Add(b, RigidBody{});
    PhysicsWorld ph;
    Run(ph, s, 3.0);
    const float y = s.GetWorld().Get<Transform>(b)->position.y;
    CHECK(Near(y, 0.5f, 0.05f));                                   // posée sur le sol
    CHECK(std::fabs(s.GetWorld().Get<RigidBody>(b)->velocity.y) < 0.5f);
}

static void TestBounce() {
    Scene s; Floor(s);
    EntityId b = Make(s, "Balle", {0, 5, 0});
    s.GetWorld().Add(b, SphereCollider{0.5f});
    RigidBody rb; rb.restitution = 0.8f;
    s.GetWorld().Add(b, rb);
    PhysicsWorld ph;
    float maxUpward = 0.0f;
    for (int i = 0; i < 400; ++i) {
        ph.Step(s.GetWorld(), 1.0 / 60.0);
        maxUpward = std::max(maxUpward, s.GetWorld().Get<RigidBody>(b)->velocity.y);
    }
    // Vitesse d'impact ~ sqrt(2*g*4.5) ≈ 9.4 m/s → rebond ≈ 7.5 m/s.
    CHECK(maxUpward > 6.0f && maxUpward < 9.0f);
}

static void TestFriction() {
    Scene s; Floor(s);
    EntityId b = Make(s, "Boite", {0, 0.5f, 0});
    s.GetWorld().Add(b, BoxCollider{});
    RigidBody rb; rb.velocity = {5, 0, 0}; rb.friction = 0.5f;
    s.GetWorld().Add(b, rb);
    PhysicsWorld ph;
    Run(ph, s, 4.0);
    CHECK(Near(s.GetWorld().Get<RigidBody>(b)->velocity.x, 0.0f, 0.1f));
    const float x = s.GetWorld().Get<Transform>(b)->position.x;
    CHECK(x > 1.0f && x < 4.0f);        // distance théorique ≈ v²/(2·mu·g) = 2,5 m
}

static void TestSphereCollision() {
    Scene s;
    EntityId a = Make(s, "A", {-2, 0, 0}), b = Make(s, "B", {2, 0, 0});
    for (EntityId e : {a, b}) s.GetWorld().Add(e, SphereCollider{0.5f});
    RigidBody ra; ra.useGravity = false; ra.velocity = {4, 0, 0}; ra.restitution = 1.0f;
    RigidBody rb; rb.useGravity = false; rb.velocity = {-4, 0, 0}; rb.restitution = 1.0f;
    s.GetWorld().Add(a, ra); s.GetWorld().Add(b, rb);
    PhysicsWorld ph;
    Run(ph, s, 1.5);
    CHECK(s.GetWorld().Get<RigidBody>(a)->velocity.x < -3.0f);     // rebond mutuel
    CHECK(s.GetWorld().Get<RigidBody>(b)->velocity.x > 3.0f);
}

static void TestSphereOnBox() {
    Scene s; Floor(s);
    EntityId b = Make(s, "Balle", {0, 2, 0});
    s.GetWorld().Add(b, SphereCollider{0.5f});
    s.GetWorld().Add(b, RigidBody{});
    PhysicsWorld ph;
    Run(ph, s, 3.0);
    CHECK(Near(s.GetWorld().Get<Transform>(b)->position.y, 0.5f, 0.05f));
}

static void TestTrigger() {
    Scene s;
    EntityId z = Make(s, "Zone", {0, 0, 0});
    s.GetWorld().Add(z, BoxCollider{{2, 2, 2}, true});
    EntityId b = Make(s, "Boite", {0, 0, 0});
    s.GetWorld().Add(b, BoxCollider{});
    RigidBody rb; rb.useGravity = false;
    s.GetWorld().Add(b, rb);
    PhysicsWorld ph;
    Run(ph, s, 0.5);
    CHECK(ph.Collisions().size() == 1 && ph.Collisions()[0].trigger);
    CHECK(Near(s.GetWorld().Get<Transform>(b)->position.y, 0.0f, 1e-4f));  // pas repoussée
}

static void TestRaycast() {
    Scene s;
    EntityId box = Make(s, "Boite", {5, 0, 0});
    s.GetWorld().Add(box, BoxCollider{{1, 1, 1}});
    EntityId sph = Make(s, "Sphere", {10, 0, 0});
    s.GetWorld().Add(sph, SphereCollider{1.0f});
    EntityId trg = Make(s, "Trigger", {2, 0, 0});
    s.GetWorld().Add(trg, BoxCollider{{0.5f, 0.5f, 0.5f}, true});
    PhysicsWorld ph;
    RaycastHit h;
    CHECK(ph.Raycast(s.GetWorld(), {{0, 0, 0}, {1, 0, 0}}, 100.0f, h));
    CHECK(h.entity == box && Near(h.distance, 4.0f, 1e-4f));
    CHECK(Near(h.normal.x, -1.0f, 1e-4f) && Near(h.point.x, 4.0f, 1e-4f));
    CHECK(ph.Raycast(s.GetWorld(), {{0, 0, 0}, {1, 0, 0}}, 100.0f, h, true) && h.entity == trg);
    CHECK(!ph.Raycast(s.GetWorld(), {{0, 0, 0}, {1, 0, 0}}, 3.0f, h));      // trop court
    CHECK(!ph.Raycast(s.GetWorld(), {{0, 0, 0}, {-1, 0, 0}}, 100.0f, h));   // mauvais sens
    CHECK(!ph.Raycast(s.GetWorld(), {{0, 5, 0}, {1, 0, 0}}, 100.0f, h));    // passe au-dessus
    CHECK(ph.Raycast(s.GetWorld(), {{20, 0, 0}, {-3, 0, 0}}, 100.0f, h));   // direction non normalisée
    CHECK(h.entity == sph && Near(h.distance, 9.0f, 1e-3f) && Near(h.normal.x, 1.0f, 1e-3f));
    CHECK(!ph.Raycast(s.GetWorld(), {{0, 0, 0}, {0, 0, 0}}, 100.0f, h));    // direction nulle
}

static void TestDistanceJoint() {
    Scene s;
    EntityId anchor = Make(s, "Ancre", {0, 5, 0});
    RigidBody st; st.isStatic = true;
    s.GetWorld().Add(anchor, st);
    EntityId ball = Make(s, "Pendule", {2, 5, 0});
    s.GetWorld().Add(ball, RigidBody{});
    PhysicsWorld ph;
    CHECK(ph.AddDistanceJoint(s.GetWorld(), anchor, ball, 2.0f) > 0);
    float worstErr = 0.0f;
    for (int i = 0; i < 600; ++i) {
        ph.Step(s.GetWorld(), 1.0 / 60.0);
        const Vec3 d = s.GetWorld().Get<Transform>(ball)->position - s.GetWorld().Get<Transform>(anchor)->position;
        worstErr = std::max(worstErr, std::fabs(Length(d) - 2.0f));
    }
    CHECK(worstErr < 0.1f);
    CHECK(s.GetWorld().Get<Transform>(ball)->position.y < 5.0f);    // le pendule est bien tombé
    CHECK(ph.AddDistanceJoint(s.GetWorld(), anchor, anchor, 1.0f) == 0);
}

static void TestSpringJoint() {
    Scene s;
    EntityId anchor = Make(s, "Ancre", {0, 10, 0});
    RigidBody st; st.isStatic = true;
    s.GetWorld().Add(anchor, st);
    EntityId m = Make(s, "Masse", {0, 8, 0});
    s.GetWorld().Add(m, RigidBody{});
    PhysicsWorld ph;
    const int h = ph.AddSpringJoint(s.GetWorld(), anchor, m, 2.0f, 100.0f, 10.0f);
    CHECK(h > 0);
    Run(ph, s, 8.0);
    // Équilibre : allongement = m·g/k = 0,0981 → y = 10 - 2 - 0,0981.
    CHECK(Near(s.GetWorld().Get<Transform>(m)->position.y, 10.0f - 2.0f - 0.0981f, 0.03f));
    CHECK(ph.RemoveJoint(h) && !ph.RemoveJoint(h) && ph.JointCount() == 0);
}

static void TestJointDiesWithEntity() {
    Scene s;
    EntityId a = Make(s, "A", {0, 0, 0}), b = Make(s, "B", {1, 0, 0});
    s.GetWorld().Add(a, RigidBody{}); s.GetWorld().Add(b, RigidBody{});
    PhysicsWorld ph;
    ph.AddDistanceJoint(s.GetWorld(), a, b, 1.0f);
    s.GetWorld().DestroyEntity(b);
    ph.Step(s.GetWorld(), 0.016);
    CHECK(ph.JointCount() == 0);
}

static void TestStack() {
    Scene s; Floor(s);
    EntityId b1 = Make(s, "B1", {0, 0.5f, 0}), b2 = Make(s, "B2", {0, 1.6f, 0});
    for (EntityId e : {b1, b2}) { s.GetWorld().Add(e, BoxCollider{}); s.GetWorld().Add(e, RigidBody{}); }
    PhysicsWorld ph;
    Run(ph, s, 4.0);
    CHECK(Near(s.GetWorld().Get<Transform>(b1)->position.y, 0.5f, 0.06f));
    CHECK(Near(s.GetWorld().Get<Transform>(b2)->position.y, 1.5f, 0.1f));
}

static void TestNoNaN() {
    Scene s;
    EntityId a = Make(s, "A", {0, 0, 0}), b = Make(s, "B", {0, 0, 0});   // exactement superposées
    for (EntityId e : {a, b}) { s.GetWorld().Add(e, SphereCollider{}); s.GetWorld().Add(e, RigidBody{}); }
    PhysicsWorld ph;
    Run(ph, s, 1.0);
    const Vec3 p = s.GetWorld().Get<Transform>(a)->position;
    CHECK(std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z));
}

// --- Événements de collision et échelle des colliders ----------------------
static void TestCollisionEvents() {
    Scene s;
    EntityId ground = Make(s, "Sol", {0, -0.5f, 0});
    s.GetWorld().Get<Transform>(ground)->scale = {10, 1, 10};
    s.GetWorld().Add(ground, BoxCollider{{0.5f, 0.5f, 0.5f}});
    RigidBody grb; grb.isStatic = true;
    s.GetWorld().Add(ground, grb);

    EntityId ball = Make(s, "Balle", {0, 3, 0});
    s.GetWorld().Add(ball, SphereCollider{0.5f});
    RigidBody brb; brb.restitution = 0.0f;
    s.GetWorld().Add(ball, brb);

    PhysicsWorld ph;
    int enters = 0, stays = 0, exits = 0;
    float impactSpeed = 0.0f;
    Vec3 contactPoint{};
    for (int i = 0; i < 180; ++i) {
        ph.Step(s.GetWorld(), 1.0 / 60.0);
        for (const CollisionEvent& e : ph.Events()) {
            if (e.phase == CollisionPhase::Enter) { ++enters; impactSpeed = e.relativeSpeed; contactPoint = e.point; }
            else if (e.phase == CollisionPhase::Stay) ++stays;
            else ++exits;
        }
    }
    CHECK(enters == 1);
    CHECK(stays > 100);
    CHECK(exits == 0);                                       // la balle reste posée
    // Chute de 2.5 m : v = sqrt(2*g*h) ~ 7 m/s.
    CHECK(impactSpeed > 6.5f && impactSpeed < 7.5f);
    // Le point de contact doit être près du sommet du sol (y ~ 0).
    CHECK(contactPoint.y > 0.2f && contactPoint.y < 0.6f);
    CHECK(ph.InContact(ground, ball));
    CHECK(!ph.InContact(ground, EntityId{}));
}

static void TestCollisionExit() {
    Scene s;
    EntityId a = Make(s, "A", {0, 0, 0}), b = Make(s, "B", {0, 0, 0});
    for (EntityId e : {a, b}) {
        s.GetWorld().Add(e, SphereCollider{0.5f});
        RigidBody rb; rb.isStatic = true;
        s.GetWorld().Add(e, rb);
    }
    PhysicsWorld ph;
    ph.Step(s.GetWorld(), 1.0 / 60.0);
    CHECK(ph.InContact(a, b));
    bool sawEnter = false;
    for (const CollisionEvent& e : ph.Events()) sawEnter |= e.phase == CollisionPhase::Enter;
    CHECK(sawEnter);
    // On écarte B : le pas suivant doit signaler la sortie.
    s.GetWorld().Get<Transform>(b)->position = {5, 0, 0};
    ph.Step(s.GetWorld(), 1.0 / 60.0);
    CHECK(!ph.InContact(a, b));
    bool sawExit = false;
    for (const CollisionEvent& e : ph.Events()) {
        if (e.phase == CollisionPhase::Exit) {
            sawExit = true;
            CHECK((e.a == a && e.b == b) || (e.a == b && e.b == a));
        }
    }
    CHECK(sawExit);
}

static void TestColliderScale() {
    Scene s;
    EntityId scaled = Make(s, "Grand", {0, 0, 0});
    s.GetWorld().Get<Transform>(scaled)->scale = {4, 2, 1};
    s.GetWorld().Add(scaled, BoxCollider{{0.5f, 0.5f, 0.5f}});
    RigidBody rb; rb.isStatic = true;
    s.GetWorld().Add(scaled, rb);

    PhysicsWorld ph;
    // Un rayon à x = 1.9 doit toucher la boîte (demi-étendue x = 2).
    Ray ray;
    ray.origin = {1.9f, 5, 0};
    ray.direction = {0, -1, 0};
    RaycastHit hit;
    CHECK(ph.Raycast(s.GetWorld(), ray, 20.0f, hit));
    // Un rayon à x = 2.1 doit passer à côté (demi-étendue x = 2).
    ray.origin = {2.1f, 5, 0};
    CHECK(!ph.Raycast(s.GetWorld(), ray, 20.0f, hit));
    // La hauteur est aussi mise à l'échelle : le dessus est à y = 1.
    ray.origin = {0, 5, 0};
    CHECK(ph.Raycast(s.GetWorld(), ray, 20.0f, hit));
    CHECK(Near(hit.point.y, 1.0f, 0.01f));
}

static void TestSphereColliderScale() {
    Scene s;
    EntityId big = Make(s, "GrosseSphere", {0, 0, 0});
    s.GetWorld().Get<Transform>(big)->scale = {3, 3, 3};
    s.GetWorld().Add(big, SphereCollider{0.5f});        // rayon effectif = 1.5
    RigidBody rb; rb.isStatic = true;
    s.GetWorld().Add(big, rb);
    PhysicsWorld ph;
    Ray ray;
    ray.origin = {1.4f, 5, 0};
    ray.direction = {0, -1, 0};
    RaycastHit hit;
    CHECK(ph.Raycast(s.GetWorld(), ray, 20.0f, hit));
    ray.origin = {1.6f, 5, 0};
    CHECK(!ph.Raycast(s.GetWorld(), ray, 20.0f, hit));
}

int main() {
    TestBoxRestsOnFloor(); TestBounce(); TestFriction(); TestSphereCollision(); TestSphereOnBox();
    TestTrigger(); TestRaycast(); TestDistanceJoint(); TestSpringJoint(); TestJointDiesWithEntity();
    TestStack(); TestNoNaN(); TestCollisionEvents(); TestCollisionExit();
    TestColliderScale(); TestSphereColliderScale();
    return testutil::Finish("PhysicsTests");
}
