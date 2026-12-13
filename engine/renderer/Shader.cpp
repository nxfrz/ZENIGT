#include "renderer/Shader.h"
#include <cstring>
#include <fstream>
#include <iterator>
#include "core/Logger.h"

namespace zenigh {

bool Shader::LoadSpirv(const std::string& path) {
    m_words.clear();
    std::ifstream in(path, std::ios::binary);
    if (!in) { Logger::Error("Shader : fichier introuvable : " + path); return false; }
    std::vector<char> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    if (bytes.size() < 20 || bytes.size() % 4 != 0) {
        Logger::Error("Shader : taille SPIR-V invalide : " + path);
        return false;
    }
    std::vector<std::uint32_t> words(bytes.size() / 4);
    std::memcpy(words.data(), bytes.data(), bytes.size());
    if (words[0] != 0x07230203u && words[0] != 0x03022307u) {
        Logger::Error("Shader : nombre magique SPIR-V absent : " + path);
        return false;
    }
    m_words = std::move(words);
    return true;
}

} // namespace zenigh
