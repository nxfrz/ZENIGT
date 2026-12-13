#include <filesystem>
#include <fstream>
#include "TestUtil.h"
#include "ai/Assistant.h"
#include "ai/CodeHelper.h"
#include "ai/ProjectGenerator.h"
#include "ai/VoiceAssistant.h"
#include "resources/AssetManager.h"

using namespace zenigh;

static void TestAssets() {
    auto dir = testutil::MakeTempDir("assets");
    std::filesystem::create_directories(dir / "textures");
    { std::ofstream f(dir / "textures" / "a.bin", std::ios::binary); f << "ABC"; }

    AssetManager am;
    am.SetRoot(dir);
    AssetHandle a = am.Register("textures/a.bin");
    AssetHandle again = am.Register("textures/a.bin");
    AssetHandle missing = am.Register("textures/absent.png");
    CHECK(a.IsValid() && a == again && am.Count() == 2);
    CHECK(am.Exists(a) && !am.Exists(missing));
    CHECK(am.MissingAssets().size() == 1 && am.MissingAssets()[0] == "textures/absent.png");
    auto bytes = am.ReadBinary(a);
    CHECK(bytes && bytes->size() == 3 && (*bytes)[0] == 'A');
    CHECK(!am.ReadBinary(missing));

    CHECK(!am.Register("../secret.txt").IsValid());
    CHECK(!am.Register("a/../../b").IsValid());
    CHECK(!am.Register("/etc/passwd").IsValid());
    CHECK(!am.Register("").IsValid());
    CHECK(am.Count() == 2);
    std::filesystem::remove_all(dir);
}

static void TestProjectGenerator() {
    auto dir = testutil::MakeTempDir("project");
    auto proj = dir / "MonJeu";
    CHECK(ProjectGenerator::Generate(proj, "Mon Jeu"));
    CHECK(std::filesystem::exists(proj / "project.zenigh"));
    CHECK(std::filesystem::exists(proj / "Scenes" / "Main.zscene"));
    CHECK(std::filesystem::is_directory(proj / "Scripts"));
    CHECK(std::filesystem::is_directory(proj / "Assets"));
    CHECK(!ProjectGenerator::Generate(proj, "Mon Jeu"));        // existe déjà
    CHECK(!ProjectGenerator::Generate(dir / "X", "../evil"));    // nom invalide
    CHECK(!ProjectGenerator::IsValidName(""));
    std::filesystem::remove_all(dir);
}

struct Echo : IAIProvider {
    std::string Name() const override { return "echo"; }
    std::optional<std::string> Complete(const std::string& p) override { return "re:" + p; }
};

static void TestAiStubs() {
    Assistant a;
    CHECK(!a.HasProvider() && !a.Ask("x"));
    a.SetProvider(std::make_shared<Echo>());
    auto r = a.Ask("salut");
    CHECK(r && *r == "re:salut");
    CodeHelper ch;
    CHECK(!ch.ExplainError("log"));
    VoiceAssistant v;
    CHECK(!v.Initialize() && !v.IsInitialized());                // honnête : non implémenté
}

int main() {
    TestAssets(); TestProjectGenerator(); TestAiStubs();
    return testutil::Finish("AssetTests");
}
