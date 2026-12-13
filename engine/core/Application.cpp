#include "core/Application.h"
#include "core/Logger.h"

namespace zenigh {

int Application::Run(std::uint64_t maxFrames) {
    m_quit = false;
    if (!OnInit()) {
        Logger::Error("Application : OnInit a échoué");
        return 1;
    }
    std::uint64_t frames = 0;
    while (!m_quit && (maxFrames == 0 || frames < maxFrames)) {
        const double dt = m_time.Tick();
        while (m_time.ConsumeFixedStep()) OnFixedUpdate(m_time.FixedStep());
        OnUpdate(dt);
        ++frames;
    }
    OnShutdown();
    return 0;
}

} // namespace zenigh
