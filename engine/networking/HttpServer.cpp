#include "networking/HttpServer.h"

#ifdef _WIN32
// Winsock2 doit précéder windows.h, sinon les types entrent en conflit.
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>

#include "core/Logger.h"

namespace zenigh {

namespace {

// Petite couche de portabilité : les sockets Windows diffèrent des sockets
// POSIX à trois égards — la valeur d'échec (INVALID_SOCKET), la fermeture
// (closesocket) et l'initialisation de la bibliothèque (WSAStartup).
#ifdef _WIN32
using SocketT = SOCKET;
using SocketLength = int;                          // socklen_t n'est pas garanti
constexpr SocketT kInvalidSocket = INVALID_SOCKET;
constexpr int kSendFlags = 0;                      // pas de SIGPIPE sous Windows
inline int CloseSocket(SocketT s) { return ::closesocket(s); }
inline void ShutdownSocket(SocketT s) { ::shutdown(s, SD_BOTH); }
inline std::string LastSocketError() {
    return "code WSA " + std::to_string(static_cast<int>(::WSAGetLastError()));
}
// WSAStartup doit être appelé une fois par processus et WSAFinish au démontage.
inline void EnsureSockets() {
    struct Guard {
        WSADATA data{};
        Guard() { ::WSAStartup(MAKEWORD(2, 2), &data); }
        ~Guard() { ::WSACleanup(); }
    };
    static Guard guard;
    (void)guard;
}
#else
using SocketT = int;
using SocketLength = socklen_t;
constexpr SocketT kInvalidSocket = -1;
#ifdef MSG_NOSIGNAL
constexpr int kSendFlags = MSG_NOSIGNAL;
#else
constexpr int kSendFlags = 0;
#endif
inline int CloseSocket(SocketT s) { return ::close(s); }
inline void ShutdownSocket(SocketT s) { ::shutdown(s, SHUT_RDWR); }
inline std::string LastSocketError() { return std::strerror(errno); }
inline void EnsureSockets() {}
#endif

const char* StatusText(int status) {
    switch (status) {
        case 200: return "OK";
        case 201: return "Created";
        case 204: return "No Content";
        case 400: return "Bad Request";
        case 404: return "Not Found";
        case 405: return "Method Not Allowed";
        case 500: return "Internal Server Error";
        default: return "OK";
    }
}

const char* MimeFor(const std::string& path) {
    auto ends = [&path](const char* ext) {
        const std::size_t n = std::strlen(ext);
        return path.size() >= n && path.compare(path.size() - n, n, ext) == 0;
    };
    if (ends(".html")) return "text/html; charset=utf-8";
    if (ends(".css")) return "text/css; charset=utf-8";
    if (ends(".js")) return "application/javascript; charset=utf-8";
    if (ends(".json")) return "application/json";
    if (ends(".png")) return "image/png";
    if (ends(".svg")) return "image/svg+xml";
    if (ends(".ico")) return "image/x-icon";
    return "text/plain; charset=utf-8";
}

} // namespace

// --- extraction JSON très simple (les commandes sont de forme fixe) --------
// Les corps de l'API sont de forme fixe ; ces deux fonctions suffisent et
// évitent d'embarquer un parseur JSON complet. Les séquences d'échappement
// (\", \\, \n, \t, \r) sont décodées : sans cela, un chemin Windows reçu du
// navigateur (« C:\\Jeux\\MonJeu ») serait tronqué à chaque antislash.
std::string JsonNumberField(const std::string& body, const std::string& key, const std::string& fallback) {
    const std::string needle = "\"" + key + "\"";
    const std::size_t k = body.find(needle);
    if (k == std::string::npos) return fallback;
    const std::size_t colon = body.find(':', k + needle.size());
    if (colon == std::string::npos) return fallback;
    std::size_t i = colon + 1;
    while (i < body.size() && std::isspace(static_cast<unsigned char>(body[i]))) ++i;
    std::size_t j = i;
    while (j < body.size() && (std::isdigit(static_cast<unsigned char>(body[j])) ||
                               body[j] == '-' || body[j] == '+' || body[j] == '.' ||
                               body[j] == 'e' || body[j] == 'E'))
        ++j;
    return j > i ? body.substr(i, j - i) : fallback;
}

std::string JsonStringField(const std::string& body, const std::string& key) {
    const std::string needle = "\"" + key + "\"";
    const std::size_t k = body.find(needle);
    if (k == std::string::npos) return {};
    const std::size_t colon = body.find(':', k + needle.size());
    if (colon == std::string::npos) return {};
    const std::size_t open = body.find('"', colon);
    if (open == std::string::npos) return {};
    std::string out;
    for (std::size_t i = open + 1; i < body.size(); ++i) {
        if (body[i] == '\\' && i + 1 < body.size()) {
            const char e = body[++i];
            out += e == 'n' ? '\n' : e == 't' ? '\t' : e == 'r' ? '\r' : e;
            continue;
        }
        if (body[i] == '"') return out;
        out += body[i];
    }
    return {};
}

std::string JsonEscape(const std::string& value) {
    std::string out;
    out.reserve(value.size() + 8);
    for (const char c : value) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (static_cast<unsigned char>(c) < 0x20) {
                    char buf[8];
                    std::snprintf(buf, sizeof(buf), "\\u%04x", static_cast<unsigned char>(c));
                    out += buf;
                } else {
                    out += c;
                }
        }
    }
    return out;
}

