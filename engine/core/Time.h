#pragma once
#include <chrono>
#include <cstdint>

namespace zenigh {

// Horloge de la boucle principale avec pas de temps fixe (accumulateur).
class Time {
public:
    explicit Time(double fixedStep = 1.0 / 60.0, double maxFrame = 0.25);

    // Une fois par frame : mesure le temps réel écoulé (borné par maxFrame).
    double Tick();
    // Variante déterministe (tests, replays).
    double TickManual(double dt);
    // Consomme un pas fixe s'il y en a un de disponible.
    bool ConsumeFixedStep();

    double FixedStep() const noexcept { return m_fixedStep; }
    double TotalTime() const noexcept { return m_total; }
    double SimTime() const noexcept { return m_simTime; }
    double Alpha() const noexcept { return m_accumulator / m_fixedStep; }
    std::uint64_t FrameCount() const noexcept { return m_frames; }

private:
    using Steady = std::chrono::steady_clock;
    double Advance(double dt);

    double m_fixedStep, m_maxFrame;
    Steady::time_point m_last;
    double m_accumulator = 0.0, m_total = 0.0, m_simTime = 0.0;
    std::uint64_t m_frames = 0;
};

} // namespace zenigh
