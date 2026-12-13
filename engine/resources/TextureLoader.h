#pragma once
#include <cstdint>
#include <filesystem>
#include <optional>
#include <vector>

namespace zenigh {

struct ImageData {
    std::uint32_t width = 0, height = 0, channels = 0;
    std::vector<std::uint8_t> pixels;
};

// Interface seulement (V0.1) : aucune implémentation de décodage pour l'instant.
class ITextureLoader {
public:
    virtual ~ITextureLoader() = default;
    virtual std::optional<ImageData> Load(const std::filesystem::path& file) = 0;
};

} // namespace zenigh
