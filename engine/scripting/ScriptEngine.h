#pragma once
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "ecs/World.h"
#include "math/Math.h"
#include "physics/Collision.h"
#include "physics/PhysicsWorld.h"

namespace zenigh {

class ScriptEngine;

// Valeur du langage de script « ZenScript » : variables, fonctions, boucles,
// conditions, nombres, chaînes, booléens, tableaux et objets.
struct ScriptValue {
    enum class Type { Nil, Bool, Number, String, Array, Object, Function, Native };

    Type type = Type::Nil;
    bool boolean = false;
    double number = 0.0;
    std::string text;                                  // chaîne ou nom du natif
    std::vector<ScriptValue> array;
    std::vector<std::pair<std::string, ScriptValue>> fields;
    int functionId = -1;

    ScriptValue() = default;
    static ScriptValue Nil() { return {}; }
    static ScriptValue Bool(bool v) { ScriptValue s; s.type = Type::Bool; s.boolean = v; return s; }
    static ScriptValue Num(double v) { ScriptValue s; s.type = Type::Number; s.number = v; return s; }
    static ScriptValue Str(std::string v) { ScriptValue s; s.type = Type::String; s.text = std::move(v); return s; }
    static ScriptValue Native(std::string name) { ScriptValue s; s.type = Type::Native; s.text = std::move(name); return s; }

    bool IsNil() const noexcept { return type == Type::Nil; }
    bool IsNumber() const noexcept { return type == Type::Number; }
    bool IsString() const noexcept { return type == Type::String; }
    bool IsArray() const noexcept { return type == Type::Array; }

    double AsNumber() const noexcept;
    bool AsBool() const noexcept;
    std::string AsString() const;

    const ScriptValue* Get(const std::string& key) const;
    void Set(const std::string& key, ScriptValue value);
    ScriptValue* Index(const ScriptValue& key);
    void Push(ScriptValue value) { type = Type::Array; array.push_back(std::move(value)); }
};

// Contexte d'exécution fourni par le moteur à chaque script.
struct ScriptContext {
    World* world = nullptr;
    EntityId self{};
    double dt = 0.0;
    double time = 0.0;
    std::uint64_t frame = 0;
    // Événements de collision du dernier pas ; DispatchCollisions les envoie aux
    // fonctions onCollisionEnter / Stay / Exit du script.
    const std::vector<CollisionEvent>* events = nullptr;
    // Accès au monde physique pour les raycasts (null = pas de physique).
    PhysicsWorld* physics = nullptr;
};

using NativeFn = std::function<ScriptValue(ScriptEngine&, ScriptContext&, std::vector<ScriptValue>&)>;

// Programme compilé (opaque : défini dans ScriptEngine.cpp).
struct ScriptProgram;

// Une instance de script attachée à une entité.
struct ScriptInstance {
    EntityId entity{};
    std::string path;
    std::string source;
    std::shared_ptr<ScriptProgram> program;
    std::unordered_map<std::string, ScriptValue> globals;
    bool running = true;
    bool startCalled = false;
    bool error = false;
    std::string lastError;
};

// État interne du moteur (défini dans ScriptEngine.cpp).
struct ScriptEngineState;

// Moteur de script : compile et exécute du ZenScript et expose l'API du moteur
// (transform, physique, entrées, mathématiques) aux scripts.
class ScriptEngine {
public:
    static constexpr bool kImplemented = true;

    ScriptEngine();
    ~ScriptEngine();

    bool Initialize();
    void Shutdown();
    bool IsInitialized() const noexcept { return m_initialized; }

    // Charge un script depuis un fichier et l'attache à une entité.
    bool Attach(World& world, EntityId entity, const std::string& path);
    // Attache depuis une chaîne (éditeur, tests).
    bool AttachSource(World& world, EntityId entity, const std::string& source,
                      const std::string& debugName = "<inline>");

    // Appelle `start()` sur les scripts qui ne l'ont pas encore fait.
    void StartAll(World& world, double time, std::uint64_t frame);
    // Appelle `update(dt)` sur tous les scripts.
    void UpdateAll(World& world, double dt, double time, std::uint64_t frame);
    // Envoie les événements de collision aux fonctions onCollisionEnter /
    // onCollisionStay / onCollisionExit des scripts des entités concernées.
    void DispatchCollisions(World& world, const std::vector<CollisionEvent>& events,
                            PhysicsWorld* physics = nullptr);
    // Fixe le monde physique utilisé par le natif `raycast`.
    void SetPhysics(PhysicsWorld* physics) noexcept { m_physics = physics; }

    // Enregistre une fonction native accessible depuis les scripts.
    void RegisterNative(const std::string& name, NativeFn fn);

    std::size_t Count() const noexcept { return m_instances.size(); }
    const std::vector<ScriptInstance>& Instances() const noexcept { return m_instances; }
    std::size_t ErrorCount() const noexcept;
    const std::string& LastError() const noexcept { return m_lastError; }
    void ClearError() { m_lastError.clear(); }

    // Exécute une expression isolée (console de l'éditeur).
    ScriptValue Evaluate(const std::string& expression, World* world = nullptr, EntityId self = {},
                         PhysicsWorld* physics = nullptr);

    struct Diagnostic {
        std::string message;
        int line = 0;
        int column = 0;
    };
    const std::vector<Diagnostic>& Diagnostics() const noexcept { return m_diagnostics; }
    bool CompileCheck(const std::string& source);

    // Teste si une touche est enfoncée (branché sur InputManager par le runner).
    void SetKeyStateProvider(std::function<bool(int)> provider) { m_keyProvider = std::move(provider); }

private:
    bool AttachProgram(World& world, EntityId entity, const std::string& source,
                       const std::string& debugName);
    bool m_initialized = false;
    std::vector<ScriptInstance> m_instances;
    std::vector<std::pair<std::string, NativeFn>> m_natives;
    std::vector<Diagnostic> m_diagnostics;
    std::string m_lastError;
    std::function<bool(int)> m_keyProvider;
    PhysicsWorld* m_physics = nullptr;
    std::unique_ptr<ScriptEngineState> m_impl;
};

} // namespace zenigh

namespace std {
template <>
struct hash<zenigh::EntityId> {
    std::size_t operator()(const zenigh::EntityId& id) const noexcept {
        return std::hash<std::uint64_t>{}(id.Key());
    }
};
} // namespace std
