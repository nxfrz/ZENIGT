#include "scene/Scene.h"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <unordered_map>
#include "core/Logger.h"
#include "physics/Collider.h"
#include "physics/RigidBody.h"
#include "audio/AudioSource.h"
#include "animation/AnimatorComponent.h"
#include "scripting/ScriptComponent.h"

namespace zenigh {
namespace {

constexpr const char* kMagic = "ZENIGH_SCENE";

std::string Sanitize(std::string s) {
    for (char& c : s)
        if (c == '\t' || c == '\n' || c == '\r') c = ' ';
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

// Analyse de flottants indépendante de la locale (celle de la machine peut
// utiliser la virgule décimale : std::stof échouerait).
bool ParseFloat(const std::string& s, float& out) {
    if (s.empty()) return false;
    const char* begin = s.c_str();
    char* end = nullptr;
    out = std::strtof(begin, &end);
    return end == begin + s.size() && end != begin;
}

bool ParseInt(const std::string& s, int& out) {
    if (s.empty()) return false;
    const char* begin = s.c_str();
    char* end = nullptr;
    const long v = std::strtol(begin, &end, 10);
    if (end != begin + s.size() || end == begin) return false;
    out = static_cast<int>(v);
    return true;
}

bool ParseBool(const std::string& s, bool& out) {
    if (s == "0" || s == "false") { out = false; return true; }
    if (s == "1" || s == "true") { out = true; return true; }
    return false;
}

std::string BoolStr(bool v) { return v ? "1" : "0"; }

struct RawEntity {
    int id = 0;
    std::string name;
    int parent = 0;
    Transform transform;
};

struct RawMesh {
    int id = 0;
    PrimitiveType primitive = PrimitiveType::Cube;
    Material material{};
    bool visible = true;
    std::string meshPath;
};

bool ParseVec3(const std::string& a, const std::string& b, const std::string& c, Vec3& out) {
    return ParseFloat(a, out.x) && ParseFloat(b, out.y) && ParseFloat(c, out.z);
}

} // namespace

// ---------------------------------------------------------------------------
// Création / destruction
// ---------------------------------------------------------------------------
Entity Scene::CreateEntityInternal(const std::string& name) {
    const EntityId id = m_world.CreateEntity();
    m_world.Add(id, NameComponent{name});
    m_world.Add(id, Transform{});
    m_order.push_back(id);
    return Entity(this, &m_world, id);
}

Entity Scene::CreateEntity(const std::string& name, EntityId parent) {
    Entity e = CreateEntityInternal(name);
    if (!parent.IsNull()) Hierarchy::SetParent(m_world, e.Id(), parent);
    return e;
}

bool Scene::DestroyEntity(EntityId id) {
    if (!m_world.IsAlive(id)) return false;
    // Détruit les descendants d'abord (copie car DestroyEntity modifie la liste).
    std::vector<EntityId> toKill;
    std::vector<EntityId> stack{id};
    while (!stack.empty()) {
        const EntityId cur = stack.back();
        stack.pop_back();
        toKill.push_back(cur);
        if (const auto* kids = Hierarchy::ChildrenOf(m_world, cur))
            for (EntityId c : *kids) stack.push_back(c);
    }
    // Détache du parent avant destruction.
    const EntityId parent = Hierarchy::ParentOf(m_world, id);
    if (!parent.IsNull()) {
        if (auto* siblings = m_world.Get<ChildrenComponent>(parent)) {
            auto& list = siblings->children;
            list.erase(std::remove(list.begin(), list.end(), id), list.end());
        }
    }
    for (EntityId kill : toKill) {
        m_world.DestroyEntity(kill);
        m_order.erase(std::remove(m_order.begin(), m_order.end(), kill), m_order.end());
    }
    return true;
}

Entity Scene::Find(const std::string& name) {
    for (EntityId id : m_order) {
        const auto* n = m_world.Get<NameComponent>(id);
        if (n && n->name == name) return Entity(this, &m_world, id);
    }
    return Entity();
}

void Scene::Clear() {
    m_world.Clear();
    m_order.clear();
}

void Scene::RebuildOrder() {
    // Conserve l'ordre existant pour les identifiants vivants, ajoute les autres.
    std::vector<EntityId> rebuilt;
    rebuilt.reserve(m_order.size());
    for (EntityId id : m_order)
        if (m_world.IsAlive(id)) rebuilt.push_back(id);
    m_order = std::move(rebuilt);
}

Entity Scene::Instantiate(const Entity& source, EntityId parent) {
    if (!source.IsValid()) return Entity();
    Entity clone = CreateEntity(source.Name() + " (copie)", parent);

    if (const Transform* t = source.Get<Transform>()) *clone.GetTransform() = *t;
    if (const auto* m = source.Get<MeshRendererComponent>()) clone.Add(*m);
    if (const auto* l = source.Get<LightComponent>()) clone.Add(*l);
    if (const auto* c = source.Get<CameraComponent>()) clone.Add(*c);
    if (const auto* b = source.Get<BoxCollider>()) clone.Add(*b);
    if (const auto* s = source.Get<SphereCollider>()) clone.Add(*s);
    if (const auto* r = source.Get<RigidBody>()) clone.Add(*r);
    if (const auto* sc = source.Get<ScriptComponent>()) clone.Add(*sc);
    if (const auto* a = source.Get<AudioSource>()) clone.Add(*a);
    if (const auto* an = source.Get<AnimatorComponent>()) clone.Add(*an);

    for (const Entity& child : source.Children()) Instantiate(child, clone.Id());
    return clone;
}

// ---------------------------------------------------------------------------
// Sauvegarde
// ---------------------------------------------------------------------------
bool Scene::Save(const std::string& path) const {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) {
        Logger::Error("Scene::Save : impossible d'écrire " + path);
        return false;
    }
    out << std::setprecision(9);
    out << kMagic << '\t' << kFormatVersion << '\t' << Sanitize(m_name) << '\n';

