#pragma once
#include <cstdint>
#include <filesystem>
#include <optional>
#include <vector>

namespace zenigh {

struct MeshData {
    std::vector<float> positions;       // x,y,z consécutifs
    std::vector<std::uint32_t> indices;
};

// Interface seulement (V0.1) : aucune implémentation de décodage pour l'instant.
class IModelLoader {
public:
    virtual ~IModelLoader() = default;
    virtual std::optional<MeshData> Load(const std::filesystem::path& file) = 0;
};

} // namespace zenigh
