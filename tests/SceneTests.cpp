#include <filesystem>
#include <fstream>
#include <memory>
#include "TestUtil.h"
#include "animation/Animation.h"
#include "animation/Animator.h"
#include "ecs/World.h"
#include "physics/Collider.h"
#include "physics/PhysicsWorld.h"
#include "physics/RigidBody.h"
#include "scene/Scene.h"

using namespace zenigh;

struct Health { int hp = 10; };
struct Counter : System {
    int calls = 0;
    int* out;
    explicit Counter(int* o) : out(o) {}
    void Update(World&, double) override { ++*out; }
};

static void TestEcs() {
    World w;
    EntityId a = w.CreateEntity();
    EntityId b = w.CreateEntity();
    CHECK(w.EntityCount() == 2);
    CHECK(w.Add(a, Health{5}) != nullptr);
    CHECK(w.Has<Health>(a) && !w.Has<Health>(b));
    CHECK(w.Get<Health>(a)->hp == 5);
    int total = 0;
    w.Add(b, Health{7});
    w.Each<Health>([&](EntityId, Health& h) { total += h.hp; });
    CHECK(total == 12);
    CHECK(w.Remove<Health>(b) && !w.Has<Health>(b));
    CHECK(w.DestroyEntity(a));
    CHECK(!w.IsAlive(a));
    CHECK(w.Get<Health>(a) == nullptr);
    CHECK(w.Add(a, Health{}) == nullptr);              // entité morte
    EntityId c = w.CreateEntity();                    // indice réutilisé, génération différente
    CHECK(c.index == a.index && !(c == a));
    CHECK(w.Get<Health>(a) == nullptr);                // l'ancien identifiant reste invalide
    int calls = 0;
    w.AddSystem(std::make_unique<Counter>(&calls));
    w.Update(0.016); w.Update(0.016);
    CHECK(calls == 2);
}

static void TestSceneSaveLoad() {
    auto dir = testutil::MakeTempDir("scene");
    Scene s("Niveau 1");
    Entity player = s.CreateEntity("Joueur");
    player.GetTransform()->position = {1.5f, -2.25f, 3.0f};
    player.GetTransform()->scale = {2, 2, 2};
    s.CreateEntity("Nom\tavec\ttabulations");
    CHECK(s.Entities().size() == 2);
    const auto file = (dir / "a.zscene").string();
    CHECK(s.Save(file));

    Scene r;
    CHECK(r.Load(file));
    CHECK(r.Name() == "Niveau 1");
    CHECK(r.Entities().size() == 2);
    Entity p2 = r.Find("Joueur");
    CHECK(p2.IsValid());
    CHECK(p2.GetTransform()->position.x == 1.5f && p2.GetTransform()->position.y == -2.25f);
    CHECK(p2.GetTransform()->scale.z == 2.0f);
    CHECK(r.Find("Nom avec tabulations").IsValid());   // tabulations nettoyées

    // fichier invalide : la scène reste inchangée
    { std::ofstream bad(dir / "bad.zscene"); bad << "ZENIGH_SCENE\t1\tX\nE\tA\t1\t2\n"; }
    CHECK(!r.Load((dir / "bad.zscene").string()));
    CHECK(r.Entities().size() == 2 && r.Name() == "Niveau 1");
    CHECK(!r.Load((dir / "absent.zscene").string()));

    CHECK(r.DestroyEntity(p2.Id()));
    CHECK(r.Entities().size() == 1 && !p2.IsValid());
    std::filesystem::remove_all(dir);
}

static void TestPhysics() {
    Scene s;
    Entity ball = s.CreateEntity("Balle");
    ball.GetTransform()->position = {0, 10, 0};
    s.GetWorld().Add(ball.Id(), RigidBody{});
    PhysicsWorld ph;
    for (int i = 0; i < 10; ++i) ph.Step(s.GetWorld(), 0.1);
    const float y = ball.GetTransform()->position.y;
    CHECK(y < 5.0f && y > 4.0f);

    Scene c;
    Entity a = c.CreateEntity("A"), b = c.CreateEntity("B"), far = c.CreateEntity("Loin");
    b.GetTransform()->position = {0.6f, 0, 0};
    far.GetTransform()->position = {10, 0, 0};
    for (Entity e : {a, b, far}) c.GetWorld().Add(e.Id(), BoxCollider{});
    ph.Step(c.GetWorld(), 0.0);
    CHECK(ph.Collisions().size() == 1);
}

static void TestAnimation() {
    Animation anim;
    anim.AddKeyframe(1.0, {10, 0, 0});
    anim.AddKeyframe(0.0, {0, 0, 0});                  // insertion désordonnée
    CHECK(anim.KeyframeCount() == 2 && anim.Duration() == 1.0);
    CHECK(anim.Sample(0.5).x > 4.99f && anim.Sample(0.5).x < 5.01f);
    CHECK(anim.Sample(5.0).x == 10.0f);
    Animator an;
    an.Play(&anim);
    an.Update(0.5);
    CHECK(an.IsPlaying());
    an.Update(1.0);
    CHECK(!an.IsPlaying() && an.Value().x == 10.0f);
}

int main() {
    TestEcs(); TestSceneSaveLoad(); TestPhysics(); TestAnimation();
    return testutil::Finish("SceneTests");
}
