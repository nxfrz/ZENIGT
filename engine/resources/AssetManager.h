#pragma once
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>
#include "resources/ResourceHandle.h"

namespace zenigh {

struct AssetTag {};
using AssetHandle = ResourceHandle<AssetTag>;

// Registre de fichiers de ressources relatifs à une racine.
// Sécurité : les chemins absolus et ceux contenant « .. » sont refusés.
class AssetManager {
public:
    void SetRoot(std::filesystem::path root) { m_root = std::move(root); }
    const std::filesystem::path& Root() const noexcept { return m_root; }

    // Retourne un handle invalide si le chemin est refusé. Idempotent.
    AssetHandle Register(const std::string& relativePath);
    bool IsKnown(AssetHandle h) const noexcept;
    bool Exists(AssetHandle h) const;
    std::string RelativePath(AssetHandle h) const;
    std::filesystem::path FullPath(AssetHandle h) const;
    std::vector<std::string> MissingAssets() const;
    std::optional<std::vector<std::uint8_t>> ReadBinary(AssetHandle h) const;
    std::size_t Count() const noexcept { return m_paths.size(); }

    static bool IsSafeRelative(const std::string& path);

private:
    std::filesystem::path m_root;
    std::vector<std::string> m_paths;
    std::unordered_map<std::string, std::uint32_t> m_index;
};

} // namespace zenigh