    // Identifiants stables de sauvegarde : 1, 2, 3... dans l'ordre de création.
    std::unordered_map<std::uint64_t, int> ids;
    ids.reserve(m_order.size());
    int next = 1;
    for (EntityId id : m_order) ids.emplace(id.Key(), next++);

    for (EntityId id : m_order) {
        const auto* n = m_world.Get<NameComponent>(id);
        const auto* t = m_world.Get<Transform>(id);
        if (!n || !t) continue;
        const int saveId = ids[id.Key()];
        int parent = 0;
        if (const auto* pc = m_world.Get<ParentComponent>(id)) {
            auto it = ids.find(pc->parent.Key());
            if (it != ids.end()) parent = it->second;
        }
        out << "E\t" << saveId << '\t' << Sanitize(n->name) << '\t' << parent << '\t'
            << t->position.x << '\t' << t->position.y << '\t' << t->position.z << '\t'
            << t->rotation.x << '\t' << t->rotation.y << '\t' << t->rotation.z << '\t'
            << t->scale.x << '\t' << t->scale.y << '\t' << t->scale.z << '\n';
    }

    for (EntityId id : m_order) {
        const int saveId = ids[id.Key()];
        if (const auto* m = m_world.Get<MeshRendererComponent>(id)) {
            out << "M\t" << saveId << '\t' << static_cast<int>(m->primitive) << '\t'
                << m->material.baseColor.x << '\t' << m->material.baseColor.y << '\t'
                << m->material.baseColor.z << '\t' << m->material.roughness << '\t'
                << m->material.metallic << '\t' << m->material.emission.x << '\t'
                << m->material.emission.y << '\t' << m->material.emission.z << '\t'
                << BoolStr(m->visible) << '\t' << Sanitize(m->meshPath) << '\t'
                << Sanitize(m->material.texture) << '\n';
        }
        if (const auto* l = m_world.Get<LightComponent>(id)) {
            out << "L\t" << saveId << '\t' << static_cast<int>(l->type) << '\t'
                << l->color.x << '\t' << l->color.y << '\t' << l->color.z << '\t'
                << l->intensity << '\t' << l->direction.x << '\t' << l->direction.y << '\t'
                << l->direction.z << '\t' << l->range << '\t' << BoolStr(l->enabled) << '\n';
        }
        if (const auto* c = m_world.Get<CameraComponent>(id)) {
            out << "C\t" << saveId << '\t' << c->fovYDegrees << '\t' << c->nearZ << '\t'
                << c->farZ << '\t' << BoolStr(c->active) << '\n';
        }
        if (const auto* b = m_world.Get<BoxCollider>(id)) {
            out << "B\t" << saveId << '\t' << b->halfExtents.x << '\t' << b->halfExtents.y << '\t'
                << b->halfExtents.z << '\t' << BoolStr(b->isTrigger) << '\n';
        }
        if (const auto* s = m_world.Get<SphereCollider>(id)) {
            out << "S\t" << saveId << '\t' << s->radius << '\t' << BoolStr(s->isTrigger) << '\n';
        }
        if (const auto* r = m_world.Get<RigidBody>(id)) {
            out << "R\t" << saveId << '\t' << r->velocity.x << '\t' << r->velocity.y << '\t'
                << r->velocity.z << '\t' << r->mass << '\t' << BoolStr(r->useGravity) << '\t'
                << BoolStr(r->isStatic) << '\t' << r->restitution << '\t' << r->friction << '\t'
                << r->linearDamping << '\n';
        }
        if (const auto* sc = m_world.Get<ScriptComponent>(id)) {
            out << "P\t" << saveId << '\t' << Sanitize(sc->scriptPath) << '\t'
                << Sanitize(sc->className) << '\n';
        }
        if (const auto* a = m_world.Get<AudioSource>(id)) {
            out << "A\t" << saveId << '\t' << Sanitize(a->clip) << '\t' << a->volume << '\t'
                << BoolStr(a->loop) << '\t' << BoolStr(a->playOnStart) << '\n';
        }
    }

