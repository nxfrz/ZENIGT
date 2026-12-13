#include "resources/AssetManager.h"
#include <fstream>
#include <iterator>
#include "core/Logger.h"

namespace zenigh {

bool AssetManager::IsSafeRelative(const std::string& path) {
    if (path.empty()) return false;
    std::filesystem::path p(path);
    if (p.is_absolute() || p.has_root_name() || p.has_root_directory()) return false;
    for (const auto& part : p)
        if (part == "..") return false;
    return true;
}

AssetHandle AssetManager::Register(const std::string& relativePath) {
    if (!IsSafeRelative(relativePath)) {
        Logger::Warn("AssetManager : chemin refusé : " + relativePath);
        return {};
    }
    auto it = m_index.find(relativePath);
    if (it != m_index.end()) return AssetHandle{it->second};
    m_paths.push_back(relativePath);
    const auto id = static_cast<std::uint32_t>(m_paths.size());
    m_index.emplace(relativePath, id);
    return AssetHandle{id};
}

bool AssetManager::IsKnown(AssetHandle h) const noexcept {
    return h.id != 0 && h.id <= m_paths.size();
}

std::string AssetManager::RelativePath(AssetHandle h) const {
    return IsKnown(h) ? m_paths[h.id - 1] : std::string{};
}

std::filesystem::path AssetManager::FullPath(AssetHandle h) const {
    return IsKnown(h) ? m_root / m_paths[h.id - 1] : std::filesystem::path{};
}

bool AssetManager::Exists(AssetHandle h) const {
    std::error_code ec;
    return IsKnown(h) && std::filesystem::is_regular_file(FullPath(h), ec);
}

std::vector<std::string> AssetManager::MissingAssets() const {
    std::vector<std::string> missing;
    for (std::size_t i = 0; i < m_paths.size(); ++i)
        if (!Exists(AssetHandle{static_cast<std::uint32_t>(i + 1)})) missing.push_back(m_paths[i]);
    return missing;
}

std::optional<std::vector<std::uint8_t>> AssetManager::ReadBinary(AssetHandle h) const {
    if (!Exists(h)) return std::nullopt;
    std::ifstream in(FullPath(h), std::ios::binary);
    if (!in) return std::nullopt;
    return std::vector<std::uint8_t>((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

} // namespace zenigh
