#include "runtime/GameRuntime.h"
#include <cmath>
#include "core/Logger.h"
#include "scene/Component.h"
#include "scripting/ScriptComponent.h"

namespace zenigh {

bool GameRuntime::LoadScene(const std::string& path) {
    m_scripts.Shutdown();
    m_scripts.Initialize();
    m_scripts.SetPhysics(&m_physics);
    BindScriptInput();
    m_scriptsStarted = false;
    Scene loaded;
    if (!loaded.Load(path)) return false;
    m_scene = std::move(loaded);
    m_scenePath = path;
    m_stats = RuntimeStats{};
    return true;
}

bool GameRuntime::Reset() {
    if (m_scenePath.empty()) return false;
    Scene fresh;
    if (!fresh.Load(m_scenePath)) return false;
    m_scene = std::move(fresh);
    m_stats = RuntimeStats{};
    m_scripts.Shutdown();
    m_scripts.Initialize();
    m_scripts.SetPhysics(&m_physics);
    BindScriptInput();
    m_scriptsStarted = false;
    LoadSceneScripts();
    return true;
}

void GameRuntime::CreateDemoScene() {
    m_scripts.SetPhysics(&m_physics);
    BindScriptInput();
    m_scripts.Shutdown();
    m_scripts.Initialize();
    m_scriptsStarted = false;
    m_stats = RuntimeStats{};
    m_scene.Clear();
    m_scene.SetName("Démo");

    // Caméra placée pour cadrer la scène entière (cible : (0, 1.5, 0)).
    // Le vecteur (position -> cible) = (-8, -5.5, -11) => distance ~14.6, soit
    // un FOV de 60° qui englobe le sol et la pyramide.
    auto camera = m_scene.CreateEntity("Camera");
    const Vec3 eye{10.0f, 7.0f, 12.0f};
    const Vec3 target{0.0f, 1.2f, 0.0f};
    const Vec3 toTarget = Normalized(target - eye);
    camera.GetTransform()->position = eye;
    // Retrouve les angles d'Euler (lacet + tangage) correspondant à la direction.
    const float pitch = std::asin(Clampf(toTarget.y, -1.0f, 1.0f));
    const float yaw = std::atan2(-toTarget.x, -toTarget.z);
    camera.GetTransform()->rotation = {pitch * kRadToDeg, yaw * kRadToDeg, 0.0f};
    m_scene.GetWorld().Add(camera.Id(), CameraComponent{});

    auto sun = m_scene.CreateEntity("Soleil");
    LightComponent light;
    light.direction = Normalized(Vec3{-0.4f, -1.0f, -0.35f});
    light.color = {1.0f, 0.95f, 0.85f};
    light.intensity = 1.05f;
    m_scene.GetWorld().Add(sun.Id(), light);

    auto ground = m_scene.CreateEntity("Sol");
    ground.GetTransform()->position = {0.0f, -0.30f, 0.0f};
    ground.GetTransform()->scale = {16.0f, 0.2f, 16.0f};
    MeshRendererComponent groundMesh;
    groundMesh.material.baseColor = {0.20f, 0.24f, 0.22f};
    groundMesh.material.roughness = 0.95f;
    m_scene.GetWorld().Add(ground.Id(), groundMesh);
    m_scene.GetWorld().Add(ground.Id(), BoxCollider{{0.5f, 0.5f, 0.5f}});
    RigidBody groundBody;
    groundBody.isStatic = true;
    m_scene.GetWorld().Add(ground.Id(), groundBody);

    // Pyramide de caisses pilotées par la physique.
    const Vec3 colors[3] = {{0.86f, 0.42f, 0.22f}, {0.25f, 0.55f, 0.85f}, {0.35f, 0.75f, 0.40f}};
    int index = 0;
    // Cubes de 1 m (demi-arête 0,5 × échelle 1) empilés SANS pénétration : le
    // sol est à y = -0,2 (dessus), le premier niveau repose donc à y = 0,5.
    // L'ancienne version espacait les niveaux de 0,55 m pour des cubes de 1 m :
    // 45 cm de recouvrement dès le premier pas → la pile explosait.
    // Pyramide classique : 3 caisses en bas, 2 au milieu, 1 en haut. Chaque
    // niveau est décalé d'une demi-largeur (0,51 m) pour reposer sur deux
    // caisses, sinon les caisses du haut flottent dans le vide.
    for (int level = 0; level < 3; ++level) {
        const int count = 3 - level;
        for (int i = 0; i < count; ++i) {
            auto cube = m_scene.CreateEntity("Caisse " + std::to_string(++index));
            cube.GetTransform()->position = {static_cast<float>(i) * 1.02f - static_cast<float>(count - 1) * 0.51f,
                                             0.3f + 0.5f + static_cast<float>(level) * 1.005f, 0.0f};
            MeshRendererComponent mesh;
            mesh.material.baseColor = colors[index % 3];
            mesh.material.roughness = 0.5f;
            m_scene.GetWorld().Add(cube.Id(), mesh);
            m_scene.GetWorld().Add(cube.Id(), BoxCollider{});
            m_scene.GetWorld().Add(cube.Id(), RigidBody{});
        }
    }

    auto sphere = m_scene.CreateEntity("Sphère");
    sphere.GetTransform()->position = {-3.2f, 4.5f, 1.5f};
    MeshRendererComponent sphereMesh;
    sphereMesh.primitive = PrimitiveType::Sphere;
    sphereMesh.material.baseColor = {0.85f, 0.78f, 0.28f};
    sphereMesh.material.metallic = 0.6f;
    sphereMesh.material.roughness = 0.25f;
    m_scene.GetWorld().Add(sphere.Id(), sphereMesh);
    m_scene.GetWorld().Add(sphere.Id(), SphereCollider{0.5f});
    RigidBody sphereBody;
    sphereBody.restitution = 0.65f;
    m_scene.GetWorld().Add(sphere.Id(), sphereBody);
    static const char* kSphereScript = R"(
let spin = 0;
function update(dt) {
    spin = spin + dt * 120;
    setRotation(spin, spin * 0.5, 0);
}
)";
    m_scripts.AttachSource(m_scene.GetWorld(), sphere.Id(), kSphereScript, "sphere_roulante.zs");

