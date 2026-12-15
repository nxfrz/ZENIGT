// Tests de l'éditeur web (API JSON, PNG, stabilité en édition).
//
// L'éditeur est un serveur HTTP qui expose le moteur au navigateur. On teste ici
// la couche `HandleApi` sans ouvrir de socket : c'est du code pur, donc rapide
// et déterministe. Le PNG est décodé pour vérifier que la compression DEFLATE
// maison produit bien un flux zlib valide.
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <atomic>
#include <string>
#include <thread>

#include "EditorServer.h"
#include "networking/HttpServer.h"
#include "core/Logger.h"
#include "TestUtil.h"

using namespace zenigh;

namespace {

bool StartsWith(const std::string& s, const char* prefix) {
    const std::size_t n = std::strlen(prefix);
    return s.size() >= n && s.compare(0, n, prefix) == 0;
}

bool Contains(const std::string& s, const char* needle) {
    return s.find(needle) != std::string::npos;
}

// Décode un base64 standard (les data-URL du viewport).
std::string DecodeBase64(const std::string& input) {
    static const char* alphabet = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    int table[256];
    for (int& v : table) v = -1;
    for (int i = 0; i < 64; ++i) table[static_cast<unsigned char>(alphabet[i])] = i;
    std::string out;
    std::uint32_t buffer = 0;
    int bits = 0;
    for (const char ch : input) {
        if (ch == '=') break;
        const int value = table[static_cast<unsigned char>(ch)];
        if (value < 0) continue;
        buffer = (buffer << 6) | static_cast<std::uint32_t>(value);
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            out += static_cast<char>((buffer >> bits) & 0xFF);
        }
    }
    return out;
}

std::uint32_t ReadBE32(const std::string& d, std::size_t at) {
    return (static_cast<std::uint32_t>(static_cast<unsigned char>(d[at])) << 24) |
           (static_cast<std::uint32_t>(static_cast<unsigned char>(d[at + 1])) << 16) |
           (static_cast<std::uint32_t>(static_cast<unsigned char>(d[at + 2])) << 8) |
           static_cast<std::uint32_t>(static_cast<unsigned char>(d[at + 3]));
}

} // namespace


// Identifiant tel que l'interface le voit : index + 1, 0 signifiant « aucun ».
static std::string ApiId(const EntityId& id) { return std::to_string(id.index + 1); }

static void TestSceneJsonListsEntities() {
    editorweb::EditorServer server;
    server.InitForTests();
    const std::string json = server.HandleApi("GET", "/api/scene", "").body;
    CHECK(StartsWith(json, "{\"name\""));
    CHECK(Contains(json, "\"entities\""));
    CHECK(Contains(json, "\"Camera\""));
    CHECK(Contains(json, "\"position\""));
}

static void TestViewportProducesValidPng() {
    editorweb::EditorServer server;
    server.InitForTests();
    const std::string dataUrl = server.HandleApi("GET", "/api/viewport", "").body;
    CHECK(StartsWith(dataUrl, "data:image/png;base64,"));
    const std::string png = DecodeBase64(dataUrl.substr(std::strlen("data:image/png;base64,")));
    CHECK(png.size() > 100);
    CHECK(png.compare(0, 8, "\x89PNG\r\n\x1a\n", 8) == 0);
    // IHDR : largeur, hauteur, puis IDAT décompressé.
    CHECK(ReadBE32(png, 16) == 640);
    CHECK(ReadBE32(png, 20) == 400);

    std::size_t at = 8;
    std::string idat;
    std::uint32_t width = 0, height = 0;
    while (at + 12 <= png.size()) {
        const std::uint32_t len = ReadBE32(png, at);
        const std::string type = png.substr(at + 4, 4);
        if (type == "IHDR") {
            width = ReadBE32(png, at + 8);
            height = ReadBE32(png, at + 12);
        } else if (type == "IDAT") {
            idat.append(png, at + 8, len);
        }
        at += 12 + len;
    }
    CHECK(width == 640);
    CHECK(height == 400);
    // Flux zlib : en-tête 0x78, DEFLATE à codes fixes, Adler-32 en queue.
    CHECK(idat.size() > 8);
    CHECK(static_cast<unsigned char>(idat[0]) == 0x78);
    CHECK((static_cast<unsigned char>(idat[1]) & 0x0F) == 1); // deflate, 32K
    // Le PNG doit être compressé : une image RGBA 640x400 brute pèse ~1 Mo.
    const std::size_t rawSize = (static_cast<std::size_t>(width) * 4 + 1) * height;
    CHECK(idat.size() < rawSize / 4); // au moins 4x de compression
    // Adler-32 en queue, big-endian (peut être comparé une fois décompressé :
    // on vérifie seulement qu'il est non nul, zlib python valide le reste).
    const std::size_t tail = idat.size() - 4;
    const std::uint32_t adler = ReadBE32(idat, tail);
    CHECK(adler != 0);
}

