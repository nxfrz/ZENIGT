// Éditeur de scène ZENIGH servi dans le navigateur.
//
//   zenigh_editor [--port N] [--webroot DIR] [--width N] [--height N]
//                 [--projects-dir DIR]
//
// Le moteur détient la scène ; l'interface HTML dialogue avec l'API JSON servie
// sur le même port. Aucune dépendance externe (pas de Qt, pas de GPU).
#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <thread>

#include "core/Logger.h"
#include "EditorServer.h"

namespace {

zenigh::editorweb::EditorServer* g_server = nullptr;

void OnSignal(int) {
    if (g_server) g_server->Stop();
}

} // namespace

int main(int argc, char** argv) {
    zenigh::editorweb::EditorServer::Options options;
    options.webRoot = ZENIGH_EDITOR_WEBROOT;
    options.port = 8080;

    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--port" && i + 1 < argc) {
            options.port = static_cast<std::uint16_t>(std::atoi(argv[++i]));
        } else if (arg == "--webroot" && i + 1 < argc) {
            options.webRoot = argv[++i];
        } else if (arg == "--width" && i + 1 < argc) {
            options.viewportWidth = static_cast<std::uint16_t>(std::atoi(argv[++i]));
        } else if (arg == "--projects-dir" && i + 1 < argc) {
            options.projectsDir = argv[++i];
        } else if (arg == "--height" && i + 1 < argc) {
            options.viewportHeight = static_cast<std::uint16_t>(std::atoi(argv[++i]));
        } else if (arg == "--help" || arg == "-h") {
            std::printf(
                "ZENIGH éditeur web\n"
                "  --port N        port d'écoute (défaut 8080, 0 = libre)\n"
                "  --webroot DIR   répertoire de l'interface\n"
                "  --width N       largeur du viewport (défaut 640)\n"
                "  --height N      hauteur du viewport (défaut 400)\n"
                "  --projects-dir DIR  dossier des projets (défaut ~/Documents/ZENIGH Projects)\n");
            return 0;
        }
    }

    zenigh::editorweb::EditorServer server;
    g_server = &server;
    std::signal(SIGINT, OnSignal);
    std::signal(SIGTERM, OnSignal);

    if (!server.Start(options)) {
        std::fprintf(stderr, "Échec du démarrage de l'éditeur\n");
        return 1;
    }
    std::printf("ZENIGH_EDITOR_PORT=%u\n", server.Port());
    std::fflush(stdout);

    // La simulation avance à 60 Hz côté serveur ; le rendu n'est calculé qu'à
    // la demande de l'interface (le viewport).
    while (server.IsRunning()) {
        server.Runtime().FixedStep(1.0 / 60.0);
        std::this_thread::sleep_for(std::chrono::milliseconds(4));
    }
    return 0;
}