    out.flush();
    if (!out) {
        Logger::Error("Scene::Save : écriture incomplète " + path);
        return false;
    }
    Logger::Info("Scène enregistrée : " + path);
    return true;
}

// ---------------------------------------------------------------------------
// Chargement
// ---------------------------------------------------------------------------
bool Scene::Load(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        Logger::Error("Scene::Load : fichier introuvable " + path);
        return false;
    }

    std::string line;
    if (!std::getline(in, line)) return false;
    if (!line.empty() && line.back() == '\r') line.pop_back();
    auto head = Split(line, '\t');
    int version = 0;
    if (head.size() != 3 || head[0] != kMagic || !ParseInt(head[1], version) ||
        version != kFormatVersion) {
        Logger::Error("Scene::Load : en-tête ou version invalide (version 2 attendue)");
        return false;
    }
    const std::string sceneName = head[2];

    std::vector<RawEntity> entities;
    std::vector<RawMesh> meshes;
    std::vector<std::pair<int, LightComponent>> lights;
    std::vector<std::pair<int, CameraComponent>> cameras;
    std::vector<std::pair<int, BoxCollider>> boxes;
    std::vector<std::pair<int, SphereCollider>> spheres;
    std::vector<std::pair<int, RigidBody>> bodies;
    std::vector<std::pair<int, ScriptComponent>> scripts;
    std::vector<std::pair<int, AudioSource>> audios;

