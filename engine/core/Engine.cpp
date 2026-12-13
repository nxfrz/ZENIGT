#include "core/Engine.h"
#include <string>
#include "core/Logger.h"

namespace zenigh {

bool Engine::Initialize() {
    if (m_initialized) return true;
    Logger::Info(std::string("ZENIGH ENGINE ") + Version() + " : initialisation");
    m_initialized = true;
    return true;
}

void Engine::Shutdown() {
    if (!m_initialized) return;
    Logger::Info("ZENIGH ENGINE : arrêt");
    m_initialized = false;
}

} // namespace zenigh
