#pragma once
#include <string>

#include "project/Project.h"
#include "renderer/SoftwareRasterizer.h"
#include "runtime/GameRuntime.h"

namespace zenigh::player {

// Cœur du lecteur de jeu, indépendant de la plateforme.
//
// La fenêtre (Win32 ici) ne fait que trois choses : afficher l'image, traduire
// les touches, appeler Frame(). Tout ce qui décide du comportement du jeu vit
// ici, ce qui permet de tester une partie réelle sans ouvrir de fenêtre — sur
// un serveur d'intégration, il n'y a pas d'écran.
class PlayerCore {
public:
    struct Options {
        int width = 1280;
        int height = 720;
        double fixedDt = 1.0 / 60.0;
        bool playerCamera = true;      // caméra libre au clavier
        bool headless = false;         // pas de rendu si false côté fenêtre
    };

    // Surcharges sans options : GCC refuse « = {} » pour un type imbriqué qui a
    // des valeurs par défaut sur ses membres.
    bool LoadProject(const std::string& directory) { return LoadProject(directory, Options{}); }
    bool LoadProject(const std::string& directory, const Options& options);
    bool LoadScene(const std::string& path) { return LoadScene(path, Options{}); }
    bool LoadScene(const std::string& path, const Options& options);

    bool IsLoaded() const noexcept { return m_loaded; }
    const std::string& Title() const noexcept { return m_title; }
    const std::string& Error() const noexcept { return m_error; }

    // Une frame : entrées -> simulation à pas fixe -> rendu.
    void Frame(double realDt);
    // Simule plusieurs frames à cadence fixe (tests, mode sans écran).
    void RunFrames(int count, double dt = 1.0 / 60.0);

    Framebuffer& FramebufferRef() noexcept { return m_framebuffer; }
    GameRuntime& Runtime() noexcept { return m_runtime; }
    InputManager& Input() noexcept { return m_runtime.GetInput(); }
    const RuntimeStats& Stats() const noexcept { return m_runtime.Stats(); }

    void RequestQuit() noexcept { m_quit = true; }
    bool QuitRequested() const noexcept { return m_quit; }

private:
    GameRuntime m_runtime;
    Framebuffer m_framebuffer;
    Project m_project;
    std::string m_title = "ZENIGH";
    std::string m_error;
    Options m_options;
    bool m_loaded = false;
    bool m_quit = false;
};

} // namespace zenigh::player
