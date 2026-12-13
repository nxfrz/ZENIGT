#pragma once

namespace zenigh {

// NON IMPLÉMENTÉ (V0.1) : réseau client/serveur à écrire.
// Initialize() échoue volontairement et l'indique dans le log.
class NetworkManager {
public:
    static constexpr bool kImplemented = false;
    bool Initialize();
    void Shutdown() {}
    bool IsInitialized() const noexcept { return false; }
};

} // namespace zenigh