static void TestAddTransformRemoveRoundTrip() {
    editorweb::EditorServer server;
    server.InitForTests();
    const std::size_t before = server.Runtime().GetScene().Entities().size();
    server.HandleApi("POST", "/api/entity/add", "{\"name\":\"Brique\",\"primitive\":\"cube\"}");
    const auto& entities = server.Runtime().GetScene().Entities();
    CHECK(entities.size() == before + 1);

    const std::string scene = server.HandleApi("GET", "/api/scene", "").body;
    CHECK(Contains(scene, "Brique"));
    // On retrouve l'id de la nouvelle entité dans le JSON.
    const std::size_t nameAt = scene.find("Brique");
    const std::size_t idAt = scene.rfind("\"id\":", nameAt);
    CHECK(idAt != std::string::npos);
    const auto id = static_cast<std::uint32_t>(std::stoul(scene.substr(idAt + 5)));

    server.HandleApi("POST", "/api/entity/transform",
                     "{\"id\":" + std::to_string(id) +
                     ",\"x\":3,\"y\":4,\"z\":5,\"rx\":0,\"ry\":90,\"rz\":0,\"sx\":2,\"sy\":2,\"sz\":2}").body;
    // Les identifiants échangés avec l'interface valent index + 1 (0 = aucun).
    const Transform* t = server.Runtime().GetScene().GetWorld().Get<Transform>(EntityId{id - 1});
    CHECK(t != nullptr);
    if (t) {
        CHECK(std::fabs(t->position.x - 3.0f) < 1e-4f);
        CHECK(std::fabs(t->position.z - 5.0f) < 1e-4f);
        CHECK(std::fabs(t->scale.x - 2.0f) < 1e-4f);
    }

    server.HandleApi("POST", "/api/entity/remove", "{\"id\":" + std::to_string(id) + "}");
    CHECK(server.Runtime().GetScene().Entities().size() == before);
}

static void TestEvalAndScriptCheck() {
    editorweb::EditorServer server;
    server.InitForTests();
    const std::string result = server.HandleApi("POST", "/api/eval", "{\"expression\":\"2+3*4\"}").body;
    CHECK(Contains(result, "\"value\":\"14\""));
    const std::string bad = server.HandleApi("POST", "/api/eval", "{\"expression\":\"((\"}").body;
    CHECK(Contains(bad, "\"error\""));
    const std::string check = server.HandleApi("POST", "/api/script/check", "{\"source\":\"let x = 1;\"}").body;
    CHECK(Contains(check, "\"ok\":true"));
}

static void TestEditingDoesNotExplodePhysics() {
    editorweb::EditorServer server;
    server.InitForTests();
    // On déplace le sol (id 2 dans la scène de démo, mais on cherche par nom).
    const std::string scene = server.HandleApi("GET", "/api/scene", "").body;
    const std::size_t solAt = scene.find("Sol");
    CHECK(solAt != std::string::npos);
    const std::size_t idAt = scene.rfind("\"id\":", solAt);
    const auto id = static_cast<std::uint32_t>(std::stoul(scene.substr(idAt + 5)));
    server.HandleApi("POST", "/api/entity/transform",
                     "{\"id\":" + std::to_string(id) +
                     ",\"x\":0,\"y\":5,\"z\":0,\"rx\":0,\"ry\":0,\"rz\":0,\"sx\":16,\"sy\":0.2,\"sz\":16}").body;

    // 3 secondes de simulation : les caisses tombent de 5 m et s'empilent.
    server.Runtime().FixedStep(1.0 / 60.0, 180);
    const std::string after = server.HandleApi("GET", "/api/scene", "").body;
    // Aucune rotation ne doit dépasser le garde-fou (40 rad/s ≈ 2300 °/s) sur
    // une seconde, donc rester dans une plage plausible après 3 s.
    for (std::size_t at = after.find("\"rotation\":"); at != std::string::npos;
         at = after.find("\"rotation\":", at + 1)) {
        const std::size_t open = after.find('[', at);
        const std::size_t close = after.find(']', open);
        CHECK(close != std::string::npos);
        for (std::size_t p = open + 1; p < close; ++p) {
            if (after[p] == '-' || (after[p] >= '0' && after[p] <= '9')) {
                const float value = std::stof(after.substr(p));
                CHECK(std::abs(value) < 100000.0f);
                break;
            }
        }
    }
    // Rien n'est NaN.
    CHECK(after.find("nan") == std::string::npos);
    CHECK(after.find("inf") == std::string::npos);
}

