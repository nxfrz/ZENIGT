#pragma once
#include <atomic>
#include <cstdint>
#include "core/Time.h"

namespace zenigh {

// Boucle principale. Dériver et surcharger les hooks.
class Application {
public:
    virtual ~Application() = default;

    // Lance la boucle. maxFrames == 0 : jusqu'à RequestQuit().
    // Retourne 0 si tout s'est bien passé, 1 si OnInit a échoué.
    int Run(std::uint64_t maxFrames = 0);
    void RequestQuit() noexcept { m_quit = true; }
    Time& GetTime() noexcept { return m_time; }

protected:
    virtual bool OnInit() { return true; }
    virtual void OnFixedUpdate(double /*dt*/) {}
    virtual void OnUpdate(double /*dt*/) {}
    virtual void OnShutdown() {}

private:
    Time m_time;
    std::atomic<bool> m_quit{false};
};

} // namespace zenigh
