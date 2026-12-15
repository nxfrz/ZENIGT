// Tests du lecteur de jeu (l'exécutable qui fait tourner un projet).
//
// On vérifie le parcours complet : un projet sur disque, une scène, un script
// attaché, puis N frames — la rotation du cube doit changer. C'est la preuve
// qu'un jeu exporté s'exécute réellement, pas seulement qu'il se compile.
#include <cmath>
#include <filesystem>
#include <fstream>
#include <string>

#include "PlayerCore.h"
#include "scripting/ScriptComponent.h"
#include "project/Project.h"
#include "TestUtil.h"

using namespace zenigh;

namespace {

namespace fs = std::filesystem;

// Angle Y de l'entité nommée, en degrés.
float RotationY(const Scene& scene, const std::string& name) {
    for (const EntityId id : scene.Entities()) {
        const auto* n = scene.GetWorld().Get<NameComponent>(id);
        const auto* t = scene.GetWorld().Get<Transform>(id);
        if (n && t && n->name == name) return t->rotation.y;
    }
    return NAN;
}

} // namespace

static void TestPlayerRunsProjectScripts() {
    std::error_code ec;
    const fs::path root = fs::temp_directory_path(ec) / "zenigh_player_test";
    fs::remove_all(root, ec);
    fs::create_directories(root, ec);

    // Projet minimal, comme en créerait l'éditeur.
    Project project;
    CHECK(project.Create(root, "JeuTest"));

    // Script qui fait tourner l'entité : preuve visible que le jeu tourne.
    fs::create_directories(root / "Scripts", ec);
    {
        std::ofstream out(root / "Scripts" / "spin.zs", std::ios::binary | std::ios::trunc);
        out << "let spin = 0;\n"
               "function update(dt) {\n"
               "    spin = spin + dt * 90;\n"
               "    setRotation(0, spin, 0);\n"
               "}\n";
    }

    // On attache le script au cube de la scène de démarrage.
    {
        Scene scene;
        CHECK(scene.Load(project.MainScenePath().string()));
        EntityId cube{};
        for (const EntityId id : scene.Entities()) {
            const auto* n = scene.GetWorld().Get<NameComponent>(id);
            if (n && n->name == "Cube") cube = id;
        }
        CHECK(!cube.IsNull());
        scene.GetWorld().Add(cube, ScriptComponent{"Scripts/spin.zs", "spin"});
        CHECK(scene.Save(project.MainScenePath().string()));
    }

    player::PlayerCore runner;
    player::PlayerCore::Options options;
    options.headless = true;
    options.width = 160;
    options.height = 90;
    CHECK(runner.LoadProject(root.string(), options));
    CHECK(runner.IsLoaded());

    const float before = RotationY(runner.Runtime().GetScene(), "Cube");
    runner.RunFrames(120);                       // deux secondes à 60 Hz
    const float after = RotationY(runner.Runtime().GetScene(), "Cube");

    CHECK(runner.Stats().frames == 120);
    CHECK(runner.Stats().simulatedSeconds > 1.9);   // la simulation a bien avancé
    CHECK(std::isfinite(before) && std::isfinite(after));
    CHECK(std::fabs(after - before) > 5.0f);        // le script a tourné

    fs::remove_all(root, ec);
}

static void TestPlayerRefusesBrokenProject() {
    std::error_code ec;
    player::PlayerCore runner;
    CHECK(!runner.LoadProject("/dossier/qui/n/existe/pas"));
    CHECK(!runner.IsLoaded());
    CHECK(!runner.Error().empty());
}

// Le rendu hors écran doit produire une image non uniforme : sinon un jeu
// « tournerait » sans jamais rien afficher.
static void TestPlayerRendersFrames() {
    std::error_code ec;
    const fs::path root = fs::temp_directory_path(ec) / "zenigh_player_render";
    fs::remove_all(root, ec);
    fs::create_directories(root, ec);

    Project project;
    CHECK(project.Create(root, "RenduTest"));

    player::PlayerCore runner;
    player::PlayerCore::Options options;
    options.headless = false;
    options.width = 320;
    options.height = 180;
    CHECK(runner.LoadProject(root.string(), options));
    runner.Frame(1.0 / 60.0);

    const Framebuffer& fb = runner.FramebufferRef();
    CHECK(fb.IsValid());
    // Quelques pixels doivent différer du premier : une scène réelle n'est pas
    // un aplat de couleur.
    bool varied = false;
    const std::uint8_t* first = fb.PixelAt(0, 0);
    for (int y = 0; y < fb.height && !varied; y += 3) {
        for (int x = 0; x < fb.width && !varied; x += 3) {
            const std::uint8_t* p = fb.PixelAt(x, y);
            varied = std::fabs(static_cast<int>(p[0]) - static_cast<int>(first[0])) > 8 ||
                     std::fabs(static_cast<int>(p[1]) - static_cast<int>(first[1])) > 8;
        }
    }
    CHECK(varied);

    fs::remove_all(root, ec);
}

int main() {
    TestPlayerRunsProjectScripts();
    TestPlayerRefusesBrokenProject();
    TestPlayerRendersFrames();
    return testutil::Finish("PlayerTests");
}