    auto lamp = m_scene.CreateEntity("Lampe");
    lamp.GetTransform()->position = {3.0f, 3.4f, 0.0f};
    LightComponent point;
    point.type = LightType::Point;
    point.color = {0.35f, 0.72f, 1.0f};
    point.intensity = 1.6f;
    point.range = 9.0f;
    m_scene.GetWorld().Add(lamp.Id(), point);
    MeshRendererComponent lampMesh;
    lampMesh.primitive = PrimitiveType::Sphere;
    lampMesh.material.baseColor = {0.4f, 0.8f, 1.0f};
    lampMesh.material.emission = {0.3f, 0.7f, 1.0f};
    m_scene.GetWorld().Add(lamp.Id(), lampMesh);
    // Démonstration du scripting : la lampe orbite autour de la scène et sa
    // lumière pulse. Le script est interprété par ZenScript à chaque frame.
    static const char* kLampScript = R"(
let angle = 0;
let baseY = 3.4;
function update(dt) {
    angle = angle + dt * 0.8;
    setPosition(cos(angle) * 4.2, baseY + sin(angle * 2.0) * 0.6, sin(angle) * 4.2);
}
)";
    m_scripts.AttachSource(m_scene.GetWorld(), lamp.Id(), kLampScript, "lampe_orbitale.zs");

    auto cylinder = m_scene.CreateEntity("Colonne");
    cylinder.GetTransform()->position = {-4.4f, 1.0f, -2.4f};
    MeshRendererComponent cylinderMesh;
    cylinderMesh.primitive = PrimitiveType::Cylinder;
    cylinderMesh.material.baseColor = {0.72f, 0.72f, 0.78f};
    cylinderMesh.material.metallic = 0.4f;
    m_scene.GetWorld().Add(cylinder.Id(), cylinderMesh);
    m_scene.GetWorld().Add(cylinder.Id(), BoxCollider{{0.5f, 1.0f, 0.5f}});
    RigidBody cylinderBody;
    cylinderBody.isStatic = true;
    m_scene.GetWorld().Add(cylinder.Id(), cylinderBody);
}