    auto fail = [&](const char* why) {
        Logger::Error(std::string("Scene::Load : ") + why);
        return false;
    };

    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty()) continue;
        auto f = Split(line, '\t');
        if (f.empty()) continue;
        const std::string& kind = f[0];

        if (kind == "E") {
            // kind + id + nom + parent + 9 flottants (position, rotation, scale)
            if (f.size() != 13) return fail("ligne entité invalide");
            RawEntity e;
            if (!ParseInt(f[1], e.id) || !ParseInt(f[3], e.parent)) return fail("identifiant invalide");
            e.name = f[2];
            if (!ParseVec3(f[4], f[5], f[6], e.transform.position) ||
                !ParseVec3(f[7], f[8], f[9], e.transform.rotation) ||
                !ParseVec3(f[10], f[11], f[12], e.transform.scale))
                return fail("nombre invalide (entité)");
            entities.push_back(std::move(e));
        } else if (kind == "M") {
            // kind + id + primitive + 3 baseColor + roughness + metallic
            // + 3 emission + visible + meshPath = 13 colonnes, plus une 14e
            // facultative (texture) pour rester compatible avec les scènes
            // enregistrées avant l'ajout des textures.
            if (f.size() != 13 && f.size() != 14) return fail("ligne rendu invalide");
            RawMesh m;
            int prim = 0;
            if (!ParseInt(f[1], m.id) || !ParseInt(f[2], prim)) return fail("identifiant rendu invalide");
            if (prim < 0 || prim > 4) return fail("primitive inconnue");
            m.primitive = static_cast<PrimitiveType>(prim);
            if (!ParseVec3(f[3], f[4], f[5], m.material.baseColor) ||
                !ParseFloat(f[6], m.material.roughness) || !ParseFloat(f[7], m.material.metallic) ||
                !ParseVec3(f[8], f[9], f[10], m.material.emission) || !ParseBool(f[11], m.visible))
                return fail("nombre invalide (rendu)");
            m.meshPath = f[12];
            if (f.size() == 14) m.material.texture = f[13];
            meshes.push_back(std::move(m));
        } else if (kind == "L") {
            if (f.size() != 12) return fail("ligne lumière invalide");
            int id = 0, type = 0;
            LightComponent l;
            if (!ParseInt(f[1], id) || !ParseInt(f[2], type)) return fail("identifiant lumière invalide");
            l.type = type == 1 ? LightType::Point : LightType::Directional;
            if (!ParseVec3(f[3], f[4], f[5], l.color) || !ParseFloat(f[6], l.intensity) ||
                !ParseVec3(f[7], f[8], f[9], l.direction) || !ParseFloat(f[10], l.range) ||
                !ParseBool(f[11], l.enabled))
                return fail("nombre invalide (lumière)");
            lights.emplace_back(id, l);
        } else if (kind == "C") {
            if (f.size() != 6) return fail("ligne caméra invalide");
            int id = 0;
            CameraComponent c;
            if (!ParseInt(f[1], id) || !ParseFloat(f[2], c.fovYDegrees) ||
                !ParseFloat(f[3], c.nearZ) || !ParseFloat(f[4], c.farZ) || !ParseBool(f[5], c.active))
                return fail("nombre invalide (caméra)");
            cameras.emplace_back(id, c);
        } else if (kind == "B") {
            if (f.size() != 6) return fail("ligne collision invalide");
            int id = 0;
            BoxCollider b;
            if (!ParseInt(f[1], id) || !ParseVec3(f[2], f[3], f[4], b.halfExtents) ||
                !ParseBool(f[5], b.isTrigger))
                return fail("nombre invalide (collision)");
            boxes.emplace_back(id, b);
        } else if (kind == "S") {
            if (f.size() != 4) return fail("ligne sphère invalide");
            int id = 0;
            SphereCollider s;
            if (!ParseInt(f[1], id) || !ParseFloat(f[2], s.radius) || !ParseBool(f[3], s.isTrigger))
                return fail("nombre invalide (sphère)");
            spheres.emplace_back(id, s);
        } else if (kind == "R") {
            if (f.size() != 11) return fail("ligne corps rigide invalide");
            int id = 0;
            RigidBody r;
            if (!ParseInt(f[1], id) || !ParseVec3(f[2], f[3], f[4], r.velocity) ||
                !ParseFloat(f[5], r.mass) || !ParseBool(f[6], r.useGravity) || !ParseBool(f[7], r.isStatic) ||
                !ParseFloat(f[8], r.restitution) || !ParseFloat(f[9], r.friction) ||
                !ParseFloat(f[10], r.linearDamping))
                return fail("nombre invalide (corps rigide)");
            bodies.emplace_back(id, r);
        } else if (kind == "P") {
            if (f.size() != 4) return fail("ligne script invalide");
            int id = 0;
            ScriptComponent sc;
            if (!ParseInt(f[1], id)) return fail("nombre invalide (script)");
            sc.scriptPath = f[2];
            if (sc.scriptPath == "-") sc.scriptPath.clear();
            sc.className = f[3];
            if (sc.className == "-") sc.className.clear();
            scripts.emplace_back(id, sc);
        } else if (kind == "A") {
            if (f.size() != 6) return fail("ligne audio invalide");
            int id = 0;
            AudioSource a;
            if (!ParseInt(f[1], id) || !ParseFloat(f[3], a.volume) || !ParseBool(f[4], a.loop) ||
                !ParseBool(f[5], a.playOnStart))
                return fail("nombre invalide (audio)");
            a.clip = f[2] == "-" ? std::string{} : f[2];
            audios.emplace_back(id, a);
        } else {
            Logger::Warn("Scene::Load : ligne inconnue ignorée (" + kind + ")");   // tolérance ascendante
        }
    }

    // Tout est validé : on remplace la scène en mémoire.
    Clear();
    m_name = sceneName;
    std::unordered_map<int, EntityId> map;
    for (const RawEntity& raw : entities) {
        Entity e = CreateEntityInternal(raw.name);
        *e.GetTransform() = raw.transform;
        map.emplace(raw.id, e.Id());
    }
    auto resolve = [&](int id, EntityId& out) {
        auto it = map.find(id);
        if (it == map.end()) return false;
        out = it->second;
        return true;
    };
    for (const RawEntity& raw : entities) {
        if (raw.parent == 0) continue;
        EntityId child{}, parent{};
        if (!resolve(raw.id, child)) continue;
        if (!resolve(raw.parent, parent)) {
            Logger::Warn("Scene::Load : parent introuvable, entité détachée");
            continue;
        }
        if (!Hierarchy::SetParent(m_world, child, parent)) {
            Logger::Warn("Scene::Load : hiérarchie invalide ignorée (cycle ?)");
        }
    }
    EntityId target{};
    for (const RawMesh& m : meshes) {
        if (!resolve(m.id, target)) continue;
        MeshRendererComponent c;
        c.primitive = m.primitive;
        c.material = m.material;
        c.visible = m.visible;
        c.meshPath = m.meshPath == "-" ? std::string{} : m.meshPath;
        m_world.Add(target, c);
    }
    for (const auto& [id, l] : lights) if (resolve(id, target)) m_world.Add(target, l);
    for (const auto& [id, c] : cameras) if (resolve(id, target)) m_world.Add(target, c);
    for (const auto& [id, b] : boxes) if (resolve(id, target)) m_world.Add(target, b);
    for (const auto& [id, s] : spheres) if (resolve(id, target)) m_world.Add(target, s);
    for (const auto& [id, r] : bodies) if (resolve(id, target)) m_world.Add(target, r);
    for (const auto& [id, sc] : scripts) if (resolve(id, target)) m_world.Add(target, sc);
    for (const auto& [id, a] : audios) if (resolve(id, target)) m_world.Add(target, a);

    Logger::Info("Scène chargée : " + path + " (" + std::to_string(m_order.size()) + " entités)");
    return true;
}

} // namespace zenigh
