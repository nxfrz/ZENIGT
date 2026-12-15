#include "EditorServer.h"

#ifndef ZENIGH_VERSION
#define ZENIGH_VERSION "0.0.0-hors-cmake"
#endif

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <vector>
#include <sstream>

#include "core/Logger.h"
#include "scene/Component.h"
#include "scripting/ScriptComponent.h"

namespace zenigh::editorweb {

namespace {

// --- encodage base64 (pour le PNG du viewport) -----------------------------
std::string Base64Encode(const std::string& data) {
    static const char* table = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    out.reserve((data.size() + 2) / 3 * 4);
    std::size_t i = 0;
    while (i + 2 < data.size()) {
        const std::uint32_t n = (static_cast<std::uint8_t>(data[i]) << 16) |
                                (static_cast<std::uint8_t>(data[i + 1]) << 8) |
                                static_cast<std::uint8_t>(data[i + 2]);
        out += table[(n >> 18) & 63];
        out += table[(n >> 12) & 63];
        out += table[(n >> 6) & 63];
        out += table[n & 63];
        i += 3;
    }
    if (i < data.size()) {
        std::uint32_t n = static_cast<std::uint8_t>(data[i]) << 16;
        if (i + 1 < data.size()) n |= static_cast<std::uint8_t>(data[i + 1]) << 8;
        out += table[(n >> 18) & 63];
        out += table[(n >> 12) & 63];
        out += (i + 1 < data.size()) ? table[(n >> 6) & 63] : '=';
        out += '=';
    }
    return out;
}

std::uint32_t Crc32(const std::uint8_t* data, std::size_t size) {
    static std::uint32_t table[256];
    static bool init = false;
    if (!init) {
        for (std::uint32_t i = 0; i < 256; ++i) {
            std::uint32_t c = i;
            for (int k = 0; k < 8; ++k) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
            table[i] = c;
        }
        init = true;
    }
    std::uint32_t crc = 0xFFFFFFFFu;
    for (std::size_t i = 0; i < size; ++i) crc = table[(crc ^ data[i]) & 0xFF] ^ (crc >> 8);
    return crc ^ 0xFFFFFFFFu;
}

void AppendBE32(std::string& out, std::uint32_t v) {
    out += static_cast<char>((v >> 24) & 0xFF);
    out += static_cast<char>((v >> 16) & 0xFF);
    out += static_cast<char>((v >> 8) & 0xFF);
    out += static_cast<char>(v & 0xFF);
}

void AppendChunk(std::string& png, const char* type, const std::string& data) {
    AppendBE32(png, static_cast<std::uint32_t>(data.size()));
    const std::string payload = std::string(type) + data;
    png += payload;
    AppendBE32(png, Crc32(reinterpret_cast<const std::uint8_t*>(payload.data()), payload.size()));
}


// --- DEFLATE à codes fixes (RFC 1951) --------------------------------------
struct BitWriter {
    std::string out;
    std::uint32_t bitBuffer = 0;
    int bitCount = 0;

