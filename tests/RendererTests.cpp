#include <cstdint>
#include <filesystem>
#include <fstream>
#include "TestUtil.h"
#include "renderer/Renderer.h"
#include "renderer/Shader.h"

using namespace zenigh;

static void WriteWords(const std::filesystem::path& p, std::initializer_list<std::uint32_t> words) {
    std::ofstream f(p, std::ios::binary);
    for (auto w : words) f.write(reinterpret_cast<const char*>(&w), 4);
}

int main() {
    // Le backend Vulkan n'existe pas encore : ce test documente cet état.
    Renderer r;
    CHECK(!r.Initialize());
    CHECK(!r.IsInitialized());
    CHECK(!VulkanContext::kImplemented);

    auto dir = testutil::MakeTempDir("shader");
    WriteWords(dir / "ok.spv", {0x07230203u, 0x00010000u, 0u, 1u, 0u});
    WriteWords(dir / "bad.spv", {0xDEADBEEFu, 0u, 0u, 0u, 0u});
    { std::ofstream f(dir / "short.spv", std::ios::binary); f << "xyz"; }

    Shader s;
    CHECK(s.LoadSpirv((dir / "ok.spv").string()) && s.IsLoaded() && s.Words().size() == 5);
    CHECK(!s.LoadSpirv((dir / "bad.spv").string()) && !s.IsLoaded());
    CHECK(!s.LoadSpirv((dir / "short.spv").string()));
    CHECK(!s.LoadSpirv((dir / "absent.spv").string()));
    std::filesystem::remove_all(dir);
    return testutil::Finish("RendererTests");
}