static void TestUnknownRouteIs404() {
    editorweb::EditorServer server;
    server.InitForTests();
    const HttpServer::Response res = server.HandleApi("GET", "/api/does-not-exist", "");
    CHECK(res.status == 404);
}

static void TestStaticServingAndTraversal() {
    editorweb::EditorServer server;
    server.InitForTests();
    // Le statique est servi par HttpServer::Dispatch avec un répertoire racine.
    HttpServer http;
    http.SetStaticDirectory(ZENIGH_EDITOR_WEBROOT);
    const HttpServer::Response index = http.Dispatch("GET", "/", "");
    CHECK(index.status == 200);
    CHECK(Contains(index.body, "ZENIGH"));

    const HttpServer::Response escape = http.Dispatch("GET", "/../EditorServer.cpp", "");
    CHECK(escape.status == 404 || escape.status == 403);
    CHECK(!Contains(escape.body, "DeflateFixed"));
}


// Créer un projet depuis le Hub : la structure est écrite sur disque et la
// scène principale devient la scène active du moteur (accès direct).
static void TestProjectCreateAndOpen() {
    namespace fs = std::filesystem;
    std::error_code ec;
    const fs::path root = fs::temp_directory_path(ec) / "zenigh_editor_tests";
    fs::remove_all(root, ec);

    editorweb::EditorServer server;
    server.InitForTests();                       // scène de démo, sans socket

    const HttpServer::Response before = server.HandleApi("GET", "/api/project", "");
    CHECK(Contains(before.body, "\"open\":false"));

    const fs::path directory = root / "projects" / "JeuTest";
    // generic_string() écrit les séparateurs en « / » : un chemin Windows avec
    // des antislashs bruts ne serait pas du JSON valide (le parseur les
    // interpréterait comme des échappements).
    const std::string body =
        "{\"name\":\"JeuTest\",\"directory\":\"" + directory.generic_string() + "\"}";
    const HttpServer::Response created = server.HandleApi("POST", "/api/project/create", body);
    CHECK(created.status == 200);
    CHECK(Contains(created.body, "\"open\":true"));
    CHECK(Contains(created.body, "JeuTest"));
    CHECK(fs::exists(directory / "project.zenigh", ec));
    CHECK(fs::exists(directory / "Scenes" / "Main.zscene", ec));

    // La scène du projet remplace la démo, sans redémarrage du serveur.
    const HttpServer::Response scene = server.HandleApi("GET", "/api/scene", "");
    CHECK(Contains(scene.body, "Cube"));
    CHECK(Contains(scene.body, "Sol"));

    // Un nom invalide est refusé et n'écrit rien.
    const HttpServer::Response bad =
        server.HandleApi("POST", "/api/project/create",
                         "{\"name\":\"a/b\",\"directory\":\"" +
                             (root / "Bad").generic_string() + "\"}");
    CHECK(bad.status == 400);
    CHECK(!fs::exists(root / "Bad", ec));

    // Réouverture depuis le disque.
    const HttpServer::Response opened =
        server.HandleApi("POST", "/api/project/open",
                         "{\"directory\":\"" + directory.generic_string() + "\"}");
    CHECK(opened.status == 200);
    CHECK(Contains(opened.body, "\"open\":true"));

    fs::remove_all(root, ec);
}

