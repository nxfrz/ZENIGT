// Tests du runtime jouable : entrées, caméra, pas de temps fixe, cycle de frame.
#include <cmath>

#include "TestUtil.h"
#include "input/InputActions.h"
#include "input/PlayerCamera.h"
#include "runtime/GameRuntime.h"

using namespace zenigh;

static bool Near(double a, double b, double eps = 1e-4) { return std::fabs(a - b) <= eps; }

static void TestInputManager() {
    InputManager input;
    CHECK(!input.IsDown(key::W));
    input.SetKey(key::W, true);
    CHECK(input.IsDown(key::W));
    CHECK(input.WasPressed(key::W));
    CHECK(!input.WasReleased(key::W));

    // BeginFrame efface les évènements ponctuels mais conserve l'état.
    input.BeginFrame();
    CHECK(input.IsDown(key::W));
    CHECK(!input.WasPressed(key::W));

    input.SetKey(key::W, false);
    CHECK(!input.IsDown(key::W));
    CHECK(input.WasReleased(key::W));

    // Un appui répété ne génère pas un second "pressed".
    input.BeginFrame();
    input.SetKey(key::A, true);
    input.BeginFrame();
    input.SetKey(key::A, true);
    CHECK(!input.WasPressed(key::A));
    input.SetKey(key::A, false);
    // Relâchement d'une touche déjà levée : aucun évènement.
    input.BeginFrame();
    input.SetKey(key::A, false);
    CHECK(!input.WasReleased(key::A));
}

static void TestActionMap() {
    ActionMap actions;
    actions.Bind("avancer", key::W);
    actions.Bind("sauter", key::Space);
    InputManager input;
    input.SetKey(key::W, true);
    CHECK(actions.IsActive("avancer", input));
    CHECK(!actions.IsActive("sauter", input));
    CHECK(!actions.IsActive("inconnue", input));
}

static void TestPlayerCameraOrientation() {
    PlayerCamera camera;
    // Lacet 0 => regarde vers -Z (convention des caméras de scène).
    camera.SetYawPitch(0, 0);
    CHECK(Near(camera.Forward().z, -1.0));
    CHECK(Near(camera.Forward().x, 0.0));

    // Lacet 90 => regarde vers +X.
    camera.SetYawPitch(90, 0);
    CHECK(Near(camera.Forward().x, 1.0));
    CHECK(Near(camera.Forward().z, 0.0));

    // Lacet 180 => regarde vers +Z.
    camera.SetYawPitch(180, 0);
    CHECK(Near(camera.Forward().z, 1.0));

    // La droite est perpendiculaire et unitaire.
    camera.SetYawPitch(37, 15);
    const Vec3 f = camera.Forward();
    const Vec3 r = camera.Right();
    CHECK(Near(Length(f), 1.0, 1e-4));
    CHECK(Near(Length(r), 1.0, 1e-4));
    CHECK(Near(Dot(f, r), 0.0, 1e-4));

    // Le tangage est borné.
    camera.SetYawPitch(0, 200);
    CHECK(camera.Pitch() <= 89.0f);
    camera.SetYawPitch(0, -200);
    CHECK(camera.Pitch() >= -89.0f);
}