    void Bits(std::uint32_t value, int count) {
        bitBuffer |= (value & ((1u << count) - 1u)) << bitCount;
        bitCount += count;
        while (bitCount >= 8) {
            out += static_cast<char>(bitBuffer & 0xFF);
            bitBuffer >>= 8;
            bitCount -= 8;
        }
    }
    // Huffman : codes à l'envers (LSB d'abord).
    void Huffman(std::uint32_t code, int length) {
        std::uint32_t reversed = 0;
        for (int i = 0; i < length; ++i) reversed |= ((code >> i) & 1u) << (length - 1 - i);
        Bits(reversed, length);
    }
    void Flush() {
        if (bitCount > 0) { out += static_cast<char>(bitBuffer & 0xFF); bitBuffer = 0; bitCount = 0; }
    }
};

void WriteFixedLiteral(BitWriter& bw, int symbol) {
    if (symbol < 144) bw.Huffman(0x30 + static_cast<std::uint32_t>(symbol), 8);
    else if (symbol < 256) bw.Huffman(0x190 + static_cast<std::uint32_t>(symbol - 144), 9);
    else if (symbol < 280) bw.Huffman(static_cast<std::uint32_t>(symbol - 256), 7);
    else bw.Huffman(0xC0 + static_cast<std::uint32_t>(symbol - 280), 8);
}

void WriteFixedMatch(BitWriter& bw, int length, int distance) {
    // Tables de longueur/distances du RFC 1951 §3.2.5.
    static const int lengthBase[] = {3,  4,  5,  6,  7,  8,  9,  10, 11,  13,
                                     15, 17, 19, 23, 27, 31, 35, 43, 51,  59,
                                     67, 83, 99, 115, 131, 163, 195, 227, 258};
    static const int lengthExtra[] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2,
                                      2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
    static const int distBase[] = {1,   2,   3,   4,   5,   7,    9,    13,   17,   25,
                                   33,  49,  65,  97,  129, 193,  257,  385,  513,  769,
                                   1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
    static const int distExtra[] = {0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6,
                                    6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};

    int li = 28;
    for (int i = 0; i < 29; ++i) {
        if (length <= lengthBase[i] + ((1 << lengthExtra[i]) - 1)) { li = i; break; }
    }
    WriteFixedLiteral(bw, 257 + li);
    if (lengthExtra[li] > 0) bw.Bits(static_cast<std::uint32_t>(length - lengthBase[li]), lengthExtra[li]);

    int di = 29;
    for (int i = 0; i < 30; ++i) {
        if (distance <= distBase[i] + ((1 << distExtra[i]) - 1)) { di = i; break; }
    }
    bw.Huffman(static_cast<std::uint32_t>(di), 5);
    if (distExtra[di] > 0) bw.Bits(static_cast<std::uint32_t>(distance - distBase[di]), distExtra[di]);
}

std::uint32_t Adler32(const std::string& data) {
    std::uint32_t a = 1, b = 0;
    for (const unsigned char c : data) {
        a = (a + c) % 65521;
        b = (b + a) % 65521;
    }
    return (b << 16) | a;
}

// Produit un flux zlib complet (en-tête + DEFLATE + Adler-32).
std::string DeflateFixed(const std::string& raw) {
    BitWriter bw;
    bw.Bits(0x78, 8);
    bw.Bits(0x01, 8);
    bw.Bits(1, 1);                       // BFINAL
    bw.Bits(1, 2);                       // BTYPE = 01 (codes fixes)

    const std::size_t n = raw.size();
    const std::size_t kWindow = 32768;
    const std::size_t kMaxMatch = 258;
    std::vector<std::uint32_t> head(65536, 0xFFFFFFFFu);
    std::vector<std::uint32_t> prev(n, 0xFFFFFFFFu);
    std::size_t pos = 0;
    while (pos < n) {
        int bestLen = 0;
        std::size_t bestDist = 0;
        if (pos + 3 <= n) {
            const std::uint32_t h = ((static_cast<std::uint8_t>(raw[pos]) << 8) |
                                     static_cast<std::uint8_t>(raw[pos + 1]));
            std::size_t candidate = head[h];
            head[h] = static_cast<std::uint32_t>(pos);
            prev[pos] = static_cast<std::uint32_t>(candidate);
            int chain = 0;
            while (candidate != 0xFFFFFFFFu && chain++ < 32) {
                if (pos - candidate > kWindow) break;
                std::size_t len = 0;
                while (len < kMaxMatch && pos + len < n && raw[candidate + len] == raw[pos + len]) ++len;
                if (static_cast<int>(len) > bestLen) {
                    bestLen = static_cast<int>(len);
                    bestDist = pos - candidate;
                    if (bestLen >= 258) break;
                }
                candidate = prev[candidate];
            }
        }
        if (bestLen >= 3) {
            WriteFixedMatch(bw, bestLen, static_cast<int>(bestDist));
            pos += static_cast<std::size_t>(bestLen);
        } else {
            WriteFixedLiteral(bw, static_cast<std::uint8_t>(raw[pos]));
            ++pos;
        }
    }
    WriteFixedLiteral(bw, 256);          // fin de bloc
    bw.Flush();
    bw.out += static_cast<char>((Adler32(raw) >> 24) & 0xFF);
    // En réalité Adler-32 est stocké en big-endian ; on l'ajoute correctement :
    bw.out.pop_back();
    std::string result = bw.out;
    const std::uint32_t adler = Adler32(raw);
    result += static_cast<char>((adler >> 24) & 0xFF);
    result += static_cast<char>((adler >> 16) & 0xFF);
    result += static_cast<char>((adler >> 8) & 0xFF);
    result += static_cast<char>(adler & 0xFF);
    return result;
}

// Encode un framebuffer RGBA en PNG (non compressé : zlib « stored »). Évite
// toute dépendance externe ; la taille reste raisonnable pour un viewport.
std::string EncodePng(const Framebuffer& fb) {
    std::string png;
    const char signature[8] = {'\x89', 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};
    png.append(signature, 8);

    // IHDR
    std::string ihdr;
    AppendBE32(ihdr, static_cast<std::uint32_t>(fb.width));
    AppendBE32(ihdr, static_cast<std::uint32_t>(fb.height));
    ihdr += static_cast<char>(8);      // 8 bits par canal
    ihdr += static_cast<char>(6);      // RGBA
    ihdr += static_cast<char>(0);
    ihdr += static_cast<char>(0);
    ihdr += static_cast<char>(0);
    AppendChunk(png, "IHDR", ihdr);

    // Données brutes : chaque ligne préfixée par 0 (pas de filtre).
    std::string raw;
    raw.reserve(static_cast<std::size_t>(fb.height) * (static_cast<std::size_t>(fb.width) * 4 + 1));
    for (int y = 0; y < fb.height; ++y) {
        raw += static_cast<char>(0);
        const std::uint8_t* row = &fb.pixels[static_cast<std::size_t>(y) * static_cast<std::size_t>(fb.width) * 4];
        raw.append(reinterpret_cast<const char*>(row),
                   static_cast<std::size_t>(fb.width) * 4);
    }

    // Compression DEFLATE maison : blocs à codes fixes (RFC 1951 §3.2.6) avec
    // correspondances LZ77 sur une fenêtre de 32 Ko. Les images de viewport sont
    // très redondantes (ciel, sol, faces unies) : on divise la taille par ~15
    // sans dépendre de zlib. Niveau volontairement simple (recherche de
    // correspondance bornée) pour rester rapide sur 1 Mo.
    std::string zlib = DeflateFixed(raw);
    if (zlib.size() >= raw.size() + raw.size() / 1000 + 12) {
        // Repli : blocs « stored » si la compression ne gagne rien.
        zlib.clear();
        zlib += static_cast<char>(0x78);
        zlib += static_cast<char>(0x01);
        std::size_t offset = 0;
        while (offset < raw.size()) {
            const std::size_t chunkSize = std::min<std::size_t>(65535, raw.size() - offset);
            const bool final = offset + chunkSize >= raw.size();
            zlib += static_cast<char>(final ? 1 : 0);
            const std::uint16_t len = static_cast<std::uint16_t>(chunkSize);
            const std::uint16_t nlen = static_cast<std::uint16_t>(~len);
            zlib += static_cast<char>(len & 0xFF);
            zlib += static_cast<char>((len >> 8) & 0xFF);
            zlib += static_cast<char>(nlen & 0xFF);
            zlib += static_cast<char>((nlen >> 8) & 0xFF);
            zlib.append(raw, offset, chunkSize);
            offset += chunkSize;
        }
    }
    AppendChunk(png, "IDAT", zlib);
    AppendChunk(png, "IEND", {});
    return png;
}


} // namespace

EditorServer::EditorServer() = default;
EditorServer::~EditorServer() { Stop(); }

void EditorServer::InitForTests() {
    m_runtime = std::make_unique<GameRuntime>();
    m_runtime->CreateDemoScene();
}

const GameRuntime& EditorServer::Runtime() const { return *m_runtime; }

GameRuntime& EditorServer::Runtime() {
    if (!m_runtime) {
        m_runtime = std::make_unique<GameRuntime>();
        m_runtime->CreateDemoScene();
    }
    return *m_runtime;
}

void EditorServer::Advance(double dt) {
    std::lock_guard<std::recursive_mutex> lock(m_runtimeLock);
    Runtime().FixedStep(dt);
}

std::string EditorServer::SnapshotDir() {
    if (m_snapshotDir.empty()) {
        std::error_code ec;
        const std::filesystem::path dir =
            std::filesystem::temp_directory_path(ec) / "zenigh_history";
        std::filesystem::create_directories(dir, ec);
        m_snapshotDir = dir.string();
    }
    return m_snapshotDir;
}

void EditorServer::TrimHistory(std::deque<std::string>& stack) {
    std::error_code ec;
    // 50 pas en arrière suffisent largement et bornent l'espace disque.
    while (stack.size() > 50) {
        std::filesystem::remove(stack.front(), ec);
        stack.pop_front();
    }
}

void EditorServer::PushUndo() {
    if (!m_runtime) return;
    const std::string dir = SnapshotDir();
    if (dir.empty()) return;
    const std::string path = dir + "/snap_" + std::to_string(m_snapshotSeq++) + ".zscene";
    if (!m_runtime->GetScene().Save(path)) return;
    m_undo.push_back(path);
    TrimHistory(m_undo);
    // Une nouvelle action invalide la branche « rétablir ».
    std::error_code ec;
    for (const std::string& stale : m_redo) std::filesystem::remove(stale, ec);
    m_redo.clear();
}

bool EditorServer::Undo() {
    if (m_undo.empty() || !m_runtime) return false;
    const std::string target = m_undo.back();
    m_undo.pop_back();
    const std::string current =
        SnapshotDir() + "/snap_" + std::to_string(m_snapshotSeq++) + ".zscene";
    if (m_runtime->GetScene().Save(current)) {
        m_redo.push_back(current);
        TrimHistory(m_redo);
    }
    if (!m_runtime->LoadScene(target)) return false;
    std::error_code ec;
    std::filesystem::remove(target, ec);
    return true;
}

bool EditorServer::Redo() {
    if (m_redo.empty() || !m_runtime) return false;
    const std::string target = m_redo.back();
    m_redo.pop_back();
    const std::string current =
        SnapshotDir() + "/snap_" + std::to_string(m_snapshotSeq++) + ".zscene";
    if (m_runtime->GetScene().Save(current)) {
        m_undo.push_back(current);
        TrimHistory(m_undo);
    }
    if (!m_runtime->LoadScene(target)) return false;
    std::error_code ec;
    std::filesystem::remove(target, ec);
    return true;
}

bool EditorServer::IsRunning() const noexcept { return m_http && m_http->IsRunning(); }
std::uint16_t EditorServer::Port() const noexcept { return m_http ? m_http->Port() : 0; }
std::uint64_t EditorServer::RequestCount() const { return m_http ? m_http->RequestCount() : 0; }

bool EditorServer::Start(const Options& options) {
    std::lock_guard<std::recursive_mutex> lock(m_runtimeLock);
    m_options = options;
    Runtime();                                        // scène de démo prête
    // Le Hub peut demander l'ouverture directe d'un projet (accès au moteur).
    if (!m_options.openProject.empty()) OpenProject(m_options.openProject);
    m_http = std::make_unique<HttpServer>();
    if (!m_options.webRoot.empty()) m_http->SetStaticDirectory(m_options.webRoot);
    RegisterRoutes();
    const std::uint16_t port = m_http->Start(m_options.bindAddress, m_options.port);
    if (port == 0) {
        Logger::Error("EditorServer : impossible de démarrer le serveur");
        return false;
    }
    Logger::Info("Éditeur web : http://localhost:" + std::to_string(port) + "/");
    return true;
}

void EditorServer::Stop() {
    if (m_http) {
        m_http->Stop();
        m_http.reset();
    }
}

// L'interface ne manipule que l'indice de l'entité (stable à l'écran). On le
// retraduit ici en EntityId vivant ; un indice périmé ne fait rien plutôt que
// de toucher une entité recyclée.
// Les identifiants échangés avec l'interface sont ceux de la scène, décalés de
// un : 0 signifie « aucun » (pas de sélection, pas de parent). Sans ce décalage,
// la première entité de la scène portait l'identifiant 0 et devenait
// indistinguable de « rien » — la caméra ne pouvait être ni sélectionnée ni
// placée dans un arbre.
static EntityId EntityFromIndex(const Scene& scene, int identifier) {
    if (identifier <= 0) return EntityId{};
    for (const EntityId id : scene.Entities()) {
        if (static_cast<int>(id.index) + 1 == identifier) return id;
    }
    return EntityId{};
}

void EditorServer::RegisterRoutes() {
    HttpServer& http = *m_http;

    // Chaque route touche la scène : on les enveloppe toutes pour qu'elles
    // soient seules avec le moteur. HttpServer::AcceptLoop appelle les handlers
    // directement depuis son thread, sans passer par HandleApi : le verrou doit
    // donc être pris ici, sinon créer/ouvrir un projet détruit la scène pendant
    // que la boucle principale la fait avancer (plantage du processus).
    auto route = [this, &http](const std::string& path, HttpServer::Handler handler) {
        http.Route(path, [this, handler](const std::string& method, const std::string& body) {
            std::lock_guard<std::recursive_mutex> lock(m_runtimeLock);
            return handler(method, body);
        });
    };

    // État complet : scène, entités, stats, scripts.
    // Identité du moteur : l'application l'affiche et vérifie au lancement
    // qu'elle parle bien au moteur qu'elle embarque.
    route("/api/health", [this](const std::string&, const std::string&) {
        HttpServer::Response r;
        r.body = std::string("{\"ok\":true,\"app\":\"ZENIGH Studio\",\"engine\":\"") +
                 ZENIGH_VERSION + "\",\"project\":" +
                 ((m_project && m_project->IsOpen())
                      ? "\"" + JsonEscape(m_project->Settings().name) + "\""
                      : "null") +
                 "}";
        return r;
    });

    route("/api/scene", [this](const std::string&, const std::string&) {
        HttpServer::Response r;
        r.body = SceneJson();
        return r;
    });

    // Un pas de simulation (jeu).
    route("/api/step", [this](const std::string&, const std::string& body) {
        const double dt = std::atof(JsonNumberField(body, "dt", "0.0166667").c_str());
        const std::string steps = JsonNumberField(body, "steps", "1");
        const int count = std::max(1, std::atoi(steps.c_str()));
        Framebuffer fb;
        for (int i = 0; i < count; ++i) Runtime().Update(fb, dt, 16, 16);
        HttpServer::Response r;
        r.body = SceneJson();
        return r;
    });

    // Rendu du viewport en PNG (data-URL).
    route("/api/viewport", [this](const std::string&, const std::string&) {
        HttpServer::Response r;
        r.contentType = "text/plain";
        r.body = RenderPngBase64();
        return r;
    });

    // Créer une entité : {"name":"...","primitive":0}
    route("/api/entity/add", [this](const std::string&, const std::string& body) {
        GameRuntime& rt = Runtime();
        const std::string name = JsonStringField(body, "name");
        const int primitive = std::atoi(JsonNumberField(body, "primitive", "0").c_str());
        PushUndo();
        Entity e = rt.GetScene().CreateEntity(name.empty() ? "Entité" : name);
        // primitive < 0 : entité vide (lumière, caméra, point de script…)
        if (primitive >= 0) {
            MeshRendererComponent mesh;
            mesh.primitive = static_cast<PrimitiveType>(std::clamp(primitive, 0, 4));
            rt.GetScene().GetWorld().Add(e.Id(), mesh);
        }
        HttpServer::Response r;
        r.body = SceneJson();
        return r;
    });

    // Supprimer : {"id":N}
    route("/api/entity/remove", [this](const std::string&, const std::string& body) {
        GameRuntime& rt = Runtime();
        const EntityId target = EntityFromIndex(rt.GetScene(), std::atoi(JsonNumberField(body, "id", "0").c_str()));
        if (!target.IsNull()) rt.GetScene().DestroyEntity(target);
        HttpServer::Response r;
        r.body = SceneJson();
        return r;
    });

    // Transform : {"id":N,"x":..,"y":..,"z":..,"rx":..,"ry":..,"rz":..,"sx":..,"sy":..,"sz":..}
    route("/api/entity/transform", [this](const std::string&, const std::string& body) {
        // Pendant un glissement la souris envoie des dizaines de positions : on
        // n'empile qu'un instantané, à la fin du geste (history=1).
        if (JsonNumberField(body, "history", "1") != "0") PushUndo();
        GameRuntime& rt = Runtime();
        const EntityId target = EntityFromIndex(rt.GetScene(), std::atoi(JsonNumberField(body, "id", "0").c_str()));
        for (EntityId e : rt.GetScene().Entities()) {
            if (e != target) continue;
            Transform* t = rt.GetScene().GetWorld().Get<Transform>(e);
            if (!t) break;
            t->position = {static_cast<float>(std::atof(JsonNumberField(body, "x", "0").c_str())),
                           static_cast<float>(std::atof(JsonNumberField(body, "y", "0").c_str())),
                           static_cast<float>(std::atof(JsonNumberField(body, "z", "0").c_str()))};
            t->rotation = {static_cast<float>(std::atof(JsonNumberField(body, "rx", "0").c_str())),
                           static_cast<float>(std::atof(JsonNumberField(body, "ry", "0").c_str())),
                           static_cast<float>(std::atof(JsonNumberField(body, "rz", "0").c_str()))};
            t->scale = {static_cast<float>(std::atof(JsonNumberField(body, "sx", "1").c_str())),
                        static_cast<float>(std::atof(JsonNumberField(body, "sy", "1").c_str())),
                        static_cast<float>(std::atof(JsonNumberField(body, "sz", "1").c_str()))};
            break;
        }
        HttpServer::Response r;
        r.body = SceneJson();
        return r;
    });

    // Attacher un script : {"id":N,"source":"..."}
    // ------------------------------------------------------------------
    // Édition structurée : nom, duplication, hiérarchie, composants.
    // Chaque mutation enregistre un instantané pour l'historique (Ctrl+Z).
    // ------------------------------------------------------------------
    route("/api/entity/rename", [this](const std::string&, const std::string& body) {
        Scene& scene = Runtime().GetScene();
        const EntityId id = EntityFromIndex(scene, std::atoi(JsonNumberField(body, "id", "0").c_str()));
        const std::string name = JsonStringField(body, "name");
        HttpServer::Response r;
        if (id.IsNull() || name.empty()) {
            r.status = 400;
            r.body = "{\"ok\":false,\"error\":\"entité ou nom invalide\"}";
            return r;
        }
        PushUndo();
        if (auto* n = scene.GetWorld().Get<NameComponent>(id)) n->name = name;
        r.body = SceneJson();
        return r;
    });

    route("/api/entity/duplicate", [this](const std::string&, const std::string& body) {
        Scene& scene = Runtime().GetScene();
        const EntityId id = EntityFromIndex(scene, std::atoi(JsonNumberField(body, "id", "0").c_str()));
        HttpServer::Response r;
        if (id.IsNull()) {
            r.status = 400;
            r.body = "{\"ok\":false,\"error\":\"entité inconnue\"}";
            return r;
        }
        PushUndo();
        // Instantiate copie les composants et les descendants sous le parent.
        Entity copy = scene.Instantiate(scene.Wrap(id));
        if (auto* n = scene.GetWorld().Get<NameComponent>(copy.Id())) n->name += " (copie)";
        r.body = SceneJson();
        return r;
    });

    route("/api/entity/parent", [this](const std::string&, const std::string& body) {
        Scene& scene = Runtime().GetScene();
        const EntityId child = EntityFromIndex(scene, std::atoi(JsonNumberField(body, "id", "0").c_str()));
        const EntityId parent =
            EntityFromIndex(scene, std::atoi(JsonNumberField(body, "parent", "0").c_str()));
        HttpServer::Response r;
        if (child.IsNull()) {
            r.status = 400;
            r.body = "{\"ok\":false,\"error\":\"entité inconnue\"}";
            return r;
        }
        PushUndo();
        scene.SetParent(child, parent);
        r.body = SceneJson();
        return r;
    });

    route("/api/component/add", [this](const std::string&, const std::string& body) {
        Scene& scene = Runtime().GetScene();
        World& world = scene.GetWorld();
        const EntityId id = EntityFromIndex(scene, std::atoi(JsonNumberField(body, "id", "0").c_str()));
        const std::string type = JsonStringField(body, "type");
        HttpServer::Response r;
        if (id.IsNull()) {
            r.status = 400;
            r.body = "{\"ok\":false,\"error\":\"entité inconnue\"}";
            return r;
        }
        PushUndo();
        bool ok = true;
        if (type == "mesh") {
            MeshRendererComponent mesh;
            mesh.primitive = static_cast<PrimitiveType>(
                std::clamp(std::atoi(JsonNumberField(body, "primitive", "0").c_str()), 0, 4));
            world.Add(id, mesh);
        } else if (type == "light") {
            LightComponent light;
            light.type = static_cast<LightType>(
                std::clamp(std::atoi(JsonNumberField(body, "lightType", "0").c_str()), 0, 1));
            world.Add(id, light);
        } else if (type == "camera") {
            world.Add(id, CameraComponent{});
        } else if (type == "box") {
            world.Add(id, BoxCollider{});
        } else if (type == "sphere") {
            world.Add(id, SphereCollider{});
        } else if (type == "capsule") {
            world.Add(id, CapsuleCollider{});
        } else if (type == "body") {
            world.Add(id, RigidBody{});
        } else {
            ok = false;
        }
        if (!ok) {
            // Rien n'a changé : l'instantané pris juste avant est inutile.
            if (!m_undo.empty()) m_undo.pop_back();
            r.status = 400;
            r.body = "{\"ok\":false,\"error\":\"type de composant inconnu\"}";
            return r;
        }
        r.body = SceneJson();
        return r;
    });

    route("/api/component/remove", [this](const std::string&, const std::string& body) {
        Scene& scene = Runtime().GetScene();
        World& world = scene.GetWorld();
        const EntityId id = EntityFromIndex(scene, std::atoi(JsonNumberField(body, "id", "0").c_str()));
        const std::string type = JsonStringField(body, "type");
        HttpServer::Response r;
        if (id.IsNull()) {
            r.status = 400;
            r.body = "{\"ok\":false,\"error\":\"entité inconnue\"}";
            return r;
        }
        const bool present =
            (type == "mesh" && world.Has<MeshRendererComponent>(id)) ||
            (type == "light" && world.Has<LightComponent>(id)) ||
            (type == "camera" && world.Has<CameraComponent>(id)) ||
            (type == "box" && world.Has<BoxCollider>(id)) ||
            (type == "sphere" && world.Has<SphereCollider>(id)) ||
            (type == "capsule" && world.Has<CapsuleCollider>(id)) ||
            (type == "body" && world.Has<RigidBody>(id)) ||
            (type == "script" && world.Has<ScriptComponent>(id));
        if (!present) {
            r.status = 400;
            r.body = "{\"ok\":false,\"error\":\"composant absent ou type inconnu\"}";
            return r;
        }
        PushUndo();
        bool ok = true;
        if (type == "mesh") world.Remove<MeshRendererComponent>(id);
        else if (type == "light") world.Remove<LightComponent>(id);
        else if (type == "camera") world.Remove<CameraComponent>(id);
        else if (type == "box") world.Remove<BoxCollider>(id);
        else if (type == "sphere") world.Remove<SphereCollider>(id);
        else if (type == "capsule") world.Remove<CapsuleCollider>(id);
        else if (type == "body") world.Remove<RigidBody>(id);
        else if (type == "script") world.Remove<ScriptComponent>(id);
        else ok = false;
        if (!ok && !m_undo.empty()) m_undo.pop_back();
        r.body = ok ? SceneJson() : std::string("{\"ok\":false,\"error\":\"type inconnu\"}");
        if (!ok) r.status = 400;
        return r;
    });

    // Modifie un composant existant. Les champs absents gardent leur valeur :
    // l'interface n'envoie que ce que l'utilisateur vient de changer.
    route("/api/component/update", [this](const std::string&, const std::string& body) {
        Scene& scene = Runtime().GetScene();
        World& world = scene.GetWorld();
        const EntityId id = EntityFromIndex(scene, std::atoi(JsonNumberField(body, "id", "0").c_str()));
        const std::string type = JsonStringField(body, "type");
        HttpServer::Response r;
        if (id.IsNull()) {
            r.status = 400;
            r.body = "{\"ok\":false,\"error\":\"entité inconnue\"}";
            return r;
        }
        auto num = [&body](const char* key, float fallback) {
            return std::strtof(JsonNumberField(body, key, std::to_string(fallback)).c_str(), nullptr);
        };
        // On vérifie que le composant existe avant de prendre un instantané :
        // sinon une requête refusée laisserait une entrée d'historique vide et
        // viderait la pile « rétablir » sans raison.
        const bool present =
            (type == "mesh" && world.Has<MeshRendererComponent>(id)) ||
            (type == "light" && world.Has<LightComponent>(id)) ||
            (type == "camera" && world.Has<CameraComponent>(id)) ||
            (type == "box" && world.Has<BoxCollider>(id)) ||
            (type == "sphere" && world.Has<SphereCollider>(id)) ||
            (type == "capsule" && world.Has<CapsuleCollider>(id)) ||
            (type == "body" && world.Has<RigidBody>(id));
        if (!present) {
            r.status = 400;
            r.body = "{\"ok\":false,\"error\":\"composant absent ou type inconnu\"}";
            return r;
        }
        bool changed = false;
        PushUndo();
        if (type == "mesh") {
            if (auto* m = world.Get<MeshRendererComponent>(id)) {
                m->material.baseColor.x = num("r", m->material.baseColor.x);
                m->material.baseColor.y = num("g", m->material.baseColor.y);
                m->material.baseColor.z = num("b", m->material.baseColor.z);
                m->material.roughness = std::clamp(num("roughness", m->material.roughness), 0.0f, 1.0f);
                m->material.metallic = std::clamp(num("metallic", m->material.metallic), 0.0f, 1.0f);
                m->material.emission.x = num("er", m->material.emission.x);
                m->material.emission.y = num("eg", m->material.emission.y);
                m->material.emission.z = num("eb", m->material.emission.z);
                m->material.texture = JsonStringField(body, "texture");
                m->primitive = static_cast<PrimitiveType>(
                    std::clamp(std::atoi(JsonNumberField(body, "primitive",
                                                         std::to_string(static_cast<int>(m->primitive))).c_str()),
                               0, 4));
                m->visible = num("visible", m->visible ? 1.0f : 0.0f) > 0.5f;
                changed = true;
            }
        } else if (type == "light") {
            if (auto* l = world.Get<LightComponent>(id)) {
                l->type = static_cast<LightType>(std::clamp(
                    std::atoi(JsonNumberField(body, "lightType", std::to_string(static_cast<int>(l->type))).c_str()),
                    0, 1));
                l->color.x = num("r", l->color.x);
                l->color.y = num("g", l->color.y);
                l->color.z = num("b", l->color.z);
                l->intensity = std::max(0.0f, num("intensity", l->intensity));
                l->range = std::max(0.01f, num("range", l->range));
                l->direction.x = num("dx", l->direction.x);
                l->direction.y = num("dy", l->direction.y);
                l->direction.z = num("dz", l->direction.z);
                l->enabled = num("enabled", l->enabled ? 1.0f : 0.0f) > 0.5f;
                changed = true;
            }
        } else if (type == "camera") {
            if (auto* c = world.Get<CameraComponent>(id)) {
                c->fovYDegrees = std::clamp(num("fov", c->fovYDegrees), 10.0f, 140.0f);
                c->nearZ = std::max(0.001f, num("near", c->nearZ));
                c->farZ = std::max(c->nearZ + 0.1f, num("far", c->farZ));
                c->active = num("active", c->active ? 1.0f : 0.0f) > 0.5f;
                changed = true;
            }
        } else if (type == "box") {
            if (auto* b = world.Get<BoxCollider>(id)) {
                b->halfExtents.x = std::max(0.01f, num("hx", b->halfExtents.x));
                b->halfExtents.y = std::max(0.01f, num("hy", b->halfExtents.y));
                b->halfExtents.z = std::max(0.01f, num("hz", b->halfExtents.z));
                b->isTrigger = num("trigger", b->isTrigger ? 1.0f : 0.0f) > 0.5f;
                changed = true;
            }
        } else if (type == "sphere") {
            if (auto* sp = world.Get<SphereCollider>(id)) {
                sp->radius = std::max(0.01f, num("radius", sp->radius));
                sp->isTrigger = num("trigger", sp->isTrigger ? 1.0f : 0.0f) > 0.5f;
                changed = true;
            }
        } else if (type == "capsule") {
            if (auto* cap = world.Get<CapsuleCollider>(id)) {
                cap->halfHeight = std::max(0.01f, num("halfHeight", cap->halfHeight));
                cap->radius = std::max(0.01f, num("radius", cap->radius));
                cap->isTrigger = num("trigger", cap->isTrigger ? 1.0f : 0.0f) > 0.5f;
                changed = true;
            }
        } else if (type == "body") {
            if (auto* rb = world.Get<RigidBody>(id)) {
                rb->mass = std::max(0.01f, num("mass", rb->mass));
                rb->useGravity = num("gravity", rb->useGravity ? 1.0f : 0.0f) > 0.5f;
                rb->isStatic = num("static", rb->isStatic ? 1.0f : 0.0f) > 0.5f;
                rb->restitution = std::clamp(num("restitution", rb->restitution), 0.0f, 1.0f);
                rb->friction = std::clamp(num("friction", rb->friction), 0.0f, 1.0f);
                rb->lockRotation = num("lockRotation", rb->lockRotation ? 1.0f : 0.0f) > 0.5f;
                changed = true;
            }
        }
        if (!changed) {
            if (!m_undo.empty()) m_undo.pop_back();
            r.status = 400;
            r.body = "{\"ok\":false,\"error\":\"composant absent ou type inconnu\"}";
            return r;
        }
        r.body = SceneJson();
        return r;
    });

    route("/api/history/push", [this](const std::string&, const std::string&) {
        PushUndo();
        HttpServer::Response r;
        r.body = SceneJson();
        return r;
    });

    route("/api/history/undo", [this](const std::string&, const std::string&) {
        HttpServer::Response r;
        if (!Undo()) {
            r.status = 409;
            r.body = "{\"ok\":false,\"error\":\"rien à annuler\"}";
            return r;
        }
        r.body = SceneJson();
        return r;
    });

    route("/api/history/redo", [this](const std::string&, const std::string&) {
        HttpServer::Response r;
        if (!Redo()) {
            r.status = 409;
            r.body = "{\"ok\":false,\"error\":\"rien à rétablir\"}";
            return r;
        }
        r.body = SceneJson();
        return r;
    });

    // Export : copie le jeu prêt à jouer dans <projet>/Build — le lecteur et
    // les données, sans l'éditeur. C'est ce dossier qu'on double-clique.
    route("/api/build", [this](const std::string&, const std::string&) {
        HttpServer::Response r;
        if (!m_project || !m_project->IsOpen()) {
            r.status = 400;
            r.body = "{\"ok\":false,\"error\":\"aucun projet ouvert\"}";
            return r;
        }
        namespace fs = std::filesystem;
        const fs::path root = m_project->Directory();

        // Le lecteur est livré à côté de l'éditeur.
        const char* names[] = {"zenigh_player.exe", "zenigh_player"};
        fs::path playerExe;
        std::error_code ec;
        for (const char* name : names) {
            const fs::path candidate = fs::path(m_options.exeDir) / name;
            if (!m_options.exeDir.empty() && fs::exists(candidate, ec)) { playerExe = candidate; break; }
        }
        if (playerExe.empty()) {
            r.status = 400;
            r.body = "{\"ok\":false,\"error\":\"zenigh_player est introuvable à côté de l'éditeur\"}";
            return r;
        }

        // Le jeu doit partir de l'état affiché : on enregistre d'abord la scène.
        m_runtime->GetScene().Save(m_project->MainScenePath().string());

        const fs::path outDir = root / "Build";
        fs::remove_all(outDir, ec);
        fs::create_directories(outDir, ec);
        // Données du jeu : scènes, scripts, assets et description du projet.
        for (const char* sub : {"Scenes", "Scripts", "Assets"}) {
            const fs::path from = root / sub;
            if (fs::exists(from, ec)) fs::copy(from, outDir / sub, fs::copy_options::recursive, ec);
        }
        fs::copy_file(root / "project.zenigh", outDir / "project.zenigh",
                      fs::copy_options::overwrite_existing, ec);

        std::string stem = m_project->Settings().name.empty() ? "jeu" : m_project->Settings().name;
        for (char& c : stem) {
            if (!std::isalnum(static_cast<unsigned char>(c)) && c != '-' && c != '_') c = '_';
        }
        fs::path target = outDir / (stem + playerExe.extension().string());
        fs::copy_file(playerExe, target, fs::copy_options::overwrite_existing, ec);
        if (ec) {
            r.status = 500;
            r.body = "{\"ok\":false,\"error\":\"" + JsonEscape(ec.message()) + "\"}";
            return r;
        }
        Logger::Info("Jeu exporté : " + target.string());
        r.body = "{\"ok\":true,\"path\":\"" + JsonEscape(target.string()) +
                 "\",\"directory\":\"" + JsonEscape(outDir.string()) + "\"}";
        return r;
    });

    // Fichiers du projet : le panneau « Assets » de l'éditeur.
    route("/api/assets", [this](const std::string&, const std::string&) {
        HttpServer::Response r;
        std::string json = "{\"root\":\"\",\"files\":[]}";
        if (m_project && m_project->IsOpen()) {
            const std::filesystem::path root = m_project->Directory();
            json = "{\"root\":\"" + JsonEscape(root.generic_string()) + "\",\"files\":[";
            bool first = true;
            std::error_code ec;
            for (const auto& entry : std::filesystem::recursive_directory_iterator(
                     root, std::filesystem::directory_options::skip_permission_denied, ec)) {
                if (ec) break;
                if (!entry.is_regular_file(ec)) continue;
                const std::filesystem::path& file = entry.path();
                const std::string ext = file.extension().string();
                const std::string rel = std::filesystem::relative(file, root, ec).generic_string();
                if (rel.empty() || rel.rfind(".zenigh_history", 0) == 0) continue;
                if (!first) json += ',';
                first = false;
                json += "{\"name\":\"" + JsonEscape(file.filename().string()) + "\",\"path\":\"" +
                        JsonEscape(rel) + "\",\"ext\":\"" + JsonEscape(ext) +
                        "\",\"size\":" + std::to_string(entry.file_size(ec)) + "}";
            }
            json += "]}";
        } else {
            json = "{\"root\":\"\",\"files\":[]}";
        }
        r.body = json;
        return r;
    });

    route("/api/script/attach", [this](const std::string&, const std::string& body) {
        GameRuntime& rt = Runtime();
        const EntityId target = EntityFromIndex(rt.GetScene(), std::atoi(JsonNumberField(body, "id", "0").c_str()));
        const std::string source = JsonStringField(body, "source");
        std::string name = JsonStringField(body, "name");
        HttpServer::Response r;
        for (EntityId e : rt.GetScene().Entities()) {
            if (e != target) continue;
            World& world = rt.GetScene().GetWorld();

            // Le script doit exister sur le disque AVANT d'être attaché : sinon
            // la scène enregistre un chemin que le jeu exporté ne saurait pas
            // ouvrir, et le jeu tournerait sans scripts.
            std::string relative;
            if (m_project && m_project->IsOpen()) {
                if (name.empty()) name = "script";
                std::string safe;
                for (const char c : name) {
                    safe += (std::isalnum(static_cast<unsigned char>(c)) || c == '_' || c == '-')
                                ? c : '_';
                }
                if (safe.empty()) safe = "script";
                std::error_code ec;
                const std::filesystem::path dir = m_project->Directory() / "Scripts";
                std::filesystem::create_directories(dir, ec);
                std::ofstream out(dir / (safe + ".zs"), std::ios::binary | std::ios::trunc);
                out << source;
                out.close();
                relative = "Scripts/" + safe + ".zs";
            }

            const bool ok = rt.GetScripts().AttachSource(world, e, source,
                                                         relative.empty() ? "<inline>" : relative);
            if (ok) {
                // Chemin relatif au projet : la scène reste portable d'une
                // machine à l'autre. « <inline> » = script non enregistré.
                if (auto* sc = world.Get<ScriptComponent>(e)) {
                    sc->scriptPath = relative.empty() ? "<inline>" : relative;
                    sc->className = name;
                }
            }
            r.body = std::string("{\"ok\":") + (ok ? "true" : "false") +
                     ",\"path\":\"" + JsonEscape(relative) +
                     "\",\"error\":\"" + JsonEscape(ok ? "" : rt.GetScripts().LastError()) + "\"}";
            return r;
        }
        r.status = 404;
        r.body = "{\"ok\":false,\"error\":\"entité introuvable\"}";
        return r;
    });

    // Console : évaluer une expression ZenScript.
    route("/api/eval", [this](const std::string&, const std::string& body) {
        GameRuntime& rt = Runtime();
        const std::string expression = JsonStringField(body, "expression");
        const ScriptValue value = rt.GetScripts().Evaluate(expression, &rt.GetScene().GetWorld(), {},
                                                           &rt.GetPhysics());
        HttpServer::Response r;
        r.body = "{\"value\":\"" + JsonEscape(value.AsString()) +
                 "\",\"error\":\"" + JsonEscape(rt.GetScripts().LastError()) + "\"}";
        return r;
    });

    // Compilation de script : {"source":"..."} -> diagnostics
    route("/api/script/check", [this](const std::string&, const std::string& body) {
        GameRuntime& rt = Runtime();
        const std::string source = JsonStringField(body, "source");
        const bool ok = rt.GetScripts().CompileCheck(source);
        std::ostringstream out;
        out << "{\"ok\":" << (ok ? "true" : "false") << ",\"diagnostics\":[";
        bool first = true;
        for (const auto& d : rt.GetScripts().Diagnostics()) {
            if (!first) out << ',';
            first = false;
            out << "{\"message\":\"" << JsonEscape(d.message) << "\",\"line\":" << d.line
                << ",\"column\":" << d.column << '}';
        }
        out << "]}";
        HttpServer::Response r;
        r.body = out.str();
        return r;
    });

    // Sauvegarde / chargement
    route("/api/scene/save", [this](const std::string&, const std::string& body) {
        GameRuntime& rt = Runtime();
        std::string path = JsonStringField(body, "path");
        // Sans chemin explicite on enregistre la scène principale du projet :
        // c'est ce qu'attend le bouton « Enregistrer la scène ».
        if (path.empty() && m_project && m_project->IsOpen()) {
            path = m_project->MainScenePath().string();
        }
        const bool ok = !path.empty() && rt.GetScene().Save(path);
        HttpServer::Response r;
        r.body = std::string("{\"ok\":") + (ok ? "true" : "false") +
                 ",\"path\":\"" + JsonEscape(path) + "\"}";
        return r;
    });
    route("/api/scene/load", [this](const std::string&, const std::string& body) {
        GameRuntime& rt = Runtime();
        std::string path = JsonStringField(body, "path");
        if (path.empty() && m_project && m_project->IsOpen()) {
            path = m_project->MainScenePath().string();
        }
        const bool loaded = !path.empty() && rt.LoadScene(path);
        HttpServer::Response r;
        r.body = SceneJson();
        (void)loaded;
        return r;
    });

    // Nouvelle scène de démo
    route("/api/scene/reset", [this](const std::string&, const std::string&) {
        Runtime().CreateDemoScene();
        HttpServer::Response r;
        r.body = SceneJson();
        return r;
    });

    // Arrêt propre (le runner se termine)
    // ------------------------------------------------------------------
    // Projets : le Hub (page d'accueil) crée ou ouvre un projet puis laisse
    // l'utilisateur entrer directement dans l'éditeur.
    // ------------------------------------------------------------------
    route("/api/project", [this](const std::string&, const std::string&) {
        HttpServer::Response r;
        r.body = ProjectJson();
        return r;
    });

    route("/api/projects", [this](const std::string&, const std::string&) {
        HttpServer::Response r;
        r.body = ProjectsJson();
        return r;
    });

    // Créer un projet : {"name":"MonJeu","directory":"/chemin/du/projet"}
    route("/api/project/create", [this](const std::string&, const std::string& body) {
        const std::string name = JsonStringField(body, "name");
        std::string directory = JsonStringField(body, "directory");
        if (directory.empty() && !m_options.projectsDir.empty() && !name.empty()) {
            directory = (std::filesystem::path(m_options.projectsDir) / name).string();
        }
        std::string error;
        if (name.empty()) error = "nom de projet vide";
        else if (directory.empty()) error = "dossier de projet vide";
        else if (!Project::IsValidName(name)) error = "nom invalide (lettres, chiffres, - et _ uniquement)";
        if (error.empty()) {
            auto project = std::make_unique<Project>();
            std::error_code ec;
            std::filesystem::create_directories(directory, ec);
            if (!project->Create(directory, name)) {
                error = "création impossible (le projet existe peut-être déjà)";
            } else {
                m_project = std::move(project);
                LoadProjectScene();
            }
        }
        HttpServer::Response r;
        r.status = error.empty() ? 200 : 400;
        r.body = error.empty() ? ProjectJson()
                               : "{\"ok\":false,\"error\":\"" + JsonEscape(error) + "\"}";
        return r;
    });

    // Ouvrir un projet existant : {"directory":"/chemin/du/projet"}
    route("/api/project/open", [this](const std::string&, const std::string& body) {
        const std::string directory = JsonStringField(body, "directory");
        std::string error;
        if (directory.empty()) {
            error = "dossier vide";
        } else if (!OpenProject(directory)) {
            error = "project.zenigh introuvable ou illisible";
        }
        HttpServer::Response r;
        r.status = error.empty() ? 200 : 400;
        r.body = error.empty() ? ProjectJson()
                               : "{\"ok\":false,\"error\":\"" + JsonEscape(error) + "\"}";
        return r;
    });

    // Enregistrer un script dans le projet : {"source":"...","name":"joueur"}
    route("/api/script/save", [this](const std::string&, const std::string& body) {
        const std::string source = JsonStringField(body, "source");
        std::string name = JsonStringField(body, "name");
        if (name.empty()) name = "script";
        // Un nom de script est un simple identifiant : pas de chemin.
        for (char& c : name) {
            if (c == '/' || c == '\\' || c == ':' ) c = '_';
        }
        HttpServer::Response r;
        if (!m_project || !m_project->IsOpen()) {
            r.status = 400;
            r.body = "{\"ok\":false,\"error\":\"aucun projet ouvert\"}";
            return r;
        }
        std::error_code ec;
        const std::filesystem::path dir = m_project->Directory() / "Scripts";
        std::filesystem::create_directories(dir, ec);
        const std::filesystem::path file = dir / (name + ".zs");
        std::ofstream out(file, std::ios::trunc);
        out << source;
        const bool ok = static_cast<bool>(out);
        out.close();
        r.status = ok ? 200 : 500;
        r.body = std::string("{\"ok\":") + (ok ? "true" : "false") + ",\"path\":\"" +
                 JsonEscape(file.string()) + "\"}";
        return r;
    });

    route("/api/quit", [this](const std::string&, const std::string&) {
        HttpServer::Response r;
        r.body = "{\"ok\":true}";
        Stop();
        return r;
    });
}

HttpServer::Response EditorServer::HandleApi(const std::string& method, const std::string& path,
                                             const std::string& body) {
    // Un handler lit ou modifie la scène : il doit être seul avec le moteur.
    std::lock_guard<std::recursive_mutex> lock(m_runtimeLock);
    if (!m_http) {
        m_http = std::make_unique<HttpServer>();
        RegisterRoutes();
    }
    return m_http->Dispatch(method, path, body);
}

std::string EditorServer::RenderPngBase64() {
    GameRuntime& rt = Runtime();
    Framebuffer fb;
    const auto start = std::chrono::high_resolution_clock::now();
    rt.Render(fb, m_options.viewportWidth, m_options.viewportHeight);
    const auto end = std::chrono::high_resolution_clock::now();
    m_lastFrameMs = static_cast<std::uint64_t>(
        std::chrono::duration_cast<std::chrono::microseconds>(end - start).count());
    return "data:image/png;base64," + Base64Encode(EncodePng(fb));
}

namespace {

// Dossier des projets par défaut : Documents/ZENIGH Projects (comme le Hub
// natif). HOME sous Linux/macOS, USERPROFILE sous Windows.
std::string DefaultProjectsRoot() {
    const char* home = std::getenv("HOME");
#ifdef _WIN32
    if (home == nullptr) home = std::getenv("USERPROFILE");
#endif
    if (home == nullptr) return "projects";
    return (std::filesystem::path(home) / "Documents" / "ZENIGH Projects").string();
}

} // namespace

std::string EditorServer::ProjectJson() const {
    std::ostringstream out;
    if (!m_project || !m_project->IsOpen()) {
        out << "{\"open\":false,\"projectsDir\":\""
            << JsonEscape(m_options.projectsDir.empty() ? DefaultProjectsRoot() : m_options.projectsDir)
            << "\"}";
        return out.str();
    }
    const ProjectSettings& st = m_project->Settings();
    out << "{\"open\":true,\"name\":\"" << JsonEscape(st.name) << "\","
        << "\"directory\":\"" << JsonEscape(m_project->Directory().string()) << "\","
        << "\"mainScene\":\"" << JsonEscape(st.mainScene) << "\","
        << "\"projectsDir\":\""
        << JsonEscape(m_options.projectsDir.empty() ? DefaultProjectsRoot() : m_options.projectsDir)
        << "\"}";
    return out.str();
}

std::string EditorServer::ProjectsJson() const {
    namespace fs = std::filesystem;
    const std::string root = m_options.projectsDir.empty() ? DefaultProjectsRoot() : m_options.projectsDir;
    std::ostringstream out;
    out << "{\"root\":\"" << JsonEscape(root) << "\",\"projects\":[";
    bool first = true;
    std::error_code ec;
    if (fs::is_directory(root, ec)) {
        std::vector<fs::directory_entry> entries;
        for (const auto& entry : fs::directory_iterator(root, fs::directory_options::skip_permission_denied, ec)) {
            if (entry.is_directory(ec)) entries.push_back(entry);
        }
        std::sort(entries.begin(), entries.end(),
                  [](const fs::directory_entry& a, const fs::directory_entry& b) {
                      return a.path().filename().string() < b.path().filename().string();
                  });
        for (const auto& entry : entries) {
            const fs::path manifest = entry.path() / "project.zenigh";
            if (!fs::exists(manifest, ec)) continue;
            Project probe;
            const bool ok = probe.Open(entry.path());
            if (!first) out << ',';
            first = false;
            out << "{\"name\":\"" << JsonEscape(ok ? probe.Settings().name : entry.path().filename().string())
                << "\",\"directory\":\"" << JsonEscape(entry.path().string()) << "\"}";
        }
    }
    out << "]}";
    return out.str();
}

bool EditorServer::OpenProject(const std::string& directory) {
    if (directory.empty()) return false;
    auto project = std::make_unique<Project>();
    if (!project->Open(directory)) return false;
    m_project = std::move(project);
    LoadProjectScene();
    return true;
}

bool EditorServer::LoadProjectScene() {
    if (!m_project || !m_project->IsOpen()) return false;
    const std::string path = m_project->MainScenePath().string();
    if (!Runtime().LoadScene(path)) return false;
    Runtime().SetScenePath(path);
    return true;
}

std::string EditorServer::SceneJson() const {
    if (!m_runtime) return "{}";
    const GameRuntime& rt = *m_runtime;
    const Scene& scene = rt.GetScene();
    const World& world = scene.GetWorld();

    std::ostringstream out;
    out << "{\"name\":\"" << JsonEscape(scene.Name()) << "\",";
    out << "\"stats\":{\"frames\":" << rt.Stats().frames
        << ",\"seconds\":" << rt.Stats().simulatedSeconds
        << ",\"fragments\":" << rt.Stats().render.fragments
        << ",\"triangles\":" << rt.Stats().render.trianglesDrawn
        << ",\"collisions\":" << rt.Stats().collisionPairs
        << ",\"scripts\":" << rt.Stats().activeScripts
        << ",\"scriptErrors\":" << rt.Stats().scriptErrors
        << ",\"renderMicros\":" << m_lastFrameMs << "},";
    out << "\"entities\":[";
    bool first = true;
    for (const EntityId id : scene.Entities()) {
        const auto* name = world.Get<NameComponent>(id);
        const auto* transform = world.Get<Transform>(id);
        const auto* mesh = world.Get<MeshRendererComponent>(id);
        const auto* light = world.Get<LightComponent>(id);
        const auto* camera = world.Get<CameraComponent>(id);
        const auto* script = world.Get<ScriptComponent>(id);
        const auto* parent = world.Get<ParentComponent>(id);
        const auto* box = world.Get<BoxCollider>(id);
        const auto* sphere = world.Get<SphereCollider>(id);
        const auto* capsule = world.Get<CapsuleCollider>(id);
        const auto* body = world.Get<RigidBody>(id);
        if (!first) out << ',';
        first = false;
        out << "{\"id\":" << (id.index + 1) << ",\"name\":\"" << JsonEscape(name ? name->name : "?") << '"';
        // Un parent mort (entité détruite entre-temps) ne doit pas apparaître :
        // l'interface dessinerait un lien vers rien, ou pire une boucle.
        const bool parentAlive = parent && world.IsAlive(parent->parent);
        if (parentAlive) out << ",\"parent\":" << (parent->parent.index + 1);
        else out << ",\"parent\":0";
        if (transform) {
            out << ",\"position\":[" << transform->position.x << ',' << transform->position.y << ','
                << transform->position.z << ']';
            out << ",\"rotation\":[" << transform->rotation.x << ',' << transform->rotation.y << ','
                << transform->rotation.z << ']';
            out << ",\"scale\":[" << transform->scale.x << ',' << transform->scale.y << ','
                << transform->scale.z << ']';
        }
        if (mesh) {
            out << ",\"mesh\":{\"primitive\":" << static_cast<int>(mesh->primitive)
                << ",\"color\":[" << mesh->material.baseColor.x << ','
                << mesh->material.baseColor.y << ',' << mesh->material.baseColor.z << ']'
                << ",\"roughness\":" << mesh->material.roughness
                << ",\"metallic\":" << mesh->material.metallic
                << ",\"emission\":[" << mesh->material.emission.x << ','
                << mesh->material.emission.y << ',' << mesh->material.emission.z << ']'
                << ",\"texture\":\"" << JsonEscape(mesh->material.texture) << '"'
                << ",\"visible\":" << (mesh->visible ? "true" : "false") << '}';
        }
        if (light) {
            out << ",\"light\":{\"type\":" << static_cast<int>(light->type)
                << ",\"intensity\":" << light->intensity
                << ",\"range\":" << light->range
                << ",\"direction\":[" << light->direction.x << ',' << light->direction.y << ','
                << light->direction.z << ']'
                << ",\"enabled\":" << (light->enabled ? "true" : "false")
                << ",\"color\":[" << light->color.x << ',' << light->color.y << ','
                << light->color.z << "]}";
        }
        if (camera) {
            out << ",\"camera\":{\"active\":" << (camera->active ? "true" : "false")
                << ",\"fov\":" << camera->fovYDegrees << ",\"near\":" << camera->nearZ
                << ",\"far\":" << camera->farZ << '}';
        }
        if (box) {
            out << ",\"box\":{\"halfExtents\":[" << box->halfExtents.x << ','
                << box->halfExtents.y << ',' << box->halfExtents.z << "]"
                << ",\"trigger\":" << (box->isTrigger ? "true" : "false") << '}';
        }
        if (sphere) {
            out << ",\"sphere\":{\"radius\":" << sphere->radius
                << ",\"trigger\":" << (sphere->isTrigger ? "true" : "false") << '}';
        }
        if (capsule) {
            out << ",\"capsule\":{\"halfHeight\":" << capsule->halfHeight
                << ",\"radius\":" << capsule->radius
                << ",\"trigger\":" << (capsule->isTrigger ? "true" : "false") << '}';
        }
        if (body) {
            out << ",\"body\":{\"mass\":" << body->mass
                << ",\"gravity\":" << (body->useGravity ? "true" : "false")
                << ",\"static\":" << (body->isStatic ? "true" : "false")
                << ",\"restitution\":" << body->restitution
                << ",\"friction\":" << body->friction
                << ",\"lockRotation\":" << (body->lockRotation ? "true" : "false") << '}';
        }
        if (script) out << ",\"script\":\"" << JsonEscape(script->scriptPath) << '"';
        out << '}';
    }
    out << "],";
    // Projet ouvert : le navigateur affiche son nom et les fichiers disponibles.
    out << "\"project\":" << (m_project && m_project->IsOpen() ? ProjectJson() : std::string("null"));
    out << ",\"history\":{\"undo\":" << m_undo.size() << ",\"redo\":" << m_redo.size() << "}";
    out << '}';
    return out.str();
}

} // namespace zenigh::editorweb
