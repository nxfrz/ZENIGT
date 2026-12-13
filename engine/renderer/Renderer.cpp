#include "renderer/Renderer.h"

namespace zenigh {

bool Renderer::Initialize() {
    if (!m_context.Initialize()) return false;
    if (!m_swapchain.Initialize()) { m_context.Shutdown(); return false; }
    m_initialized = true;
    return true;
}

void Renderer::Shutdown() {
    m_swapchain.Shutdown();
    m_context.Shutdown();
    m_initialized = false;
}

} // namespace zenigh
