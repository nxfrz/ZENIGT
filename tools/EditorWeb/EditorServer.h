#pragma once
#include <cstdint>
#include <deque>
#include <memory>
#include <mutex>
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
        std::string exeDir;                  // dossier de l'éditeur (trouver le lecteur)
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

    // Avance la simulation d'un pas, sous verrou : c'est la seule façon
    // autorisée de faire tourner le moteur quand le serveur HTTP est actif
    // (les handlers touchent la même scène depuis un autre thread).
    void Advance(double dt);

    // Initialise une scène de démonstration sans ouvrir de socket (tests, CI).
    void InitForTests();

    // Ouvre un projet (project.zenigh) et charge sa scène principale.
    // Utilisé au démarrage (--open-project) et par la route /api/project/open.
    bool OpenProject(const std::string& directory);

    // Nombre de requêtes reçues depuis le démarrage.
    std::uint64_t RequestCount() const;

    // Historique d'édition. Chaque opération enregistre un instantané de la
    // scène avant de la modifier : annuler revient à recharger l'instantané
    // précédent. Simple et fiable, y compris pour les opérations qui touchent
    // plusieurs composants à la fois.
    void PushUndo();
    bool Undo();
    bool Redo();
    std::size_t UndoDepth() const { return m_undo.size(); }
    std::size_t RedoDepth() const { return m_redo.size(); }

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

    // Le serveur HTTP traite les requêtes dans son propre thread alors que la
    // boucle principale fait avancer la simulation : sans ce verrou, créer ou
    // ouvrir un projet remplaçait la scène pendant un pas de simulation
    // (corruption mémoire, plantage du processus, page « connexion échouée »).
    // Récursif : Start() ouvre un projet en tenant déjà le verrou.
    mutable std::recursive_mutex m_runtimeLock;
    std::string SnapshotDir();
    void TrimHistory(std::deque<std::string>& stack);
    std::deque<std::string> m_undo;
    std::deque<std::string> m_redo;
    std::string m_snapshotDir;
    std::uint64_t m_snapshotSeq = 0;

    std::unique_ptr<GameRuntime> m_runtime;
    std::unique_ptr<HttpServer> m_http;
    std::unique_ptr<Project> m_project;
    Options m_options;
    std::uint64_t m_lastFrameMs = 0;
};

} // namespace zenigh::editorweb
