#include "EditorServer.h"

#include <algorithm>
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
        Entity e = rt.GetScene().CreateEntity(name.empty() ? "Entité" : name);
        MeshRendererComponent mesh;
        mesh.primitive = static_cast<PrimitiveType>(std::clamp(primitive, 0, 4));
        rt.GetScene().GetWorld().Add(e.Id(), mesh);
        HttpServer::Response r;
        r.body = SceneJson();
        return r;
    });

    // Supprimer : {"id":N}
    route("/api/entity/remove", [this](const std::string&, const std::string& body) {
        GameRuntime& rt = Runtime();
        const int id = std::atoi(JsonNumberField(body, "id", "-1").c_str());
        for (EntityId e : rt.GetScene().Entities()) {
            if (static_cast<int>(e.index) == id) {
                rt.GetScene().DestroyEntity(e);
                break;
            }
        }
        HttpServer::Response r;
        r.body = SceneJson();
        return r;
    });

    // Transform : {"id":N,"x":..,"y":..,"z":..,"rx":..,"ry":..,"rz":..,"sx":..,"sy":..,"sz":..}
    route("/api/entity/transform", [this](const std::string&, const std::string& body) {
        GameRuntime& rt = Runtime();
        const int id = std::atoi(JsonNumberField(body, "id", "-1").c_str());
        for (EntityId e : rt.GetScene().Entities()) {
            if (static_cast<int>(e.index) != id) continue;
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
    route("/api/script/attach", [this](const std::string&, const std::string& body) {
        GameRuntime& rt = Runtime();
        const int id = std::atoi(JsonNumberField(body, "id", "-1").c_str());
        const std::string source = JsonStringField(body, "source");
        HttpServer::Response r;
        for (EntityId e : rt.GetScene().Entities()) {
            if (static_cast<int>(e.index) != id) continue;
            const bool ok = rt.GetScripts().AttachSource(rt.GetScene().GetWorld(), e, source, "editeur.zs");
            r.body = std::string("{\"ok\":") + (ok ? "true" : "false") +
                     ",\"error\":\"" + JsonEscape(ok ? "" : rt.GetScripts().LastError()) + "\"}";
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
        const std::string path = JsonStringField(body, "path");
        const bool ok = !path.empty() && rt.GetScene().Save(path);
        HttpServer::Response r;
        r.body = std::string("{\"ok\":") + (ok ? "true" : "false") + "}";
        return r;
    });
    route("/api/scene/load", [this](const std::string&, const std::string& body) {
        GameRuntime& rt = Runtime();
        const std::string path = JsonStringField(body, "path");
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
        if (!first) out << ',';
        first = false;
        out << "{\"id\":" << id.index << ",\"name\":\"" << JsonEscape(name ? name->name : "?") << '"';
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
                << ",\"visible\":" << (mesh->visible ? "true" : "false") << '}';
        }
        if (light) {
            out << ",\"light\":{\"type\":" << static_cast<int>(light->type)
                << ",\"intensity\":" << light->intensity
                << ",\"color\":[" << light->color.x << ',' << light->color.y << ','
                << light->color.z << "]}";
        }
        if (camera) out << ",\"camera\":{\"active\":" << (camera->active ? "true" : "false") << '}';
        if (script) out << ",\"script\":\"" << JsonEscape(script->scriptPath) << '"';
        out << '}';
    }
    out << "]}";
    return out.str();
}

} // namespace zenigh::editorweb
