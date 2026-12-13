#include <cmath>
#include <filesystem>
#include <set>
#include "TestUtil.h"
#include "renderer/Mesh.h"
#include "renderer/SceneRenderer.h"
#include "renderer/SoftwareRasterizer.h"
#include "runtime/GameRuntime.h"
#include "scene/Component.h"

using namespace zenigh;

static bool Near(float a, float b, float eps = 1e-3f) { return std::fabs(a - b) <= eps; }

// Chaque primitive doit être un maillage valide, centré, avec des normales
// unitaires et une orientation cohérente.
static void CheckMesh(const MeshData& m, const char* name) {
    CHECK(m.IsValid());
    CHECK(m.TriangleCount() > 0);
    CHECK(m.bounds.valid);
    for (const Vertex& v : m.vertices) {
        const float n = Length(v.normal);
        CHECK(n > 0.5f && n < 1.5f);
    }
    // Le centre des bornes doit être proche de l'origine.
    const Vec3 c = m.bounds.Center();
    CHECK(std::fabs(c.x) < 0.1f && std::fabs(c.y) < 0.1f && std::fabs(c.z) < 0.1f);
    (void)name;
}

static void TestPrimitives() {
    CheckMesh(MakeCube(), "cube");
    CheckMesh(MakeSphere(), "sphere");
    CheckMesh(MakePlane(), "plane");
    CheckMesh(MakeCylinder(), "cylinder");
    CheckMesh(MakeCone(), "cone");

    CHECK(MakeCube().TriangleCount() == 12);
    CHECK(MakeCube().vertices.size() == 24);           // 6 faces x 4 sommets (normales nettes)
    const MeshData sphere = MakeSphere(16, 8);
    CHECK(sphere.TriangleCount() == 16 * 8 * 2);
    CHECK(MakePlane(2.0f, 4).TriangleCount() == 4 * 4 * 2);

    // Une sphère de rayon 0.5 tient dans [-0.5, 0.5].
    const MeshData s = MakeSphere(24, 12, 0.5f);
    CHECK(Near(s.bounds.max.x, 0.5f, 0.02f) && Near(s.bounds.min.y, -0.5f, 0.02f));

    // Fusion
    MeshData merged = MakeCube();
    const std::size_t before = merged.vertices.size();
    Merge(merged, MakeCube());
    CHECK(merged.vertices.size() == before * 2);
    CHECK(merged.TriangleCount() == 24);

    // Transformation : un cube unité mis à l'échelle 2 a des bornes de 1.
    MeshData scaled = MakeCube();
    scaled.Transform(Mat4::Scale(2.0f));
    CHECK(Near(scaled.bounds.max.x, 1.0f, 0.01f));
}

static void TestFramebuffer() {
    Framebuffer fb;
    CHECK(!fb.IsValid());
    fb.Resize(64, 48);
    CHECK(fb.IsValid() && fb.width == 64 && fb.height == 48);
    fb.Clear({1.0f, 0.5f, 0.0f, 1.0f});
    const std::uint8_t* p = fb.PixelAt(10, 10);
    CHECK(p[0] == 255 && p[1] == 128 && p[2] == 0 && p[3] == 255);
    CHECK(fb.Coverage() > 0.99f);

    Framebuffer black;
    black.Resize(8, 8);
    black.Clear({0, 0, 0, 1});
    CHECK(black.Coverage() == 0.0f);

    auto dir = testutil::MakeTempDir("ppm");
    const auto file = (dir / "frame.ppm").string();
    CHECK(fb.SavePpm(file.c_str()));
    CHECK(std::filesystem::exists(file) && std::filesystem::file_size(file) > 64 * 48 * 3);
    std::filesystem::remove_all(dir);
}