std::size_t GameRuntime::LoadSceneScripts(const std::string& projectRoot) {
    World& world = m_scene.GetWorld();
    std::size_t loaded = 0;
    auto join = [&projectRoot](const std::string& path) {
        if (path.empty() || path[0] == '/') return path;
        if (projectRoot.empty()) return path;
        std::string root = projectRoot;
        if (!root.empty() && root.back() != '/' && root.back() != '\\') root += '/';
        return root + path;
    };
    for (EntityId id : m_scene.Entities()) {
        const ScriptComponent* comp = world.Get<ScriptComponent>(id);
        if (!comp) continue;
        const std::string path = join(comp->scriptPath);
        if (path.empty() || path[0] == '<') {
            // Script inline (démo) : déjà attaché par CreateDemoScene.
            ++loaded;
            continue;
        }
        if (m_scripts.Attach(world, id, path)) ++loaded;
        else Logger::Warn("script non chargé : " + path + " (" + m_scripts.LastError() + ")");
    }
    m_scriptsStarted = false;
    return loaded;
}

void GameRuntime::Step(double dt) {
    if (!m_playing || m_paused) return;
    World& world = m_scene.GetWorld();
    // Les scripts tournent avant la physique : un script peut ainsi appliquer
    // une vitesse ou une position qui sera résolue dans le même pas.
    if (!m_scriptsStarted) {
        m_scripts.StartAll(world, m_stats.simulatedSeconds, m_stats.frames);
        m_scriptsStarted = true;
    }
    m_scripts.UpdateAll(world, dt, m_stats.simulatedSeconds, m_stats.frames);
    m_physics.Step(world, dt);
    // Les événements de collision sont distribués après le pas de physique, donc
    // à l'état exact que les scripts vont observer.
    m_scripts.DispatchCollisions(world, m_physics.Events(), &m_physics);
    world.Update(dt);
    m_stats.activeScripts = static_cast<std::uint32_t>(m_scripts.Count());
    m_stats.scriptErrors = static_cast<std::uint32_t>(m_scripts.ErrorCount());
    m_stats.frames += 1;
    m_stats.simulatedSeconds += dt;
    m_stats.collisionPairs = m_physics.LastPairCount();
}

void GameRuntime::Render(Framebuffer& target, int width, int height) {
    width = width > 0 ? width : (target.width > 0 ? target.width : 960);
    height = height > 0 ? height : (target.height > 0 ? target.height : 540);
    if (target.width != width || target.height != height) target.Resize(width, height);
    SceneView view = m_renderer.BuildView(m_scene.GetWorld(), m_scene.Entities(), width, height);
    m_renderer.Render(target, view, &m_stats.render);
}

void GameRuntime::Update(Framebuffer& target, double dt, int width, int height) {
    Step(dt);
    Render(target, width, height);
}

void GameRuntime::BindScriptInput() {
    m_scripts.SetKeyStateProvider([this](int code) { return m_input.IsDown(code); });
}

void GameRuntime::EndFrameInput() {
    if (!m_playerCameraActive) return;
    // La caméra libre doit exister dans la scène pour que BuildView la trouve :
    // elle devient la caméra active, les autres sont désactivées.
    if (m_playerCameraEntity.IsNull() || !m_scene.GetWorld().IsAlive(m_playerCameraEntity)) {
        m_playerCameraEntity = m_camera.AttachTo(m_scene, "Camera libre");
    }
    m_camera.ApplyTo(m_scene.GetWorld(), m_playerCameraEntity);
    m_scene.GetWorld().Each<CameraComponent>([this](EntityId id, CameraComponent& cam) {
        cam.active = (id == m_playerCameraEntity);
    });
}

int GameRuntime::FixedStep(double realDt, double fixedDt) {
    if (!m_playing || m_paused || realDt <= 0.0) return 0;
    if (fixedDt <= 0.0) fixedDt = 1.0 / 60.0;
    // Plafond : une frame très longue (débogage, mise en veille) ne doit pas
    // déclencher une tempête de pas qui ferait exploser la simulation.
    if (m_playerCameraActive) {
        m_camera.Update(m_input, realDt);
        EndFrameInput();
    }
    m_accumulator += std::min(realDt, 0.25);
    int steps = 0;
    while (m_accumulator >= fixedDt && steps < 8) {
        Step(fixedDt);
        m_accumulator -= fixedDt;
        ++steps;
    }
    return steps;
}

} // namespace zenigh
