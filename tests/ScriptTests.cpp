// Tests du langage ZenScript et de son intégration au moteur.
#include <cmath>
#include <string>

#include "TestUtil.h"
#include "runtime/GameRuntime.h"
#include "scene/Scene.h"
#include "scripting/ScriptEngine.h"
#include "scripting/ScriptComponent.h"

using namespace zenigh;

static bool Near(double a, double b, double eps = 1e-9) { return std::fabs(a - b) <= eps; }

// --- Lexer / parser / évaluation -------------------------------------------
static void TestArithmetic() {
    ScriptEngine e;
    CHECK(e.Initialize());
    CHECK(e.IsInitialized());
    CHECK(ScriptEngine::kImplemented);

    CHECK(Near(e.Evaluate("1 + 2 * 3").AsNumber(), 7));
    CHECK(Near(e.Evaluate("(1 + 2) * 3").AsNumber(), 9));
    CHECK(Near(e.Evaluate("10 / 4").AsNumber(), 2.5));
    CHECK(Near(e.Evaluate("10 % 3").AsNumber(), 1));
    CHECK(Near(e.Evaluate("-5 + 2").AsNumber(), -3));
    CHECK(Near(e.Evaluate("2 * (3 + 4) - 1").AsNumber(), 13));
    // Précédence relationnelle vs arithmétique
    CHECK(e.Evaluate("1 + 2 < 4").AsBool());
    CHECK(e.Evaluate("2 * 3 == 6").AsBool());
}

static void TestLogicAndComparisons() {
    ScriptEngine e;
    CHECK(e.Evaluate("2 < 3").AsBool());
    CHECK(e.Evaluate("3 <= 3").AsBool());
    CHECK(!e.Evaluate("4 < 3").AsBool());
    CHECK(e.Evaluate("4 >= 4").AsBool());
    CHECK(e.Evaluate("!(2 > 3)").AsBool());
    CHECK(!e.Evaluate("true && false").AsBool());
    CHECK(e.Evaluate("true || false").AsBool());
    CHECK(!e.Evaluate("false || false").AsBool());
    // Court-circuit : le côté droit n'est pas évalué si inutile.
    CHECK(!e.Evaluate("false && (1/0 == 0)").AsBool());
}

static void TestStrings() {
    ScriptEngine e;
    CHECK(e.Evaluate("\"bon\" + \"jour\"").AsString() == "bonjour");
    CHECK(e.Evaluate("1 + \"x\"").AsString() == "1x");
    CHECK(e.Evaluate("\"a\" == \"a\"").AsBool());
    CHECK(e.Evaluate("\"a\" != \"b\"").AsBool());
    CHECK(e.Evaluate("'simple'").AsString() == "simple");
    CHECK(e.Evaluate("\"tab\\there\"").AsString() == "tab\there");
}

static void TestControlFlow() {
    ScriptEngine e;
    CHECK(Near(e.Evaluate("let x = 5; x * 2").AsNumber(), 10));
    CHECK(Near(e.Evaluate("let s = 0; for (let i = 1; i <= 10; i = i + 1) { s = s + i; } s")
                   .AsNumber(), 55));
    CHECK(Near(e.Evaluate("let n = 0; while (n < 7) { n = n + 1; } n").AsNumber(), 7));
    CHECK(Near(e.Evaluate("let r = 0; if (3 > 2) { r = 1; } else { r = 2; } r").AsNumber(), 1));
    CHECK(Near(e.Evaluate("let r = 0; if (1 > 2) { r = 1; } else { r = 2; } r").AsNumber(), 2));
    CHECK(Near(e.Evaluate("let a = 1; a += 4; a").AsNumber(), 5));
    CHECK(Near(e.Evaluate("let a = 10; a -= 3; a").AsNumber(), 7));
    CHECK(Near(e.Evaluate("let a = 3; a *= 4; a").AsNumber(), 12));
    CHECK(Near(e.Evaluate("let a = 12; a /= 4; a").AsNumber(), 3));
    // break
    CHECK(Near(e.Evaluate("let s = 0; for (let i = 0; i < 100; i = i + 1) "
                          "{ if (i == 5) { break; } s = s + i; } s").AsNumber(), 10));
}

