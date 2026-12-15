#include "PlayerCore.h"

#include <filesystem>
#include <system_error>

#include "core/Logger.h"

namespace zenigh::player {
namespace fs = std::filesystem;

namespace {

// Un projet exporté est copié à côté de l'exécutable : on cherche donc
// project.zenigh dans le dossier donné, puis dans son parent (cas où le jeu est
// lancé depuis son sous-dossier Build).
fs::path FindProjectFile(const fs::path& start) {
    std::error_code ec;
    const fs::path direct = start / "project.zenigh";
    if (fs::exists(direct, ec)) return start;
    const fs::path parent = start.parent_path();
    if (!parent.empty() && fs::exists(parent / "project.zenigh", ec)) return parent;
    return {};
}

} // namespace

bool PlayerCore::LoadProject(const std::string& directory, const Options& options) {
    m_options = options;
    const fs::path dir = FindProjectFile(fs::absolute(directory));
    if (dir.empty()) {
        m_error = "project.zenigh introuvable dans " + directory;
        Logger::Error(m_error);
        return false;
    }
    // Project::Open valide le format : un projet corrompu ne doit pas être
    // joué à moitié.
    if (!m_project.Open(dir)) {
        m_error = "projet illisible : " + dir.string();
        Logger::Error(m_error);
        return false;
    }
    m_title = m_project.Settings().name;
    if (!LoadScene(m_project.MainScenePath().string(), options)) return false;
    return true;
}

bool PlayerCore::LoadScene(const std::string& path, const Options& options) {
    m_options = options;
    if (!m_runtime.LoadScene(path)) {
        m_error = "scène illisible : " + path;
        Logger::Error(m_error);
        return false;
    }
    m_runtime.SetScenePath(path);
    // Les scripts sont écrits en chemins relatifs au projet.
    const std::string root = m_project.IsOpen() ? m_project.Directory().string() : std::string();
    m_runtime.LoadSceneScripts(root);
    m_runtime.SetPlaying(true);
    if (options.playerCamera) m_runtime.EnablePlayerCamera(true);
    m_framebuffer.Resize(std::max(1, options.width), std::max(1, options.height));
    m_loaded = true;
    Logger::Info("Jeu chargé : " + m_title);
    return true;
}

void PlayerCore::Frame(double realDt) {
    if (!m_loaded) return;
    m_runtime.BeginFrameInput();
    // Pas fixe : la physique ne dépend pas du temps réel de la frame.
    const int steps = m_runtime.FixedStep(realDt, m_options.fixedDt);
    (void)steps;
    m_runtime.EndFrameInput();
    if (!m_options.headless) {
        m_runtime.Render(m_framebuffer, m_framebuffer.width, m_framebuffer.height);
    }
}

void PlayerCore::RunFrames(int count, double dt) {
    for (int i = 0; i < count && !m_quit; ++i) Frame(dt);
}

} // namespace zenigh::player
