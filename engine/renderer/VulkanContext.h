#pragma once

namespace zenigh {

// NON IMPLÉMENTÉ (V0.1) : instance/device Vulkan à écrire (V0.1 restante, nécessite le Vulkan SDK).
// Initialize() échoue volontairement et l'indique dans le log.
class VulkanContext {
public:
    static constexpr bool kImplemented = false;
    bool Initialize();
    void Shutdown() {}
    bool IsInitialized() const noexcept { return false; }
};

} // namespace zenigh
