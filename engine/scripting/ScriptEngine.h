#pragma once

namespace zenigh {

// NON IMPLÉMENTÉ (V0.1) : intégration Lua à écrire.
// Initialize() échoue volontairement et l'indique dans le log.
class ScriptEngine {
public:
    static constexpr bool kImplemented = false;
    bool Initialize();
    void Shutdown() {}
    bool IsInitialized() const noexcept { return false; }
};

} // namespace zenigh