HttpServer::~HttpServer() { Stop(); }

void HttpServer::Route(const std::string& path, Handler handler) {
    for (RouteEntry& r : m_routes) {
        if (r.path == path) { r.handler = std::move(handler); return; }
    }
    m_routes.push_back({path, std::move(handler)});
}

HttpServer::Response HttpServer::Dispatch(const std::string& method, const std::string& path,
                                          const std::string& body) {
    ++m_requests;
    // Les routes acceptent un suffixe de requête : on le retire.
    std::string clean = path;
    const std::size_t q = clean.find('?');
    if (q != std::string::npos) clean = clean.substr(0, q);

    for (RouteEntry& r : m_routes) {
        if (r.path == clean) {
            try {
                return r.handler(method, body);
            } catch (const std::exception& e) {
                Response err;
                err.status = 500;
                err.body = std::string("{\"error\":\"") + JsonEscape(e.what()) + "\"}";
                return err;
            }
        }
    }
    // Fichiers statiques
    if (method == "GET" && !m_staticDir.empty()) {
        const std::string file = ResolveStatic(clean);
        if (!file.empty()) {
            std::ifstream in(file, std::ios::binary);
            if (in) {
                std::stringstream ss;
                ss << in.rdbuf();
                Response ok;
                ok.status = 200;
                ok.contentType = MimeFor(file);
                ok.body = ss.str();
                return ok;
            }
        }
    }
    Response notFound;
    notFound.status = 404;
    notFound.body = "{\"error\":\"route inconnue\"}";
    return notFound;
}

std::string HttpServer::ResolveStatic(const std::string& urlPath) const {
    std::string rel = urlPath == "/" ? "/index.html" : urlPath;
    // Interdit toute remontée de répertoire.
    if (rel.find("..") != std::string::npos) return {};
    if (!rel.empty() && rel[0] == '/') rel.erase(0, 1);
    std::string dir = m_staticDir;
    if (!dir.empty() && dir.back() != '/') dir += '/';
    return dir + rel;
}

std::uint16_t HttpServer::Start(const std::string& bindAddress, std::uint16_t port) {
    if (m_running) return m_port;
    EnsureSockets();

    const SocketT fd = ::socket(AF_INET, SOCK_STREAM, 0);
    if (fd == kInvalidSocket) {
        Logger::Error("HttpServer : socket() a échoué (" + LastSocketError() + ")");
        return 0;
    }
    int yes = 1;
    ::setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&yes),
                 static_cast<SocketLength>(sizeof(yes)));

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    if (::inet_pton(AF_INET, bindAddress.c_str(), &addr.sin_addr) != 1) {
        addr.sin_addr.s_addr = htonl(INADDR_ANY);
    }
    if (::bind(fd, reinterpret_cast<sockaddr*>(&addr), static_cast<SocketLength>(sizeof(addr))) != 0) {
        Logger::Error("HttpServer : bind() a échoué (" + LastSocketError() + ")");
        CloseSocket(fd);
        return 0;
    }
    if (::listen(fd, 32) != 0) {
        Logger::Error("HttpServer : listen() a échoué (" + LastSocketError() + ")");
        CloseSocket(fd);
        return 0;
    }

    sockaddr_in bound{};
    SocketLength len = static_cast<SocketLength>(sizeof(bound));
    if (::getsockname(fd, reinterpret_cast<sockaddr*>(&bound), &len) == 0) {
        m_port = ntohs(bound.sin_port);
    } else {
        m_port = port;
    }
    m_listenFd = static_cast<std::intptr_t>(fd);
    m_running = true;
    m_thread = std::thread([this] { AcceptLoop(); });
    Logger::Info("HttpServer : écoute sur le port " + std::to_string(m_port));
    return m_port;
}

