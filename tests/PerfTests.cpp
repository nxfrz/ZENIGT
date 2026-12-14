// Tests de performance : vérifient que le rasterizer reste dans un budget de
// temps réaliste pour un jeu. Les seuils sont volontairement larges (×3 environ)
// pour ne pas échouer sur une machine lente ou chargée, tout en détectant une
// régression d'ordre de grandeur (le shading est passé de 140 ms à 18 ms).
#include <chrono>
#include <cstdio>

#include "TestUtil.h"
#include "renderer/SoftwareRasterizer.h"
#include "runtime/GameRuntime.h"

using namespace zenigh;

static double TimeRender(Framebuffer& fb, GameRuntime& rt, const SceneView& view, int iterations) {
    RenderStats stats;
    rt.GetRenderer().Render(fb, view, &stats);       // chauffe les caches
    const auto start = std::chrono::high_resolution_clock::now();
    for (int i = 0; i < iterations; ++i) rt.GetRenderer().Render(fb, view, &stats);
    const auto end = std::chrono::high_resolution_clock::now();
    return std::chrono::duration<double, std::milli>(end - start).count() / iterations;
}

static void TestDemoFrameBudget() {
    GameRuntime rt;
    rt.CreateDemoScene();
    Framebuffer fb;
    const SceneView view =
        rt.GetRenderer().BuildView(rt.GetScene().GetWorld(), rt.GetScene().Entities(), 640, 400);
    const double ms = TimeRender(fb, rt, view, 5);
    std::printf("[perf] démo 640x400 : %.2f ms (%.0f fps)\n", ms, 1000.0 / ms);
    // Avant optimisation : 140 ms. Après : ~18 ms. Seuil à 60 ms = marge ×3.
    CHECK(ms < 60.0);
}

static void TestLargeTriangleBudget() {
    // Un triangle qui couvre l'écran est le pire cas du rasterizer : 197k
    // fragments issus d'un seul triangle. Il ne doit pas exploser le budget.
    SoftwareRasterizer raster;
    Framebuffer fb;
    fb.Resize(640, 400);
    MeshData quad;
    quad.vertices = {
        {{-100, -1, -100}, {0, 1, 0}, {0, 0}},
        {{100, -1, -100}, {0, 1, 0}, {1, 0}},
        {{100, -1, 100}, {0, 1, 0}, {1, 1}},
        {{-100, -1, 100}, {0, 1, 0}, {0, 1}},
    };
    quad.indices = {0, 1, 2, 0, 2, 3};
    RasterItem item;
    item.mesh = &quad;
    item.baseColor = {0.2f, 0.24f, 0.22f};
    Camera camera;
    camera.position = {0, 7, 12};
    camera.target = {0, 1.2f, 0};
    RenderSettings settings;
    settings.supersampling = 1;
    settings.fogDensity = 0.0f;
    DirectionalLight sun;
    sun.direction = {-0.4f, -1.0f, -0.35f};

    RenderStats stats;
    raster.Render(fb, camera, {item}, {sun}, {}, settings, &stats);
    CHECK(stats.fragments > 100000);                 // le quad couvre bien l'écran

    const auto start = std::chrono::high_resolution_clock::now();
    for (int i = 0; i < 5; ++i) raster.Render(fb, camera, {item}, {sun}, {}, settings, &stats);
    const auto end = std::chrono::high_resolution_clock::now();
    const double ms = std::chrono::duration<double, std::milli>(end - start).count() / 5;
    std::printf("[perf] quad plein écran : %.2f ms pour %llu fragments (%.0f ns/frag)\n", ms,
                static_cast<unsigned long long>(stats.fragments),
                ms * 1e6 / static_cast<double>(stats.fragments));
    CHECK(ms < 60.0);
    // Coût par fragment : doit rester sous 200 ns (mesuré ~65 ns).
    CHECK(ms * 1e6 / static_cast<double>(stats.fragments) < 200.0);
}

static void TestSimulationStepBudget() {
    // La physique + les scripts doivent tenir dans une frame à 60 fps.
    GameRuntime rt;
    rt.CreateDemoScene();
    Framebuffer fb;
    rt.Update(fb, 1.0 / 60.0, 160, 120);              // chauffe
    const auto start = std::chrono::high_resolution_clock::now();
    const int iterationCount = 60;
    for (int i = 0; i < iterationCount; ++i) rt.Step(1.0 / 60.0);
    const auto end = std::chrono::high_resolution_clock::now();
    const double ms = std::chrono::duration<double, std::milli>(end - start).count() / iterationCount;
    std::printf("[perf] pas de simulation : %.3f ms\n", ms);
    CHECK(ms < 8.0);                                  // budget frame 16 ms, moitié pour le rendu
    CHECK(rt.Stats().frames == static_cast<std::uint64_t>(iterationCount + 1));
}

static void TestScriptExecutionBudget() {
    // 10 scripts qui tournent 600 fois : le langage interprété doit rester
    // assez rapide pour du gameplay (pas de frame drop dû au scripting).
    GameRuntime rt;
    rt.CreateDemoScene();
    World& world = rt.GetScene().GetWorld();
    const char* src =
        "let acc = 0;\n"
        "function update(dt) {\n"
        "  for (let i = 0; i < 20; i = i + 1) { acc = acc + sin(i) * dt; }\n"
        "  setRotation(0, acc * 100, 0);\n"
        "}\n";
    for (int i = 0; i < 10; ++i) {
        Entity e = rt.GetScene().CreateEntity("Script" + std::to_string(i));
        rt.GetScripts().AttachSource(world, e.Id(), src, "budget.zs");
    }
    CHECK(rt.GetScripts().Count() >= 10);

    const auto start = std::chrono::high_resolution_clock::now();
    for (int i = 0; i < 60; ++i) rt.Step(1.0 / 60.0);
    const auto end = std::chrono::high_resolution_clock::now();
    const double ms = std::chrono::duration<double, std::milli>(end - start).count() / 60;
    std::printf("[perf] 12 scripts (240 iter/frame) : %.3f ms/frame\n", ms);
    CHECK(rt.GetScripts().ErrorCount() == 0);
    CHECK(ms < 10.0);
}

static void TestFramebufferAutoResize() {
    // Un framebuffer non redimensionné ne doit pas produire un rendu vide
    // silencieux : le rasterizer le redimensionne lui-même.
    SoftwareRasterizer raster;
    Framebuffer fb;
    CHECK(!fb.IsValid());
    const MeshData cube = MakeCube();
    RasterItem item;
    item.mesh = &cube;
    Camera camera;
    camera.position = {0, 0, -4};
    camera.target = {0, 0, 0};
    RenderSettings settings;
    settings.supersampling = 1;
    RenderStats stats;
    raster.Render(fb, camera, {item}, {}, {}, settings, &stats);
    CHECK(fb.IsValid());
    CHECK(stats.trianglesSubmitted > 0);
    CHECK(stats.fragments > 0);
}

int main() {
    TestDemoFrameBudget();
    TestLargeTriangleBudget();
    TestSimulationStepBudget();
    TestScriptExecutionBudget();
    TestFramebufferAutoResize();
    return testutil::Finish("PerfTests");
}
