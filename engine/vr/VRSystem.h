#pragma once

namespace zenigh {

// NON IMPLÉMENTÉ (V0.1) : OpenXR à intégrer.
// Initialize() échoue volontairement et l'indique dans le log.
class VRSystem {
public:
    static constexpr bool kImplemented = false;
    bool Initialize();
    void Shutdown() {}
    bool IsInitialized() const noexcept { return false; }
};

} // namespace zenigh