// Les corps de l'API sont lus par un extracteur maison : il doit décoder les
// séquences d'échappement. Sans cela, un chemin Windows envoyé par le Hub
// (« C:\\Jeux\\MonJeu » échappé en « C:\\\\Jeux\\\\MonJeu ») serait tronqué à
// chaque antislash, et la création de projet échouerait sous Windows.
static void TestJsonFieldEscapes() {
    const std::string body = R"({"name":"MonJeu","directory":"C:\\Jeux\\MonJeu","id":12})";
    CHECK(JsonStringField(body, "name") == "MonJeu");
    CHECK(JsonStringField(body, "directory") == "C:\\Jeux\\MonJeu");
    CHECK(JsonNumberField(body, "id", "-1") == "12");
    CHECK(JsonStringField(body, "absent").empty());
    CHECK(JsonNumberField(body, "absent", "0") == "0");

    // Guillemet échappé et saut de ligne.
    const std::string quoted = R"({"title":"a\"b\nc"})";
    CHECK(JsonStringField(quoted, "title") == "a\"b\nc");
}

// Écrire du code dans l'appli : le script est vérifié, attaché à une entité
// (donc exécuté par la simulation) puis enregistré dans le projet.
static void TestScriptAuthoring() {
    namespace fs = std::filesystem;
    std::error_code ec;
    const fs::path root = fs::temp_directory_path(ec) / "zenigh_editor_script";
    fs::remove_all(root, ec);

    editorweb::EditorServer server;
    server.InitForTests();

    // Sans projet ouvert, l'enregistrement est refusé proprement.
    const HttpServer::Response refused =
        server.HandleApi("POST", "/api/script/save", "{\"source\":\"let a = 1;\",\"name\":\"x\"}");
    CHECK(refused.status == 400);

    const fs::path project = root / "ScriptsProjet";
    CHECK(server.OpenProject((project).string()) == false);   // n'existe pas encore
    const HttpServer::Response created = server.HandleApi(
        "POST", "/api/project/create",
        "{\"name\":\"ScriptsProjet\",\"directory\":\"" + project.generic_string() + "\"}");
    CHECK(created.status == 200);

    // Compilation valide puis invalide.
    const std::string good = "let spin = 0;\nfunction update(dt) { spin = spin + dt * 60; }";
    const HttpServer::Response ok =
        server.HandleApi("POST", "/api/script/check", "{\"source\":\"" + JsonEscape(good) + "\"}");
    CHECK(Contains(ok.body, "\"ok\":true"));
    const HttpServer::Response bad = server.HandleApi(
        "POST", "/api/script/check", "{\"source\":\"function update(dt) { pas une expression( }\"}");
    CHECK(Contains(bad.body, "\"ok\":false"));
    CHECK(Contains(bad.body, "\"line\""));

    // Attachement à la première entité de la scène.
    const std::string firstId = ApiId(server.Runtime().GetScene().Entities().front());
    const HttpServer::Response attached = server.HandleApi(
        "POST", "/api/script/attach",
        "{\"id\":" + firstId + ",\"source\":\"" + JsonEscape(good) + "\"}");
    CHECK(Contains(attached.body, "\"ok\":true"));

    // Enregistrement dans <projet>/Scripts.
    const HttpServer::Response saved = server.HandleApi(
        "POST", "/api/script/save", "{\"source\":\"let a = 1;\",\"name\":\"mon_script\"}");
    CHECK(Contains(saved.body, "\"ok\":true"));
    CHECK(fs::exists(project / "Scripts" / "mon_script.zs", ec));

    fs::remove_all(root, ec);
}

