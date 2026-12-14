#pragma once
#include <atomic>
#include <cstdint>
#include <functional>
#include <string>
#include <thread>
#include <vector>

namespace zenigh {

// Serveur HTTP minimaliste pour l'éditeur. Pas de dépendance externe : sockets
// BSD/POSIX sous Linux, Winsock sous Windows. Il sert des fichiers statiques et
// une petite API JSON que l'éditeur web (tools/EditorWeb) consomme.
//
// Choix : un serveur synchrone multi-thread simple (un thread par connexion,
// limité). Pour un éditeur local c'est amplement suffisant et sans surprise.
class HttpServer {
public:
    // Route : chemin exact + méthode ("GET"/"POST") -> réponse.
    struct Response {
        int status = 200;
        std::string contentType = "application/json";
        std::string body;
    };
    using Handler = std::function<Response(const std::string& method, const std::string& body)>;

    HttpServer() = default;
    ~HttpServer();
    HttpServer(const HttpServer&) = delete;
    HttpServer& operator=(const HttpServer&) = delete;

    // Enregistre une route JSON (ex. "/api/scene").
    void Route(const std::string& path, Handler handler);
    // Sert les fichiers d'un répertoire sous l'URL `/` (index.html par défaut).
    void SetStaticDirectory(const std::string& dir) { m_staticDir = dir; }

    // Démarre l'écoute sur `port` (0 = port libre choisi par l'OS).
    // Retourne le port effectif, ou 0 en cas d'échec.
    std::uint16_t Start(const std::string& bindAddress = "0.0.0.0", std::uint16_t port = 0);
    void Stop();
    bool IsRunning() const noexcept { return m_running; }
    std::uint16_t Port() const noexcept { return m_port; }

    // Traite UNE requête déjà lue (utile aux tests sans réseau).
    Response Dispatch(const std::string& method, const std::string& path, const std::string& body);

    // Statistiques
    std::uint64_t RequestCount() const noexcept { return m_requests; }

private:
    void AcceptLoop();
    void HandleConnection(std::intptr_t fd);
    std::string ResolveStatic(const std::string& urlPath) const;

    struct RouteEntry {
        std::string path;
        Handler handler;
    };
    std::vector<RouteEntry> m_routes;
    std::string m_staticDir;
    std::atomic<bool> m_running{false};
    std::uint16_t m_port = 0;
    // Descripteur natif : int sous POSIX, SOCKET (pointeur-sized) sous Winsock.
    std::atomic<std::intptr_t> m_listenFd{-1};
    std::thread m_thread;
    std::atomic<std::uint64_t> m_requests{0};
};

// Échappement JSON minimal, utilisé par l'API de l'éditeur.
std::string JsonEscape(const std::string& value);
// Extraction d'un champ string/nombre d'un corps JSON de forme fixe.
std::string JsonStringField(const std::string& body, const std::string& key);
std::string JsonNumberField(const std::string& body, const std::string& key,
                            const std::string& fallback);

} // namespace zenigh
