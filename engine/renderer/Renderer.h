#pragma once
#include "renderer/Swapchain.h"
#include "renderer/VulkanContext.h"

namespace zenigh {

// Façade du rendu. V0.1 : le backend Vulkan n'existe pas encore,
// Initialize() retourne donc false tant qu'il n'est pas écrit.
class Renderer {
public:
    bool Initialize();
    void Shutdown();
    bool IsInitialized() const noexcept { return m_initialized; }

private:
    VulkanContext m_context;
    Swapchain m_swapchain;
    bool m_initialized = false;
};

} // namespace zenigh