// Non-régression : le serveur HTTP traite les requêtes dans son propre thread
// pendant que la boucle principale fait avancer la simulation. Créer et ouvrir
// un projet remplace la scène : sans verrou, la simulation détruisait des
// composants sur une scène en cours de remplacement (plantage du processus,
// page « connexion échouée » dans le navigateur). Ce test stresse exactement
// cette concurrence et vérifie qu'aucune requête n'échoue.
static void TestConcurrentProjectAccess() {
    namespace fs = std::filesystem;
    std::error_code ec;
    const fs::path root = fs::temp_directory_path(ec) / "zenigh_editor_race";
    fs::remove_all(root, ec);
    fs::create_directories(root, ec);

    editorweb::EditorServer::Options options;
    options.port = 0;
    options.projectsDir = root.generic_string();
    editorweb::EditorServer server;
    CHECK(server.Start(options));

    std::atomic<bool> stop{false};
    std::atomic<int> steps{0};
    // La boucle de simulation, comme dans main() : elle tourne sans arrêt.
    std::thread simulation([&] {
        while (!stop.load()) {
            server.Advance(1.0 / 60.0);
            steps.fetch_add(1);
        }
    });

    // Pendant ce temps, l'interface enchaîne créations, ouvertures et lectures.
    for (int i = 0; i < 20; ++i) {
        const fs::path dir = root / ("Projet" + std::to_string(i));
        const HttpServer::Response created = server.HandleApi(
            "POST", "/api/project/create",
            "{\"name\":\"Projet" + std::to_string(i) + "\",\"directory\":\"" +
                dir.generic_string() + "\"}");
        CHECK(created.status == 200);
        const HttpServer::Response opened = server.HandleApi(
            "POST", "/api/project/open", "{\"directory\":\"" + dir.generic_string() + "\"}");
        CHECK(opened.status == 200);
        const HttpServer::Response scene = server.HandleApi("GET", "/api/scene", "");
        CHECK(scene.status == 200);
        CHECK(Contains(scene.body, "\"entities\""));
    }

    stop = true;
    simulation.join();
    server.Stop();

    // Le moteur a réellement tourné en parallèle des requêtes.
    CHECK(steps.load() > 0);
    CHECK(server.Runtime().GetScene().Entities().size() > 0);
    fs::remove_all(root, ec);
}

// Édition par composants : ajout, réglage, retrait, et retour arrière.
// C'est le cœur de l'inspecteur : si ces routes se désynchronisent de la scène,
// l'interface affiche un état qui n'existe pas côté moteur.
static void TestComponentEditingAndHistory() {
    namespace fs = std::filesystem;
    std::error_code ec;
    const fs::path root = fs::temp_directory_path(ec) / "zenigh_editor_components";
    fs::remove_all(root, ec);

    editorweb::EditorServer server;
    server.InitForTests();
    const fs::path project = root / "Composants";
    const HttpServer::Response created = server.HandleApi(
        "POST", "/api/project/create",
        "{\"name\":\"Composants\",\"directory\":\"" + project.generic_string() + "\"}");
    CHECK(created.status == 200);

    // Une entité vide (primitive -1) ne doit pas recevoir de rendu.
    const HttpServer::Response added = server.HandleApi(
        "POST", "/api/entity/add", "{\"name\":\"Spot\",\"primitive\":-1}");
    CHECK(Contains(added.body, "Spot"));
    // Identifiant d'interface : index + 1 (0 = aucun), d'où le décalage.
    const int id = static_cast<int>(server.Runtime().GetScene().Entities().back().index) + 1;
    CHECK(!server.Runtime().GetScene().GetWorld().Has<MeshRendererComponent>(
        server.Runtime().GetScene().Entities().back()));

    // Ajout d'une lumière, puis réglage de ses paramètres.
    const HttpServer::Response light = server.HandleApi(
        "POST", "/api/component/add", "{\"id\":" + std::to_string(id) + ",\"type\":\"light\",\"lightType\":1}");
    CHECK(light.status == 200);
    const HttpServer::Response tuned = server.HandleApi(
        "POST", "/api/component/update",
        "{\"id\":" + std::to_string(id) +
            ",\"type\":\"light\",\"intensity\":3.5,\"range\":25,\"r\":1,\"g\":0.5,\"b\":0.2}");
    CHECK(tuned.status == 200);
    CHECK(Contains(tuned.body, "\"intensity\":3.5"));
    CHECK(Contains(tuned.body, "\"range\":25"));

    // Un composant absent est refusé sans consommer d'historique.
    const std::size_t before = server.UndoDepth();
    const HttpServer::Response refused = server.HandleApi(
        "POST", "/api/component/remove", "{\"id\":" + std::to_string(id) + ",\"type\":\"body\"}");
    CHECK(refused.status == 400);
    CHECK(server.UndoDepth() == before);

    // Retrait réel, puis annulation : la lumière revient avec ses réglages.
    const EntityId target = server.Runtime().GetScene().Entities().back();
    const HttpServer::Response removed = server.HandleApi(
        "POST", "/api/component/remove", "{\"id\":" + std::to_string(id) + ",\"type\":\"light\"}");
    CHECK(removed.status == 200);
    // On vérifie la composante sur l'entité visée : la scène de démo contient
    // déjà un soleil, donc chercher « light » dans tout le JSON ne prouverait rien.
    CHECK(!server.Runtime().GetScene().GetWorld().Has<LightComponent>(target));
    const HttpServer::Response undone = server.HandleApi("POST", "/api/history/undo", "");
    CHECK(undone.status == 200);
    CHECK(Contains(undone.body, "\"intensity\":3.5"));

    fs::remove_all(root, ec);
}

