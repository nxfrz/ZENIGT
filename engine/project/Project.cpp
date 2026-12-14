#include "project/Project.h"
#include <fstream>
#include <sstream>
#include "core/Logger.h"
#include "physics/Collider.h"
#include "physics/RigidBody.h"
#include "scene/Component.h"
#include "scene/Scene.h"

namespace zenigh {

namespace {
bool ParseInt(const std::string& s, int& out) {
    try {
        std::size_t pos = 0;
        out = std::stoi(s, &pos);
        return pos == s.size();
    } catch (...) {
        return false;
    }
}
bool ParseBool(const std::string& s, bool& out) {
    if (s == "1" || s == "true") { out = true; return true; }
    if (s == "0" || s == "false") { out = false; return true; }
    return false;
}
} // namespace

std::string Project::Serialize(const ProjectSettings& s) {
    std::ostringstream out;
    out << "format=2\n"
        << "name=" << s.name << '\n'
        << "engine_version=" << s.engineVersion << '\n'
        << "main_scene=" << s.mainScene << '\n'
        << "renderer=" << s.renderer << '\n'
        << "window=" << s.windowWidth << 'x' << s.windowHeight << '\n'
        << "vsync=" << (s.vsync ? 1 : 0) << '\n'
        << "gravity=" << s.gravityY << '\n'
        << "target_fps=" << s.targetFps << '\n';
    return out.str();
}

bool Project::Parse(const std::string& content, ProjectSettings& out) {
    std::istringstream in(content);
    std::string line;
    bool sawFormat = false;
    int format = 0;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty() || line[0] == '#') continue;
        const std::size_t eq = line.find('=');
        if (eq == std::string::npos) return false;
        const std::string key = line.substr(0, eq);
        const std::string value = line.substr(eq + 1);
        if (key == "format") {
            if (!ParseInt(value, format) || format < 1 || format > 2) return false;
            sawFormat = true;
        } else if (key == "name") {
            out.name = value;
        } else if (key == "engine_version") {
            out.engineVersion = value;
        } else if (key == "main_scene") {
            out.mainScene = value;
        } else if (key == "renderer") {
            out.renderer = value;
        } else if (key == "window") {
            const std::size_t x = value.find('x');
            if (x == std::string::npos) return false;
            int w = 0, h = 0;
            if (!ParseInt(value.substr(0, x), w) || !ParseInt(value.substr(x + 1), h) || w <= 0 ||
                h <= 0 || w > 16384 || h > 16384)
                return false;
            out.windowWidth = w;
            out.windowHeight = h;
        } else if (key == "vsync") {
            if (!ParseBool(value, out.vsync)) return false;
        } else if (key == "gravity") {
            try {
                std::size_t pos = 0;
                out.gravityY = std::stof(value, &pos);
                if (pos != value.size()) return false;
            } catch (...) {
                return false;
            }
        } else if (key == "target_fps") {
            if (!ParseInt(value, out.targetFps) || out.targetFps < 0 || out.targetFps > 1000) return false;
        }
        // Clés inconnues : ignorées (compatibilité ascendante).
    }
    return sawFormat;
}

bool Project::IsValidName(const std::string& name) {
    if (name.empty() || name.size() > 64) return false;
    for (unsigned char c : name) {
        const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
                        c == '_' || c == '-' || c == ' ';
        if (!ok) return false;
    }
    return true;
}

bool Project::Open(const std::filesystem::path& directory) {
    const auto file = directory / "project.zenigh";
    std::ifstream in(file, std::ios::binary);
    if (!in) {
        Logger::Error("Project::Open : project.zenigh introuvable dans " + directory.string());
        return false;
    }
    std::ostringstream buffer;
    buffer << in.rdbuf();
    ProjectSettings settings;
    if (!Parse(buffer.str(), settings)) {
        Logger::Error("Project::Open : format de projet invalide");
        return false;
    }
    // main_scene doit rester relatif et sans « .. » (sécurité des chemins).
    if (!settings.mainScene.empty() &&
        (settings.mainScene.find("..") != std::string::npos ||
         (!settings.mainScene.empty() && (settings.mainScene[0] == '/' || settings.mainScene[0] == '\\')))) {
        Logger::Error("Project::Open : chemin de scène refusé");
        return false;
    }
    m_directory = directory;
    m_settings = settings;
    m_open = true;
    return true;
}