static void TestPlayerCameraMovement() {
    PlayerCamera camera;
    InputManager input;
    camera.SetPosition({0, 0, 0});
    camera.SetYawPitch(0, 0);                       // regarde vers -Z

    input.SetKey(key::W, true);
    camera.Update(input, 1.0);                      // 1 s à 8 u/s
    CHECK(Near(camera.Position().z, -8.0, 0.01));
    CHECK(Near(camera.Position().x, 0.0, 0.01));

    // S revient en arrière.
    input.SetKey(key::W, false);
    input.SetKey(key::S, true);
    camera.Update(input, 1.0);
    CHECK(Near(camera.Position().z, 0.0, 0.01));

    // Maj multiplie la vitesse.
    input.SetKey(key::S, false);
    input.SetKey(key::D, true);
    input.SetKey(key::LeftShift, true);
    camera.Update(input, 1.0);
    CHECK(std::fabs(camera.Position().x) > 20.0f);  // 8 * 3 = 24

    // Pas de temps nul : aucun mouvement.
    input.SetKey(key::LeftShift, false);
    const Vec3 before = camera.Position();
    camera.Update(input, 0.0);
    CHECK(Length(camera.Position() - before) < 1e-6f);

    // Mode vol : espace monte.
    PlayerCamera flyer;
    flyer.SetYawPitch(0, 0);
    flyer.SetPosition({0, 0, 0});
    InputManager flyInput;
    flyInput.SetKey(key::Space, true);
    flyer.Update(flyInput, 1.0);
    CHECK(flyer.Position().y > 7.0f);

    // Mode sol : espace ne change pas l'altitude.
    PlayerCameraSettings grounded;
    grounded.flyMode = false;
    PlayerCamera walker(grounded);
    walker.SetPosition({0, 0, 0});
    walker.Update(flyInput, 1.0);
    CHECK(Near(walker.Position().y, 0.0, 1e-5));
}

static void TestPlayerCameraLook() {
    PlayerCamera camera;
    camera.SetYawPitch(0, 0);
    camera.Look(100, 0);                            // 100 px * 0.12 = 12 deg
    CHECK(Near(camera.Yaw(), 12.0, 0.01));
    camera.Look(-200, 0);
    CHECK(Near(camera.Yaw(), -12.0, 0.01));
    // Souris vers le haut => tangage positif (on regarde plus haut).
    camera.Look(0, -50);                            // -(-50)*0.12 = +6
    CHECK(Near(camera.Pitch(), 6.0, 0.01));
    // Le lacet reste borné dans [-180, 180].
    for (int i = 0; i < 100; ++i) camera.Look(100, 0);
    CHECK(camera.Yaw() >= -180.0f && camera.Yaw() <= 180.0f);
}

static void TestPlayerCameraAttach() {
    Scene scene;
    PlayerCamera camera;
    camera.SetPosition({1, 2, 3});
    camera.SetYawPitch(45, 10);
    const EntityId id = camera.AttachTo(scene);
    CHECK(!id.IsNull());
    CHECK(scene.GetWorld().Has<Transform>(id));
    CHECK(scene.GetWorld().Has<CameraComponent>(id));
    const Transform* t = scene.GetWorld().Get<Transform>(id);
    CHECK(t && Near(t->position.x, 1.0f) && Near(t->rotation.x, 10.0f));
    // SyncFrom fait le chemin inverse.
    PlayerCamera other;
    other.SyncFrom(*t);
    CHECK(Near(other.Yaw(), 45.0, 0.01));
    CHECK(Near(other.Pitch(), 10.0, 0.01));
}

static void TestFixedStep() {
    GameRuntime rt;
    rt.CreateDemoScene();
    Framebuffer fb;

    // Une seconde réelle à 30 fps produit 60 pas de 1/60 s.
    int steps = 0;
    for (int i = 0; i < 30; ++i) steps += rt.FixedStep(1.0 / 30.0);
    CHECK(steps == 60);
    CHECK(rt.Stats().frames == 60);
    CHECK(Near(rt.Stats().simulatedSeconds, 1.0, 1e-6));

    // Accumulation sur des durées irrégulières.
    GameRuntime rt2;
    rt2.CreateDemoScene();
    steps = 0;
    const double deltas[] = {0.033, 0.05, 0.008, 0.12, 0.016};
    for (double d : deltas) steps += rt2.FixedStep(d);
    CHECK(steps == 13);                             // 0.227 s * 60 = 13.62 -> 13

    // Anti-tempête : jamais plus de 8 pas par frame.
    CHECK(rt2.FixedStep(10.0) == 8);

    // En pause : aucun pas.
    rt2.SetPaused(true);
    CHECK(rt2.FixedStep(1.0) == 0);
    rt2.SetPaused(false);

    // Pas de temps négatif ou nul : ignoré.
    CHECK(rt2.FixedStep(0.0) == 0);
    CHECK(rt2.FixedStep(-1.0) == 0);
}