static void TestFunctions() {
    ScriptEngine e;
    CHECK(Near(e.Evaluate("function add(a, b) { return a + b; } add(3, 4)").AsNumber(), 7));
    CHECK(Near(e.Evaluate("function mul(a, b) { return a * b; } mul(6, 7)").AsNumber(), 42));
    CHECK(Near(e.Evaluate("function fact(n) { if (n <= 1) { return 1; } return n * fact(n-1); } "
                          "fact(6)").AsNumber(), 720));
    CHECK(Near(e.Evaluate("let f = function(x) { return x * x; }; f(9)").AsNumber(), 81));
    CHECK(Near(e.Evaluate("function fib(n) { let a = 0; let b = 1; "
                          "for (let i = 0; i < n; i = i + 1) { let t = a + b; a = b; b = t; } "
                          "return a; } fib(12)").AsNumber(), 144));
    // Sans return explicite -> nil
    CHECK(e.Evaluate("function nothing() { let x = 1; } nothing()").IsNil());
}

static void TestArraysAndObjects() {
    ScriptEngine e;
    CHECK(Near(e.Evaluate("let v = [1, 2, 3]; v[1]").AsNumber(), 2));
    CHECK(Near(e.Evaluate("let v = [1,2,3]; v[1] = 9; v[1]").AsNumber(), 9));
    CHECK(Near(e.Evaluate("let o = {x: 3, y: 4}; o.x + o.y").AsNumber(), 7));
    CHECK(Near(e.Evaluate("let o = {a: 1}; o.b = 5; o.b").AsNumber(), 5));
    CHECK(Near(e.Evaluate("let v = []; for (let i=0;i<6;i=i+1) { v[i] = i*i; } v[5]").AsNumber(), 25));
    CHECK(e.Evaluate("let nested = {p: {q: 7}}; nested.p.q").AsNumber() == 7);
    CHECK(e.Evaluate("[1,2,3]").AsString() == "[1, 2, 3]");
}

static void TestNativeFunctions() {
    ScriptEngine e;
    CHECK(Near(e.Evaluate("sin(0)").AsNumber(), 0.0, 1e-9));
    CHECK(Near(e.Evaluate("cos(0)").AsNumber(), 1.0, 1e-9));
    CHECK(Near(e.Evaluate("sqrt(16)").AsNumber(), 4.0));
    CHECK(Near(e.Evaluate("abs(-7)").AsNumber(), 7.0));
    CHECK(Near(e.Evaluate("max(3, 9)").AsNumber(), 9.0));
    CHECK(Near(e.Evaluate("min(3, 9)").AsNumber(), 3.0));
    CHECK(Near(e.Evaluate("clamp(15, 0, 10)").AsNumber(), 10.0));
    CHECK(Near(e.Evaluate("clamp(-5, 0, 10)").AsNumber(), 0.0));
    CHECK(Near(e.Evaluate("lerp(0, 10, 0.25)").AsNumber(), 2.5));
    CHECK(Near(e.Evaluate("floor(3.7)").AsNumber(), 3.0));
    CHECK(Near(e.Evaluate("ceil(3.2)").AsNumber(), 4.0));
    CHECK(Near(e.Evaluate("round(3.6)").AsNumber(), 4.0));
    CHECK(Near(e.Evaluate("pow(2, 10)").AsNumber(), 1024.0));
    const double r = e.Evaluate("random()").AsNumber();
    CHECK(r >= 0.0 && r <= 1.0);
}

static void TestCompileErrors() {
    ScriptEngine e;
    CHECK(!e.CompileCheck("let x = ;"));
    CHECK(e.Diagnostics().size() > 0);
    CHECK(!e.Diagnostics().front().message.empty());
    CHECK(e.Diagnostics().front().line >= 1);
    CHECK(!e.CompileCheck("function f( { }"));
    CHECK(!e.CompileCheck("if (true) { let x = 1;"));   // accolade non fermée
    CHECK(e.CompileCheck("let x = 1; x + 1;"));
    CHECK(e.CompileCheck("// commentaire\nlet x = 1; # autre style\nx;"));
}

static void TestGuards() {
    ScriptEngine e;
    // Boucle infinie : le garde-fou interrompt et signale l'erreur.
    CHECK(e.Evaluate("let x=0; while (true) { x = x + 1; } x").IsNil());
    CHECK(!e.LastError().empty());
    /// Division par zéro ne plante pas.
    CHECK(Near(e.Evaluate("1/0").AsNumber(), 0.0));
    CHECK(Near(e.Evaluate("1%0").AsNumber(), 0.0));
}