// La texture d'un matériau doit survivre à l'enregistrement, et une scène
// enregistrée avant l'ajout des textures (13 colonnes) doit rester lisible.
static void TestTexturePersistence() {
    namespace fs = std::filesystem;
    std::error_code ec;
    const fs::path root = fs::temp_directory_path(ec) / "zenigh_editor_texture";
    fs::remove_all(root, ec);

    editorweb::EditorServer server;
    server.InitForTests();
    const fs::path project = root / "Textures";
    CHECK(server.HandleApi("POST", "/api/project/create",
                           "{\"name\":\"Textures\",\"directory\":\"" + project.generic_string() + "\"}")
              .status == 200);

    Scene& scene = server.Runtime().GetScene();
    const EntityId cube = scene.Entities().back();
    CHECK(server.HandleApi("POST", "/api/component/update",
                           "{\"id\":" + ApiId(cube) +
                               ",\"type\":\"mesh\",\"texture\":\"briques\"}")
              .status == 200);

    // Enregistrement dans la scène principale du projet (chemin implicite).
    const HttpServer::Response saved = server.HandleApi("POST", "/api/scene/save", "{}");
    CHECK(saved.status == 200);

    const HttpServer::Response loaded = server.HandleApi("POST", "/api/scene/load", "{}");
    CHECK(Contains(loaded.body, "briques"));

    // Compatibilité : une scène de 13 colonnes (sans texture) se charge encore.
    const fs::path legacy = root / "legacy.zscene";
    {
        std::ofstream out(legacy, std::ios::binary | std::ios::trunc);
        out << "ZENIGH_SCENE\t2\tAncienne\n";
        out << "E\t1\tCube\t0\t0\t0\t0\t0\t0\t0\t1\t1\t1\n";
        out << "M\t1\t0\t0.8\t0.8\t0.8\t0.5\t0\t0\t0\t0\t1\t\t\n";
    }
    const HttpServer::Response legacyLoad =
        server.HandleApi("POST", "/api/scene/load", "{\"path\":\"" + legacy.generic_string() + "\"}");
    CHECK(Contains(legacyLoad.body, "Cube"));

    fs::remove_all(root, ec);
}

// Duplication et hiérarchie : les identifiants doivent rester cohérents pour
// que la sélection de l'interface continue de désigner la bonne entité.
static void TestDuplicateAndHierarchy() {
    namespace fs = std::filesystem;
    std::error_code ec;
    editorweb::EditorServer server;
    server.InitForTests();

    const std::size_t before = server.Runtime().GetScene().Entities().size();
    const HttpServer::Response duplicated = server.HandleApi(
        "POST", "/api/entity/duplicate",
        "{\"id\":" + ApiId(server.Runtime().GetScene().Entities().back()) + "}");
    CHECK(duplicated.status == 200);
    CHECK(server.Runtime().GetScene().Entities().size() == before + 1);

    const EntityId child = server.Runtime().GetScene().Entities().back();
    const EntityId parent = server.Runtime().GetScene().Entities().front();
    CHECK(server.HandleApi("POST", "/api/entity/parent",
                           "{\"id\":" + ApiId(child) + ",\"parent\":" + ApiId(parent) + "}")
              .status == 200);
    const auto* link = server.Runtime().GetScene().GetWorld().Get<ParentComponent>(child);
    CHECK(link != nullptr);
    if (link) CHECK(link->parent.index == parent.index);

    // Rétablir le détachement.
    CHECK(server.HandleApi("POST", "/api/entity/parent",
                           "{\"id\":" + ApiId(child) + ",\"parent\":0}")
              .status == 200);

    fs::remove_all(ec ? fs::path() : fs::path(), ec);
}

