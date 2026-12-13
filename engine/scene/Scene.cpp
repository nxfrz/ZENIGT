#include "scene/Scene.h"
#include <algorithm>
#include <fstream>
#include <iomanip>
#include <sstream>
#include "core/Logger.h"

namespace zenigh {
namespace {

constexpr const char* kMagic = "ZENIGH_SCENE";
constexpr int kFormatVersion = 1;

std::string Sanitize(std::string s) {
    for (char& c : s) if (c == '\t' || c == '\n' || c == '\r') c = ' ';
    return s;
}

std::vector<std::string> Split(const std::string& s, char sep) {
    std::vector<std::string> out;
    std::string cur;
    for (char c : s) {
        if (c == sep) { out.push_back(cur); cur.clear(); }
        else cur.push_back(c);
    }
    out.push_back(cur);
    return out;
}

bool ParseFloat(const std::string& s, float& out) {
    try {
        std::size_t pos = 0;
        out = std::stof(s, &pos);
        return pos == s.size();
    } catch (...) { return false; }
}

struct Parsed { std::string name; Transform t; };

} // namespace

Entity Scene::CreateEntity(const std::string& name) {
    EntityId id = m_world.CreateEntity();
    m_world.Add(id, NameComponent{name});
    m_world.Add(id, Transform{});
    m_order.push_back(id);
    return Entity(this, id);
}

bool Scene::DestroyEntity(EntityId id) {
    if (!m_world.DestroyEntity(id)) return false;
    m_order.erase(std::remove(m_order.begin(), m_order.end(), id), m_order.end());
    return true;
}

Entity Scene::Find(const std::string& name) {
    for (EntityId id : m_order) {
        auto* n = m_world.Get<NameComponent>(id);
        if (n && n->name == name) return Entity(this, id);
    }
    return Entity();
}

void Scene::Clear() {
    for (EntityId id : std::vector<EntityId>(m_order)) m_world.DestroyEntity(id);
    m_order.clear();
}

bool Scene::Save(const std::string& path) const {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) { Logger::Error("Scene::Save : impossible d'écrire " + path); return false; }
    auto& world = const_cast<World&>(m_world);
    out << std::setprecision(9);
    out << kMagic << '\t' << kFormatVersion << '\t' << Sanitize(m_name) << '\n';
    for (EntityId id : m_order) {
        auto* n = world.Get<NameComponent>(id);
        auto* t = world.Get<Transform>(id);
        if (!n || !t) continue;
        out << "E\t" << Sanitize(n->name) << '\t'
            << t->position.x << '\t' << t->position.y << '\t' << t->position.z << '\t'
            << t->rotation.x << '\t' << t->rotation.y << '\t' << t->rotation.z << '\t'
            << t->scale.x << '\t' << t->scale.y << '\t' << t->scale.z << '\n';
    }
    out.flush();
    return static_cast<bool>(out);
}

bool Scene::Load(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) { Logger::Error("Scene::Load : fichier introuvable " + path); return false; }

    std::string line;
    if (!std::getline(in, line)) return false;
    if (!line.empty() && line.back() == '\r') line.pop_back();
    auto head = Split(line, '\t');
    if (head.size() != 3 || head[0] != kMagic || head[1] != std::to_string(kFormatVersion)) {
        Logger::Error("Scene::Load : en-tête ou version invalide");
        return false;
    }
    const std::string sceneName = head[2];

    std::vector<Parsed> parsed;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty()) continue;
        auto f = Split(line, '\t');
        if (f.size() != 11 || f[0] != "E") {
            Logger::Error("Scene::Load : ligne invalide");
            return false;
        }
        Parsed p;
        p.name = f[1];
        float v[9];
        for (int i = 0; i < 9; ++i)
            if (!ParseFloat(f[2 + i], v[i])) { Logger::Error("Scene::Load : nombre invalide"); return false; }
        p.t.position = {v[0], v[1], v[2]};
        p.t.rotation = {v[3], v[4], v[5]};
        p.t.scale    = {v[6], v[7], v[8]};
        parsed.push_back(std::move(p));
    }

    Clear();
    m_name = sceneName;
    for (auto& p : parsed) {
        Entity e = CreateEntity(p.name);
        *e.GetTransform() = p.t;
    }
    return true;
}

} // namespace zenigh
