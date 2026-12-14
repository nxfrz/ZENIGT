#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "networking/HttpServer.h"
#include "project/Project.h"
#include "runtime/GameRuntime.h"

namespace zenigh::editorweb {

// Éditeur de scène piloté par le navigateur.
//
// Le moteur (C++) détient la scène, la physique et les scripts ; l'interface
// (HTML/JS) envoie des commandes JSON et reçoit l'état sous forme de JSON. Le
// viewport est un rendu logiciel renvoyé en PNG (data-URL) : aucun GPU, aucun
// serveur tiers, et cela fonctionne tel quel dans l'aperçu Arena.
class EditorServer {
public:
    struct Options {
        std::uint16_t port = 0;              // 0 = port libre
        std::string bindAddress = "0.0.0.0";
        std::string webRoot;                 // répertoire de l'interface
        std::string projectsDir;             // racine des projets (liste du Hub)
        std::string openProject;             // projet à ouvrir au démarrage
        std::uint16_t viewportWidth = 640;
        std::uint16_t viewportHeight = 400;
    };

    EditorServer();
    ~EditorServer();

    bool Start(const Options& options);
    void Stop();
    bool IsRunning() const noexcept;
    std::uint16_t Port() const noexcept;

    // Exécute une commande de l'API (utilisable sans réseau, pour les tests).
    HttpServer::Response HandleApi(const std::string& method, const std::string& path,
                                   const std::string& body);

    GameRuntime& Runtime();
    const GameRuntime& Runtime() const;

    // Initialise une scène de démonstration sans ouvrir de socket (tests, CI).
    void InitForTests();

    // Ouvre un projet (project.zenigh) et charge sa scène principale.
    // Utilisé au démarrage (--open-project) et par la route /api/project/open.
    bool OpenProject(const std::string& directory);

    // Nombre de requêtes reçues depuis le démarrage.
    std::uint64_t RequestCount() const;

private:
    void RegisterRoutes();
    // Construit le JSON complet de l'état de l'éditeur.
    std::string SceneJson() const;
    std::string RenderPngBase64();
    // État du projet ouvert (nom, dossier, scène principale) en JSON.
    std::string ProjectJson() const;
    // Liste des projets présents sous la racine des projets, en JSON.
    std::string ProjectsJson() const;
    // Après création/ouverture : charge la scène principale dans le runtime.
    bool LoadProjectScene();

    std::unique_ptr<GameRuntime> m_runtime;
    std::unique_ptr<HttpServer> m_http;
    std::unique_ptr<Project> m_project;
    Options m_options;
    std::uint64_t m_lastFrameMs = 0;
};

} // namespace zenigh::editorweb