bool Project::Create(const std::filesystem::path& directory, const std::string& name) {
    namespace fs = std::filesystem;
    if (!IsValidName(name)) {
        Logger::Error("Project::Create : nom de projet invalide");
        return false;
    }
    std::error_code ec;
    const fs::path file = directory / "project.zenigh";
    if (fs::exists(file, ec)) {
        Logger::Error("Project::Create : le projet existe déjà");
        return false;
    }
    for (const char* sub : {"Scenes", "Scripts", "Assets"}) {
        fs::create_directories(directory / sub, ec);
        if (ec) {
            Logger::Error("Project::Create : création de dossier impossible");
            return false;
        }
    }
    // Scène de démarrage : sol, cube, lumière et caméra prêts à jouer.
    Scene scene("Main");
    auto camera = scene.CreateEntity("Camera");
    camera.GetTransform()->position = {6.0f, 4.0f, 8.0f};
    camera.GetTransform()->rotation = {-18.0f, 36.0f, 0.0f};
    scene.GetWorld().Add(camera.Id(), CameraComponent{});

    auto sun = scene.CreateEntity("Soleil");
    LightComponent light;
    light.type = LightType::Directional;
    light.direction = {-0.35f, -1.0f, -0.45f};
    light.intensity = 1.1f;
    scene.GetWorld().Add(sun.Id(), light);

    auto ground = scene.CreateEntity("Sol");
    ground.GetTransform()->position = {0.0f, -0.5f, 0.0f};
    ground.GetTransform()->scale = {24.0f, 1.0f, 24.0f};
    MeshRendererComponent groundMesh;
    groundMesh.primitive = PrimitiveType::Cube;
    groundMesh.material.baseColor = {0.22f, 0.26f, 0.24f};
    groundMesh.material.roughness = 0.95f;
    scene.GetWorld().Add(ground.Id(), groundMesh);
    scene.GetWorld().Add(ground.Id(), BoxCollider{{0.5f, 0.5f, 0.5f}});
    RigidBody groundBody;
    groundBody.isStatic = true;
    scene.GetWorld().Add(ground.Id(), groundBody);

    auto cube = scene.CreateEntity("Cube");
    cube.GetTransform()->position = {0.0f, 1.0f, 0.0f};
    MeshRendererComponent cubeMesh;
    cubeMesh.primitive = PrimitiveType::Cube;
    cubeMesh.material.baseColor = {0.85f, 0.42f, 0.25f};
    scene.GetWorld().Add(cube.Id(), cubeMesh);
    scene.GetWorld().Add(cube.Id(), BoxCollider{});
    scene.GetWorld().Add(cube.Id(), RigidBody{});

    if (!scene.Save((directory / "Scenes" / "Main.zscene").string())) return false;

    ProjectSettings settings;
    settings.name = name;
    settings.mainScene = "Scenes/Main.zscene";
    std::ofstream out(file, std::ios::trunc);
    if (!out) return false;
    out << Serialize(settings);
    out.flush();
    if (!out) return false;

    m_directory = directory;
    m_settings = settings;
    m_open = true;
    Logger::Info("Projet créé : " + name + " dans " + directory.string());
    return true;
}

bool Project::Save() const {
    if (!m_open) return false;
    std::ofstream out(m_directory / "project.zenigh", std::ios::trunc);
    if (!out) return false;
    out << Serialize(m_settings);
    out.flush();
    return static_cast<bool>(out);
}

} // namespace zenigh
