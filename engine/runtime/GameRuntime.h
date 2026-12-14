#pragma once
#include <cstdint>
#include <string>
#include "animation/AnimatorComponent.h"
#include "physics/PhysicsWorld.h"
#include "renderer/SceneRenderer.h"
#include "input/InputManager.h"
#include "input/PlayerCamera.h"
#include "scene/Scene.h"
#include "scripting/ScriptEngine.h"

namespace zenigh {

// Exécuteur headless d'une scène : physique + rendu, sans fenêtre.
// C'est ce que l'éditeur (Play/Pause/Stop) et la CI utilisent pour prouver
// qu'une scène tourne réellement ; la même boucle pilote la fenêtre native
// du runner (tools/Runner) et, plus tard, le backend Vulkan.
struct RuntimeStats {
    std::uint64_t frames = 0;
    double simulatedSeconds = 0.0;
    RenderStats render{};
    std::uint32_t collisionPairs = 0;
    std::uint32_t activeScripts = 0;
    std::uint32_t scriptErrors = 0;
};

class GameRuntime {
public:
    // Charge la scène depuis un fichier. Retourne false si le fichier est invalide.
    bool LoadScene(const std::string& path);
    Scene& GetScene() noexcept { return m_scene; }
    const Scene& GetScene() const noexcept { return m_scene; }
    PhysicsWorld& GetPhysics() noexcept { return m_physics; }
    SceneRenderer& GetRenderer() noexcept { return m_renderer; }
    ScriptEngine& GetScripts() noexcept { return m_scripts; }

    // Avance la simulation d'un pas (physique + animation + systèmes).
    void Step(double dt);
    // Rend dans un framebuffer (redimensionné si nécessaire).
    void Render(Framebuffer& target, int width, int height);
    // Une frame complète : Step puis Render.
    void Update(Framebuffer& target, double dt, int width, int height);

    const RuntimeStats& Stats() const noexcept { return m_stats; }
    InputManager& GetInput() noexcept { return m_input; }
    PlayerCamera& GetPlayerCamera() noexcept { return m_camera; }
    bool IsPlaying() const noexcept { return m_playing; }
    void SetPlaying(bool playing) noexcept { m_playing = playing; }
    void SetPaused(bool paused) noexcept { m_paused = paused; }
    bool IsPaused() const noexcept { return m_paused; }
    // Recharge la scène depuis sa sauvegarde (Stop dans l'éditeur).
    bool Reset();
    void SetScenePath(const std::string& path) { m_scenePath = path; }
    const std::string& ScenePath() const noexcept { return m_scenePath; }

    // Crée une scène de démonstration (sol, pyramide de caisses, sphère,
    // lumières directionnelle et ponctuelle, caméra, scripts animés).
    void CreateDemoScene();
    // Charge tous les scripts déclarés dans la scène (chemins relatifs au projet)
    // et démarre leurs fonctions start().
    std::size_t LoadSceneScripts(const std::string& projectRoot = "");

    // --- mode jouable --------------------------------------------------------
    // Active la caméra libre pilotée au clavier (WASD + souris). Sans appel, la
    // caméra de la scène est utilisée telle quelle.
    void EnablePlayerCamera(bool enabled) noexcept { m_playerCameraActive = enabled; }
    bool IsPlayerCameraEnabled() const noexcept { return m_playerCameraActive; }
    // Transmet au moteur de script l'état clavier (isKeyDown côté scripts).
    void BindScriptInput();
    // Traite une frame de jeu : entrées -> caméra -> scripts -> physique -> rendu.
    void BeginFrameInput() { m_input.BeginFrame(); }
    void EndFrameInput();
    // Pas de simulation à durée fixe (1/60 s) : stabilise la physique quel que
    // soit le temps réel de la frame. Retourne le nombre de pas exécutés.
    int FixedStep(double realDt, double fixedDt = 1.0 / 60.0);

private:
    Scene m_scene{"Démo"};
    PhysicsWorld m_physics;
    SceneRenderer m_renderer;
    ScriptEngine m_scripts;
    RuntimeStats m_stats;
    std::string m_scenePath;
    bool m_playing = true;
    bool m_paused = false;
    bool m_scriptsStarted = false;
    bool m_playerCameraActive = false;
    InputManager m_input;
    PlayerCamera m_camera;
    double m_accumulator = 0.0;
    EntityId m_playerCameraEntity{};
};

} // namespace zenigh