void HttpServer::Stop() {
    if (!m_running) return;
    m_running = false;
    if (m_listenFd != -1) {
        const SocketT fd = static_cast<SocketT>(m_listenFd);
        // Réveille accept() bloqué, puis ferme la socket.
        ShutdownSocket(fd);
        CloseSocket(fd);
        m_listenFd = -1;
    }
    if (m_thread.joinable()) m_thread.join();
}

void HttpServer::AcceptLoop() {
    while (m_running) {
        sockaddr_in client{};
        SocketLength len = static_cast<SocketLength>(sizeof(client));
        const SocketT clientFd =
            ::accept(static_cast<SocketT>(m_listenFd), reinterpret_cast<sockaddr*>(&client), &len);
        if (clientFd == kInvalidSocket) {
            if (!m_running) break;
            continue;
        }
        HandleConnection(static_cast<std::intptr_t>(clientFd));
        CloseSocket(clientFd);
    }
}

void HttpServer::HandleConnection(std::intptr_t fdRaw) {
    const SocketT fd = static_cast<SocketT>(fdRaw);
    // Lecture de la requête (en-têtes + corps éventuel).
    std::string buffer;
    char chunk[4096];
    std::size_t headerEnd = std::string::npos;
    std::size_t contentLength = 0;
    for (;;) {
        const int n = ::recv(fd, chunk, static_cast<int>(sizeof(chunk)), 0);
        if (n <= 0) return;
        buffer.append(chunk, static_cast<std::size_t>(n));
        headerEnd = buffer.find("\r\n\r\n");
        if (headerEnd != std::string::npos) {
            const std::string headers = buffer.substr(0, headerEnd);
            const std::size_t cl = headers.find("Content-Length:");
            if (cl != std::string::npos) {
                contentLength = static_cast<std::size_t>(std::atoi(headers.c_str() + cl + 15));
            }
            if (buffer.size() >= headerEnd + 4 + contentLength) break;
        }
        if (buffer.size() > 1u << 20) return;              // garde-fou 1 Mo
    }

    const std::size_t firstSpace = buffer.find(' ');
    const std::size_t secondSpace = buffer.find(' ', firstSpace + 1);
    if (firstSpace == std::string::npos || secondSpace == std::string::npos) return;
    const std::string method = buffer.substr(0, firstSpace);
    const std::string path = buffer.substr(firstSpace + 1, secondSpace - firstSpace - 1);
    const std::string body = headerEnd != std::string::npos
                                 ? buffer.substr(headerEnd + 4, contentLength)
                                 : std::string();

    const Response response = Dispatch(method, path, body);

    std::ostringstream out;
    out << "HTTP/1.1 " << response.status << ' ' << StatusText(response.status) << "\r\n"
        << "Content-Type: " << response.contentType << "\r\n"
        << "Content-Length: " << response.body.size() << "\r\n"
        // L'éditeur est servi sur un autre port que le backend : CORS ouvert
        // en local uniquement (le serveur n'écoute que sur la boucle locale).
        << "Access-Control-Allow-Origin: *\r\n"
        << "Access-Control-Allow-Headers: Content-Type\r\n"
        << "Access-Control-Allow-Methods: GET, POST, OPTIONS\r\n"
        << "Cache-Control: no-store\r\n"
        << "Connection: close\r\n\r\n";
    const std::string head = out.str();
    // Une connexion coupée par le navigateur ne doit pas lever SIGPIPE (POSIX)
    // ni terminer le thread : l'erreur est simplement ignorée.
    ::send(fd, head.data(), static_cast<int>(head.size()), kSendFlags);
    if (!response.body.empty()) {
        ::send(fd, response.body.data(), static_cast<int>(response.body.size()), kSendFlags);
    }
}


} // namespace zenigh