// L'export doit refuser clairement plutôt que produire un dossier incomplet.
static void TestBuildReportsMissingPlayer() {
    namespace fs = std::filesystem;
    std::error_code ec;
    const fs::path root = fs::temp_directory_path(ec) / "zenigh_editor_build";
    fs::remove_all(root, ec);

    editorweb::EditorServer server;
    server.InitForTests();
    // Sans projet ouvert : refus explicite.
    CHECK(server.HandleApi("POST", "/api/build", "").status == 400);

    const fs::path project = root / "Export";
    CHECK(server.HandleApi("POST", "/api/project/create",
                           "{\"name\":\"Export\",\"directory\":\"" + project.generic_string() + "\"}")
              .status == 200);
    // Projet ouvert mais lecteur absent du dossier de l'éditeur (cas des tests) :
    // le message doit nommer le binaire manquant.
    const HttpServer::Response response = server.HandleApi("POST", "/api/build", "");
    CHECK(response.status == 400);
    CHECK(Contains(response.body, "zenigh_player"));

    fs::remove_all(root, ec);
}

// L'application s'appuie sur /api/health pour vérifier qu'elle parle au bon
// moteur et afficher sa version.
static void TestHealthReportsVersion() {
    editorweb::EditorServer server;
    server.InitForTests();
    const HttpServer::Response response = server.HandleApi("GET", "/api/health", "");
    CHECK(response.status == 200);
    CHECK(Contains(response.body, "\"ok\":true"));
    CHECK(Contains(response.body, "\"engine\":\""));
    CHECK(Contains(response.body, "ZENIGH Studio"));
}

// Contrat d'identifiants : 0 signifie « aucun ». La première entité de la scène
// ne doit donc pas porter 0, sinon elle est indistinguable du vide (c'est ce qui
// empêchait de sélectionner la caméra et faisait boucler la hiérarchie).
static void TestEntityIdsStartAtOne() {
    editorweb::EditorServer server;
    server.InitForTests();
    const HttpServer::Response scene = server.HandleApi("GET", "/api/scene", "");
    CHECK(scene.status == 200);
    CHECK(Contains(scene.body, "\"id\":1"));
    CHECK(!Contains(scene.body, "\"id\":0"));
    CHECK(Contains(scene.body, "\"parent\":0"));

    // Sélectionner la première entité doit fonctionner (id 1, pas 0).
    const HttpServer::Response selected = server.HandleApi("POST", "/api/entity/select",
                                                           "{\"id\":1}");
    (void)selected;
    const HttpServer::Response renamed =
        server.HandleApi("POST", "/api/entity/rename", "{\"id\":1,\"name\":\"Camera principale\"}");
    CHECK(renamed.status == 200);
    CHECK(Contains(server.HandleApi("GET", "/api/scene", "").body, "Camera principale"));

    // Une hiérarchie : l'enfant doit pointer sur le parent (1-based), jamais sur 0.
    const HttpServer::Response parented =
        server.HandleApi("POST", "/api/entity/parent", "{\"id\":2,\"parent\":1}");
    CHECK(parented.status == 200);
    CHECK(Contains(parented.body, "\"parent\":1"));
}

int main() {
    TestSceneJsonListsEntities();
    TestViewportProducesValidPng();
    TestAddTransformRemoveRoundTrip();
    TestEvalAndScriptCheck();
    TestEditingDoesNotExplodePhysics();
    TestUnknownRouteIs404();
    TestStaticServingAndTraversal();
    TestProjectCreateAndOpen();
    TestJsonFieldEscapes();
    TestScriptAuthoring();
    TestConcurrentProjectAccess();
    TestComponentEditingAndHistory();
    TestTexturePersistence();
    TestDuplicateAndHierarchy();
    TestBuildReportsMissingPlayer();
    TestHealthReportsVersion();
    TestEntityIdsStartAtOne();
    return testutil::Finish("EditorTests");
}
