// Éditeur de scène ZENIGH servi dans le navigateur.
//
//   zenigh_editor [--port N] [--webroot DIR] [--width N] [--height N]
//                 [--projects-dir DIR]
//
// Le moteur détient la scène ; l'interface HTML dialogue avec l'API JSON servie
// sur le même port. Aucune dépendance externe (pas de Qt, pas de GPU).
#include <atomic>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <string>
#include <thread>
#ifdef _WIN32
#include <windows.h>
#endif

#include "core/Logger.h"
#include "EditorServer.h"

namespace {

// Un handler de signal ne peut pas appeler Stop() : il touche des sockets et
// des verrous, ce qui n'est pas permis dans un contexte de signal. Il lève
// seulement un drapeau, la boucle principale s'arrête proprement elle-même.
std::atomic<bool> g_stop{false};
std::mutex g_logMutex;

// Emplacement du journal. L'exe tourne sans console (le Hub le lance avec
// CREATE_NO_WINDOW) : sans fichier, un plantage ne laisserait aucune trace.
std::string LogPath() {
#ifdef _WIN32
    char tmp[MAX_PATH] = {};
    if (GetTempPathA(MAX_PATH, tmp) == 0) return "zenigh_editor.log";
    return std::string(tmp) + "zenigh_editor.log";
#else
    return "/tmp/zenigh_editor.log";
#endif
}

// Écrit à la fois sur stderr et dans le fichier.
void FileLog(zenigh::LogLevel level, std::string_view message) {
    std::lock_guard<std::mutex> lock(g_logMutex);
    std::ofstream file(LogPath(), std::ios::app);
    file << '[' << zenigh::ToString(level) << "] " << message << '\n';
    std::fprintf(stderr, "[%s] %.*s\n", zenigh::ToString(level),
                 static_cast<int>(message.size()), message.data());
}

#ifdef _WIN32
// Un plantage devient une ligne lisible dans le journal au lieu d'une
// disparition silencieuse que l'interface signale par « connexion échouée ».
LONG WINAPI OnCrash(EXCEPTION_POINTERS* info) {
    std::lock_guard<std::mutex> lock(g_logMutex);
    std::ofstream file(LogPath(), std::ios::app);
    const DWORD code = info && info->ExceptionRecord ? info->ExceptionRecord->ExceptionCode : 0;
    file << "[CRASH] code=0x" << std::hex << code << std::dec
         << " adresse=" << (info && info->ExceptionRecord
                                ? info->ExceptionRecord->ExceptionAddress
                                : nullptr)
         << '\n';
    if (info && info->ExceptionRecord && info->ExceptionRecord->ExceptionCode == 0xC0000005) {
        file << "[CRASH] violation d'accès (lecture/écriture invalide)\n";
    }
    return EXCEPTION_EXECUTE_HANDLER;
}
#endif

// L'interface (HTML/CSS/JS) est livrée à côté de l'exécutable, dans « web ».
// Au build, ZENIGH_EDITOR_WEBROOT pointe vers l'arborescence des sources : on
// préfère donc toujours un dossier web valide proche du binaire, sans quoi un
// paquet installé chercherait les fichiers sur la machine de compilation.
std::string ResolveWebRoot(const std::filesystem::path& exeDir, const std::string& requested) {
    namespace fs = std::filesystem;
    auto valid = [](const fs::path& dir) {
        std::error_code ec;
        return !dir.empty() && fs::exists(dir / "index.html", ec);
    };
    if (valid(requested)) return requested;
    const fs::path candidates[] = {
        exeDir / "web",
        exeDir / ".." / "tools" / "EditorWeb" / "web",
        exeDir / ".." / "share" / "zenigh" / "web",
        fs::path(ZENIGH_EDITOR_WEBROOT),
    };
    for (const fs::path& candidate : candidates) {
        if (valid(candidate)) return candidate.string();
    }
    return requested;
}

void OnSignal(int) {
    g_stop = true;
}

} // namespace

