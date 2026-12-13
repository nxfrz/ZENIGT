#include "ai/ProjectGenerator.h"
#include <fstream>
#include "core/Engine.h"
#include "core/Logger.h"
#include "scene/Scene.h"

namespace zenigh {

bool ProjectGenerator::IsValidName(const std::string& name) {
    if (name.empty() || name.size() > 64) return false;
    for (unsigned char c : name) {
        const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                        (c >= '0' && c <= '9') || c == '_' || c == '-' || c == ' ';
        if (!ok) return false;
    }
    return true;
}

bool ProjectGenerator::Generate(const std::filesystem::path& dir, const std::string& name) {
    namespace fs = std::filesystem;
    if (!IsValidName(name)) { Logger::Error("ProjectGenerator : nom de projet invalide"); return false; }
    std::error_code ec;
    const fs::path projectFile = dir / "project.zenigh";
    if (fs::exists(projectFile, ec)) { Logger::Error("ProjectGenerator : le projet existe déjà"); return false; }
    for (const char* sub : {"Scenes", "Scripts", "Assets"}) {
        fs::create_directories(dir / sub, ec);
        if (ec) { Logger::Error("ProjectGenerator : création de dossier impossible"); return false; }
    }
    Scene scene("Main");
    scene.CreateEntity("Camera");
    if (!scene.Save((dir / "Scenes" / "Main.zscene").string())) return false;

    std::ofstream out(projectFile, std::ios::trunc);
    if (!out) return false;
    out << "format=1\n"
        << "name=" << name << "\n"
        << "engine_version=" << Engine::Version() << "\n"
        << "mode=beginner\n"
        << "main_scene=Scenes/Main.zscene\n";
    out.flush();
    return static_cast<bool>(out);
}

} // namespace zenigh