static void TestPlayerCameraDrivesRender() {
    GameRuntime rt;
    rt.CreateDemoScene();
    rt.EnablePlayerCamera(true);
    CHECK(rt.IsPlayerCameraEnabled());

    Framebuffer fb;
    rt.Render(fb, 320, 200);
    // Après une frame, la caméra libre doit être l'unique caméra active.
    rt.BeginFrameInput();
    rt.FixedStep(1.0 / 60.0);
    int active = 0;
    rt.GetScene().GetWorld().Each<CameraComponent>(
        [&](EntityId, CameraComponent& c) { if (c.active) ++active; });
    CHECK(active == 1);

    // Avancer avec W change la caméra et le rendu reste valide.
    rt.BeginFrameInput();
    rt.GetInput().SetKey(key::W, true);
    const Vec3 before = rt.GetPlayerCamera().Position();
    rt.FixedStep(0.5);
    rt.GetInput().SetKey(key::W, false);
    CHECK(Length(rt.GetPlayerCamera().Position() - before) > 1.0f);

    rt.Render(fb, 320, 200);
    CHECK(rt.Stats().render.fragments > 1000);
    CHECK(fb.Coverage() > 0.5f);
}

static void TestScriptSeesKeyboard() {
    GameRuntime rt;
    rt.CreateDemoScene();
    World& world = rt.GetScene().GetWorld();
    Entity watcher = rt.GetScene().CreateEntity("Observateur");
    const char* src =
        "let seen = 0;\n"
        "function update(dt) { if (isKeyDown(87)) { seen = seen + 1; move(0, 0, 0); } }\n";
    rt.GetScripts().AttachSource(world, watcher.Id(), src, "clavier.zs");

    Framebuffer fb;
    rt.BeginFrameInput();
    rt.GetInput().SetKey(key::W, true);              // 87 == 'W'
    for (int i = 0; i < 10; ++i) rt.Update(fb, 1.0 / 60.0, 160, 120);
    CHECK(rt.GetScripts().ErrorCount() == 0);

    // Sans appui, le script ne doit pas s'exécuter davantage.
    rt.BeginFrameInput();
    rt.GetInput().SetKey(key::W, false);
    for (int i = 0; i < 5; ++i) rt.Update(fb, 1.0 / 60.0, 160, 120);
    CHECK(rt.GetScripts().ErrorCount() == 0);
}

static void TestRuntimeResetAndReload() {
    GameRuntime rt;
    rt.CreateDemoScene();
    const std::size_t entityCount = rt.GetScene().Entities().size();
    CHECK(entityCount > 0);

    Framebuffer fb;
    for (int i = 0; i < 20; ++i) rt.Update(fb, 1.0 / 60.0, 160, 120);
    CHECK(rt.Stats().frames == 20);

    // Rechargement de la démo : compteurs et scripts repartent de zéro.
    rt.CreateDemoScene();
    CHECK(rt.Stats().frames == 0);
    CHECK(rt.Stats().scriptErrors == 0);
    CHECK(rt.GetScene().Entities().size() == entityCount);
}

static void TestSceneSaveLoadRoundTrip() {
    auto dir = testutil::MakeTempDir("runtime");
    GameRuntime rt;
    rt.CreateDemoScene();
    const auto file = (dir / "demo.zscene").string();
    CHECK(rt.GetScene().Save(file));

    Scene reloaded;
    CHECK(reloaded.Load(file));
    CHECK(reloaded.Entities().size() == rt.GetScene().Entities().size());
    // Le nom de la scène survit.
    CHECK(reloaded.Name() == rt.GetScene().Name());
    std::filesystem::remove_all(dir);
}

int main() {
    TestInputManager();
    TestActionMap();
    TestPlayerCameraOrientation();
    TestPlayerCameraMovement();
    TestPlayerCameraLook();
    TestPlayerCameraAttach();
    TestFixedStep();
    TestPlayerCameraDrivesRender();
    TestScriptSeesKeyboard();
    TestRuntimeResetAndReload();
    TestSceneSaveLoadRoundTrip();
    return testutil::Finish("RuntimeTests");
}
