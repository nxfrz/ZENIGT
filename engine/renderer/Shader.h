#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace zenigh {

// Charge un module SPIR-V compilé (.spv) et vérifie son en-tête.
// La création du VkShaderModule viendra avec le backend Vulkan.
class Shader {
public:
    bool LoadSpirv(const std::string& path);
    const std::vector<std::uint32_t>& Words() const noexcept { return m_words; }
    bool IsLoaded() const noexcept { return !m_words.empty(); }

private:
    std::vector<std::uint32_t> m_words;
};

} // namespace zenigh
