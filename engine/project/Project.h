#pragma once
#include <filesystem>
#include <string>
#include "math/Math.h"
#include "renderer/SoftwareRasterizer.h"

namespace zenigh {

// Paramètres persistants d'un projet (.zenigh). Format texte clé=valeur,
// tolérant aux clés inconnues (compatibilité ascendante).
struct ProjectSettings {
    std::string name = "MonJeu";
    std::string engineVersion = "0.2.0";
    std::string mainScene = "Scenes/Main.zscene";
    std::string renderer = "software";       // "software" (opérationnel) ou "vulkan" (backend à venir)
    int windowWidth = 1280;
    int windowHeight = 720;
    bool vsync = true;
    float gravityY = -9.81f;
    int targetFps = 60;
};

// Un projet = un dossier + un fichier project.zenigh. La lecture valide le
// format et résout les chemins relativement au dossier du projet.
class Project {
public:
    // Ouvre un projet existant. Retourne false si le dossier/fichier est absent
    // ou si le format est inconnu (la structure reste inchangée).
    bool Open(const std::filesystem::path& projectDirectory);
    // Crée la structure d'un nouveau projet (échoue si project.zenigh existe).
    bool Create(const std::filesystem::path& directory, const std::string& name);
    bool Save() const;

    bool IsOpen() const noexcept { return m_open; }
    const ProjectSettings& Settings() const noexcept { return m_settings; }
    ProjectSettings& Settings() noexcept { return m_settings; }
    const std::filesystem::path& Directory() const noexcept { return m_directory; }
    std::filesystem::path MainScenePath() const { return m_directory / m_settings.mainScene; }
    std::filesystem::path AssetPath(const std::string& relative) const { return m_directory / relative; }

    // Contenu standard d'un fichier project.zenigh (utilisé par Create et les tests).
    static std::string Serialize(const ProjectSettings& settings);
    // Analyse un contenu ; retourne false si le format est inconnu.
    static bool Parse(const std::string& content, ProjectSettings& out);

    static bool IsValidName(const std::string& name);

private:
    bool m_open = false;
    std::filesystem::path m_directory;
    ProjectSettings m_settings;
};

} // namespace zenigh
