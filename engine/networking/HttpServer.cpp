#include "networking/HttpServer.h"

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <cstring>
#include <fstream>
#include <sstream>

#include "core/Logger.h"

namespace zenigh {

namespace {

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
    const int fd = ::socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) {
        Logger::Error("HttpServer : socket() a échoué");
        return 0;
    }
    int yes = 1;
    ::setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(yes));

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    if (::inet_pton(AF_INET, bindAddress.c_str(), &addr.sin_addr) != 1) {
        addr.sin_addr.s_addr = INADDR_ANY;
    }
    if (::bind(fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0) {
        Logger::Error(std::string("HttpServer : bind() a échoué : ") + std::strerror(errno));
        ::close(fd);
        return 0;
    }
    if (::listen(fd, 32) != 0) {
        Logger::Error(std::string("HttpServer : listen() a échoué : ") + std::strerror(errno));
        ::close(fd);
        return 0;
    }
    sockaddr_in bound{};
    socklen_t len = sizeof(bound);
    ::getsockname(fd, reinterpret_cast<sockaddr*>(&bound), &len);
    m_port = ntohs(bound.sin_port);
    m_listenFd = fd;
    m_running = true;
    m_thread = std::thread([this] { AcceptLoop(); });
    Logger::Info("HttpServer : écoute sur le port " + std::to_string(m_port));
    return m_port;
}

void HttpServer::Stop() {
    if (!m_running) return;
    m_running = false;
    if (m_listenFd >= 0) {
        ::shutdown(m_listenFd, SHUT_RDWR);
        ::close(m_listenFd);
        m_listenFd = -1;
    }
    if (m_thread.joinable()) m_thread.join();
}

void HttpServer::AcceptLoop() {
    while (m_running) {
        sockaddr_in client{};
        socklen_t len = sizeof(client);
        const int clientFd = ::accept(m_listenFd, reinterpret_cast<sockaddr*>(&client), &len);
        if (clientFd < 0) {
            if (!m_running) break;
            continue;
        }
        HandleConnection(clientFd);
        ::close(clientFd);
    }
}

void HttpServer::HandleConnection(int fd) {
    // Lecture de la requête (en-têtes + corps éventuel).
    std::string buffer;
    char chunk[4096];
    std::size_t headerEnd = std::string::npos;
    std::size_t contentLength = 0;
    for (;;) {
        const ssize_t n = ::recv(fd, chunk, sizeof(chunk), 0);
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
    ::send(fd, head.data(), head.size(), MSG_NOSIGNAL);
    if (!response.body.empty()) ::send(fd, response.body.data(), response.body.size(), MSG_NOSIGNAL);
}

} // namespace zenigh