// Le test central : on rend réellement une scène 3D et on vérifie l'image.
static void TestRenderCube() {
    SoftwareRasterizer raster;
    Framebuffer fb;
    fb.Resize(320, 240);

    const MeshData cube = MakeCube();
    RasterItem item;
    item.mesh = &cube;
    item.baseColor = {0.9f, 0.5f, 0.2f};

    Camera camera;
    camera.position = {0, 0, -4};
    camera.target = {0, 0, 0};
    camera.fovYDegrees = 60.0f;

    RenderSettings settings;
    settings.supersampling = 1;
    settings.fogDensity = 0.0f;
    settings.skyTop = {0, 0, 0};
    settings.skyBottom = {0, 0, 0};
    settings.ambient = {0.1f, 0.1f, 0.1f};

    DirectionalLight sun;
    sun.direction = {0, -1, 0.3f};
    sun.intensity = 1.2f;

    RenderStats stats;
    raster.Render(fb, camera, {item}, {sun}, {}, settings, &stats);

    CHECK(stats.trianglesSubmitted == 12);
    CHECK(stats.trianglesDrawn > 0);
    CHECK(stats.fragments > 1000);                       // le cube couvre le centre
    const float coverage = fb.Coverage();
    // Un cube de 1 m à 4 m avec un FOV de 60° occupe ~5 % de l'image.
    CHECK(coverage > 0.02f && coverage < 0.4f);

    // Un point à l'intérieur de la face avant (pas le centre : le centre est un
    // sommet partagé, donc plus sombre) doit montrer la teinte orange du cube.
    const std::uint8_t* inside = fb.PixelAt(180, 130);
    CHECK(inside[0] > 40 && inside[0] > inside[2]);

    // Les coins restent le ciel noir.
    const std::uint8_t* corner = fb.PixelAt(2, 2);
    CHECK(corner[0] == 0 && corner[1] == 0 && corner[2] == 0);
}

static void TestDepthAndCulling() {
    SoftwareRasterizer raster;
    const MeshData cube = MakeCube();
    Camera camera;
    camera.position = {0, 0, -6};
    camera.target = {0, 0, 0};
    RenderSettings settings;
    settings.supersampling = 1;
    settings.fogDensity = 0.0f;
    settings.skyTop = settings.skyBottom = {0, 0, 0};
    DirectionalLight sun;
    sun.direction = {0, 0, -1};

    // Deux cubes superposés : le bleu (proche) doit masquer le rouge (loin).
    RasterItem far;
    far.mesh = &cube;
    far.baseColor = {1, 0, 0};
    far.model = Mat4::Translation({0, 0, 2});
    RasterItem nearCube;
    nearCube.mesh = &cube;
    nearCube.baseColor = {0, 0, 1};
    nearCube.model = Mat4::Translation({0, 0, 0});

    Framebuffer fb;
    fb.Resize(160, 120);
    raster.Render(fb, camera, {far, nearCube}, {sun}, {}, settings);
    const std::uint8_t* p = fb.PixelAt(80, 60);
    CHECK(p[2] > p[0]);                                   // bleu devant rouge

    // Culling : seules les faces tournées vers la caméra sont dessinées.
    // Un cube vu de face montre 3 faces (1 avant + 4 tranches vues de biais) :
    // 12 triangles soumis, 10 éliminés, 2 dessinés.
    RenderStats stats;
    RasterItem only = nearCube;
    only.baseColor = {1, 1, 1};
    raster.Render(fb, camera, {only}, {sun}, {}, settings, &stats);
    CHECK(stats.trianglesSubmitted == 12);
    CHECK(stats.trianglesDrawn > 0 && stats.trianglesDrawn < stats.trianglesSubmitted);
    // Cube à 5.5 m, FOV 60 deg à 160x120 : la face avant mesure ~19x19 px.
    CHECK(stats.fragments > 250);

    // Objet derrière la caméra (chargé à z = -50 alors qu'elle regarde vers +z) :
    // le culling de frustum doit tout éliminer avant même la rasterisation.
    RasterItem behind;
    behind.mesh = &cube;
    behind.model = Mat4::Translation({0, 0, -50});
    raster.Render(fb, camera, {behind}, {sun}, {}, settings, &stats);
    CHECK(stats.trianglesDrawn == 0);
    CHECK(stats.fragments == 0);
    CHECK(stats.trianglesCulled == 12);
}