// --- Intégration moteur -----------------------------------------------------
static void TestEntityScriptIntegration() {
    GameRuntime rt;
    rt.CreateDemoScene();
    World& world = rt.GetScene().GetWorld();

    EntityId sphere{};
    for (EntityId id : rt.GetScene().Entities()) {
        const NameComponent* n = world.Get<NameComponent>(id);
        if (n && n->name.find("Sphère") != std::string::npos) { sphere = id; break; }
    }
    CHECK(!sphere.IsNull());
    if (sphere.IsNull()) return;

    ScriptEngine se;
    CHECK(se.Initialize());
    const char* src =
        "let spin = 0;\n"
        "function start() { spin = 100; }\n"
        "function update(dt) { spin = spin + dt * 90; setRotation(0, spin, 0); }\n";
    CHECK(se.AttachSource(world, sphere, src, "test.zs"));
    CHECK(se.Count() == 1);
    se.StartAll(world, 0.0, 0);

    for (int i = 0; i < 60; ++i)
        se.UpdateAll(world, 1.0 / 60.0, (i + 1) / 60.0, static_cast<std::uint64_t>(i + 1));

    const Transform* t = world.Get<Transform>(sphere);
    CHECK(t != nullptr);
    if (t) {
        // 100 (start) + 90 deg/s * 1 s = 190
        CHECK(std::fabs(t->rotation.y - 190.0f) < 1.5f);
    }
    CHECK(se.ErrorCount() == 0);
    // Le composant ScriptComponent a été ajouté par le moteur.
    CHECK(world.Has<ScriptComponent>(sphere));
    const ScriptComponent* comp = world.Get<ScriptComponent>(sphere);
    CHECK(comp && comp->scriptPath == "test.zs");
}

static void TestScriptErrorIsolated() {
    GameRuntime rt;
    rt.CreateDemoScene();
    World& world = rt.GetScene().GetWorld();
    EntityId entity = rt.GetScene().CreateEntity("Testeur").Id();

    ScriptEngine se;
    se.Initialize();
    // Erreur à l'exécution : l'instance est marquée en erreur et n'arrête pas le moteur.
    CHECK(se.AttachSource(world, entity, "function update(dt) { while (true) { } }", "boucle.zs"));
    se.UpdateAll(world, 0.016, 1.0, 1);
    CHECK(se.ErrorCount() == 1);
    CHECK(!se.LastError().empty());
    // Une erreur de compilation n'attache rien.
    ScriptEngine clean;
    clean.Initialize();
    CHECK(!clean.AttachSource(world, entity, "let x = ;", "casse.zs"));
    CHECK(clean.Count() == 0);
    CHECK(!clean.LastError().empty());
}

static void TestDemoSceneScriptsRun() {
    GameRuntime rt;
    rt.CreateDemoScene();
    World& world = rt.GetScene().GetWorld();

    EntityId lamp{};
    for (EntityId id : rt.GetScene().Entities()) {
        const NameComponent* n = world.Get<NameComponent>(id);
        if (n && n->name == "Lampe") { lamp = id; break; }
    }
    CHECK(!lamp.IsNull());
    if (lamp.IsNull()) return;
    const Vec3 before = world.Get<Transform>(lamp)->position;

    Framebuffer fb;
    for (int i = 0; i < 90; ++i) rt.Update(fb, 1.0 / 60.0, 320, 200);

    const Vec3 after = world.Get<Transform>(lamp)->position;
    CHECK(Length(after - before) > 0.5f);                 // la lampe a orbité
    CHECK(rt.Stats().activeScripts == 2);                 // lampe + sphère
    CHECK(rt.Stats().scriptErrors == 0);
    CHECK(rt.Stats().frames == 90);
}