int main(int argc, char** argv) {
    zenigh::editorweb::EditorServer::Options options;
    options.webRoot = ZENIGH_EDITOR_WEBROOT;   // repli : build depuis les sources
    std::string webRootArg;
    options.port = 8080;
    // Fichier où écrire l'URL réelle : le Hub natif le lit pour ouvrir le
    // navigateur sur le bon port (qui peut être choisi par l'OS avec --port 0).
    std::string urlFile;

    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--port" && i + 1 < argc) {
            options.port = static_cast<std::uint16_t>(std::atoi(argv[++i]));
        } else if (arg == "--webroot" && i + 1 < argc) {
            webRootArg = argv[++i];
        } else if (arg == "--width" && i + 1 < argc) {
            options.viewportWidth = static_cast<std::uint16_t>(std::atoi(argv[++i]));
        } else if (arg == "--bind" && i + 1 < argc) {
            options.bindAddress = argv[++i];
        } else if (arg == "--projects-dir" && i + 1 < argc) {
            options.projectsDir = argv[++i];
        } else if (arg == "--open-project" && i + 1 < argc) {
            options.openProject = argv[++i];
        } else if (arg == "--url-file" && i + 1 < argc) {
            urlFile = argv[++i];
        } else if (arg == "--height" && i + 1 < argc) {
            options.viewportHeight = static_cast<std::uint16_t>(std::atoi(argv[++i]));
        } else if (arg == "--help" || arg == "-h") {
            std::printf(
                "ZENIGH éditeur web\n"
                "  --port N        port d'écoute (défaut 8080, 0 = libre)\n"
                "  --bind ADRESSE  interface d'écoute (défaut 0.0.0.0, 127.0.0.1 = local seul)\n"
                "  --webroot DIR   répertoire de l'interface\n"
                "  --width N       largeur du viewport (défaut 640)\n"
                "  --height N      hauteur du viewport (défaut 400)\n"
                "  --projects-dir DIR  dossier des projets (défaut ~/Documents/ZENIGH Projects)\n"
                "  --open-project DIR  ouvre ce projet au démarrage\n"
                "  --url-file PATH     écrit l'URL de l'éditeur dans ce fichier\n");
            return 0;
        }
    }

    // Dossier de l'exécutable : sert à localiser « web » et les projets.
    std::error_code ec;
    std::filesystem::path exeDir = std::filesystem::absolute(argv[0], ec).parent_path();
    options.webRoot = ResolveWebRoot(exeDir, webRootArg);
    options.exeDir = exeDir.string();   // sert à trouver zenigh_player pour l'export

    zenigh::Logger::SetSink(FileLog);
#ifdef _WIN32
    SetUnhandledExceptionFilter(OnCrash);
#endif
    zenigh::Logger::Info("ZENIGH éditeur : démarrage, interface = " + options.webRoot
                         + ", journal = " + LogPath());

    zenigh::editorweb::EditorServer server;
    std::signal(SIGINT, OnSignal);
    std::signal(SIGTERM, OnSignal);

    if (!server.Start(options)) {
        std::fprintf(stderr, "Échec du démarrage de l'éditeur\n");
        return 1;
    }

    // Le Hub lit ce fichier pour connaître le port réellement ouvert.
    if (!urlFile.empty()) {
        std::ofstream file(urlFile, std::ios::trunc);
        file << "http://localhost:" << server.Port() << "/";
    }
    std::printf("ZENIGH_EDITOR_PORT=%u\n", server.Port());
    std::fflush(stdout);

    // La simulation avance à 60 Hz côté serveur ; le rendu n'est calculé qu'à
    // la demande de l'interface (le viewport).
    while (server.IsRunning() && !g_stop.load()) {
        // Advance() verrouille : le thread HTTP ne doit jamais voir la scène
        // se modifier pendant qu'il la lit ou la remplace.
        server.Advance(1.0 / 60.0);
        std::this_thread::sleep_for(std::chrono::milliseconds(4));
    }
    return 0;
}