static void TestLightsAndFog() {
    SoftwareRasterizer raster;
    const MeshData cube = MakeCube();
    Camera camera;
    camera.position = {0, 0, -4};
    camera.target = {0, 0, 0};
    RenderSettings settings;
    settings.supersampling = 1;
    settings.fogDensity = 0.0f;
    settings.skyTop = settings.skyBottom = {0, 0, 0};
    settings.ambient = {0, 0, 0};

    RasterItem item;
    item.mesh = &cube;
    item.baseColor = {1, 1, 1};

    DirectionalLight sun;
    // La face avant du cube a pour normale (0,0,-1). Pour l'éclairer, la lumière
    // doit se propager vers +z (l'observateur est en z = -4).
    sun.direction = {0, 0, 1};
    sun.color = {1, 0, 0};
    sun.intensity = 1.0f;

    Framebuffer fb;
    fb.Resize(120, 90);
    raster.Render(fb, camera, {item}, {sun}, {}, settings);
    const std::uint8_t* p = fb.PixelAt(60, 45);
    CHECK(p[0] > p[1] && p[0] > p[2]);                   // teinté rouge

    // Lumière ponctuelle proche : la face avant s'éclaire aussi.
    PointLight point;
    point.position = {0, 0, -2};
    point.color = {0, 1, 0};
    point.intensity = 2.0f;
    point.range = 10.0f;
    raster.Render(fb, camera, {item}, {}, {point}, settings);
    const std::uint8_t* q = fb.PixelAt(60, 45);
    CHECK(q[1] > q[0]);                                   // teinté vert

    // Brouillard fort : l'objet lointain est atténué vers la couleur de brouillard.
    RenderSettings foggy = settings;
    foggy.fogDensity = 0.35f;
    foggy.fogColor = {0.0f, 0.0f, 1.0f};
    raster.Render(fb, camera, {item}, {sun}, {}, foggy);
    const std::uint8_t* r = fb.PixelAt(60, 45);
    CHECK(r[2] > r[0]);                                   // dominante bleue
}

static void TestRenderedImageIsStable() {
    // Le rendu est déterministe : deux rendus identiques donnent les mêmes octets.
    GameRuntime runtime;
    runtime.CreateDemoScene();
    Framebuffer a, b;
    runtime.Render(a, 200, 150);
    runtime.Render(b, 200, 150);
    CHECK(a.pixels.size() == b.pixels.size());
    CHECK(a.pixels == b.pixels);
    CHECK(a.Coverage() > 0.5f);                           // la scène de démo remplit l'image
    CHECK(runtime.Stats().render.fragments > 10000);      // beaucoup de géométrie rendue

    // Le runtime de démo contient du rendu, de la physique et plusieurs entités.
    CHECK(runtime.GetScene().Entities().size() >= 10);
    CHECK(runtime.Stats().render.trianglesDrawn > 0);

    // Une image de démo est disponible pour inspection humaine/CI.
    auto dir = testutil::MakeTempDir("demo_render");
    CHECK(a.SavePpm((dir / "demo.ppm").string().c_str()));
    std::filesystem::remove_all(dir);
}

static void TestSceneView() {
    SceneRenderer renderer;
    Scene scene("Vue");
    auto camera = scene.CreateEntity("Cam");
    camera.GetTransform()->position = {0, 0, -5};
    scene.GetWorld().Add(camera.Id(), CameraComponent{});

    auto light = scene.CreateEntity("Sun");
    LightComponent l;
    l.direction = {0, -1, 0};
    scene.GetWorld().Add(light.Id(), l);

    auto cube = scene.CreateEntity("Cube");
    MeshRendererComponent mesh;
    mesh.primitive = PrimitiveType::Sphere;
    mesh.material.baseColor = {0.2f, 0.4f, 0.6f};
    scene.GetWorld().Add(cube.Id(), mesh);

    auto hidden = scene.CreateEntity("Cache");
    MeshRendererComponent hiddenMesh;
    hiddenMesh.visible = false;
    scene.GetWorld().Add(hidden.Id(), hiddenMesh);

    SceneView view = renderer.BuildView(scene.GetWorld(), scene.Entities(), 320, 240);
    CHECK(view.items.size() == 1);                        // l'invisible est ignoré
    CHECK(view.directionalLights.size() == 1);
    CHECK(view.camera.position.x == 0.0f && view.camera.position.z == -5.0f);
    CHECK(view.items[0].baseColor.z > view.items[0].baseColor.x);

    // La caméra regarde vers -Z : la cible est devant.
    CHECK(view.camera.target.z < view.camera.position.z);

    // Sans caméra ni lumière : valeurs par défaut (jamais de scène noire).
    Scene empty("Vide");
    SceneView fallback = renderer.BuildView(empty.GetWorld(), empty.Entities(), 100, 100);
    CHECK(!fallback.directionalLights.empty());
}

int main() {
    TestPrimitives();
    TestFramebuffer();
    TestRenderCube();
    TestDepthAndCulling();
    TestLightsAndFog();
    TestRenderedImageIsStable();
    TestSceneView();
    return testutil::Finish("RenderTests");
}