static void TestScriptCollisionCallbacks() {
    GameRuntime rt;
    rt.CreateDemoScene();
    World& world = rt.GetScene().GetWorld();
    ScriptEngine se;
    se.Initialize();
    se.SetPhysics(&rt.GetPhysics());

    Entity ball = rt.GetScene().CreateEntity("BalleTest");
    ball.GetTransform()->position = {0, 6, 0};
    world.Add(ball.Id(), SphereCollider{0.5f});
    RigidBody rb;
    rb.restitution = 0.0f;
    world.Add(ball.Id(), rb);

    const char* src =
        "let hits = 0;\n"
        "let lastOther = -1;\n"
        "let impactSpeed = 0;\n"
        "function onCollisionEnter(info) {\n"
        "  hits = hits + 1; lastOther = info.other; impactSpeed = info.speed;\n"
        "}\n";
    CHECK(se.AttachSource(world, ball.Id(), src, "collision.zs"));
    se.StartAll(world, 0.0, 0);

    int observed = 0;
    for (int i = 0; i < 180; ++i) {
        se.UpdateAll(world, 1.0 / 60.0, (i + 1) / 60.0, static_cast<std::uint64_t>(i + 1));
        rt.GetPhysics().Step(world, 1.0 / 60.0);
        se.DispatchCollisions(world, rt.GetPhysics().Events(), &rt.GetPhysics());
        observed += static_cast<int>(rt.GetPhysics().Events().size());
    }
    CHECK(se.ErrorCount() == 0);
    CHECK(observed > 0);                                  // des événements ont circulé

    // `raycast` vu du script, dans une scène déterministe : un sol à y = -0.5
    // dont le dessus est à y = 0, un rayon parti de y = 10 doit le toucher à 10.
    Scene clean;
    Entity floor = clean.CreateEntity("Sol");
    floor.GetTransform()->position = {0, -0.5f, 0};
    floor.GetTransform()->scale = {20, 1, 20};
    clean.GetWorld().Add(floor.Id(), BoxCollider{{0.5f, 0.5f, 0.5f}});
    RigidBody floorBody;
    floorBody.isStatic = true;
    clean.GetWorld().Add(floor.Id(), floorBody);
    ScriptEngine ray;
    ray.Initialize();
    PhysicsWorld rayPhysics;
    // `self` est une entité distincte du sol : le rayon part d'un objet qui
    // n'est pas celui qu'il doit toucher (le natif ignore toujours self).
    Entity observer = clean.CreateEntity("Observateur");
    const ScriptValue hit = ray.Evaluate("raycast(0, 10, 0, 0, -1, 0, 50)", &clean.GetWorld(),
                                         observer.Id(), &rayPhysics);
    CHECK(!hit.IsNil());
    if (!hit.IsNil()) {
        const ScriptValue* d = hit.Get("distance");
        CHECK(d != nullptr && std::fabs(d->AsNumber() - 10.0) < 0.05);
        const ScriptValue* entity = hit.Get("entity");
        CHECK(entity != nullptr &&
              static_cast<std::uint32_t>(entity->AsNumber()) == floor.Id().index);
        const ScriptValue* ny = hit.Get("ny");
        CHECK(ny != nullptr && ny->AsNumber() > 0.9);      // normale vers le haut
    }
}

static void TestScriptVelocityNatives() {
    Scene s;
    Entity e = s.CreateEntity("Testeur");
    s.GetWorld().Add(e.Id(), RigidBody{});
    ScriptEngine se;
    se.Initialize();
    ScriptContext ctx;
    ctx.world = &s.GetWorld();
    ctx.self = e.Id();
    ctx.dt = 0.5;
    // setVelocity n'est pas directement appelable hors script : on passe par Evaluate.
    se.Evaluate("setVelocity(1, 2, 3)", &s.GetWorld(), e.Id());
    const RigidBody* rb = s.GetWorld().Get<RigidBody>(e.Id());
    CHECK(rb != nullptr);
    if (rb) {
        CHECK(std::fabs(rb->velocity.x - 1.0f) < 1e-5f);
        CHECK(std::fabs(rb->velocity.y - 2.0f) < 1e-5f);
        CHECK(std::fabs(rb->velocity.z - 3.0f) < 1e-5f);
    }
}

static void TestEvaluateWithNativeContext() {
    ScriptEngine se;
    se.Initialize();
    CHECK(Near(se.Evaluate("2 + 2").AsNumber(), 4));
    CHECK(se.Evaluate("").IsNil());
    CHECK(se.Evaluate("n'importe quoi ###").IsNil());     // erreur de syntaxe -> nil
    // Evaluation isolée : les variables ne persistent pas entre appels.
    CHECK(Near(se.Evaluate("let a = 7; a").AsNumber(), 7));
}

int main() {
    TestArithmetic();
    TestLogicAndComparisons();
    TestStrings();
    TestControlFlow();
    TestFunctions();
    TestArraysAndObjects();
    TestNativeFunctions();
    TestCompileErrors();
    TestGuards();
    TestEntityScriptIntegration();
    TestScriptErrorIsolated();
    TestDemoSceneScriptsRun();
    TestScriptCollisionCallbacks();
    TestScriptVelocityNatives();
    TestEvaluateWithNativeContext();
    return testutil::Finish("ScriptTests");
}
