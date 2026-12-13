#pragma once
#include <filesystem>
#include <string>

namespace zenigh {

// Crée la structure d'un projet : project.zenigh, Scenes/, Scripts/, Assets/
// et une scène Main.zscene contenant une caméra. Génération déterministe, sans IA.
class ProjectGenerator {
public:
    // Retourne false si le nom est invalide, si le projet existe déjà ou en cas d'erreur d'écriture.
    static bool Generate(const std::filesystem::path& directory, const std::string& name);
    static bool IsValidName(const std::string& name);
};

} // namespace zenigh
