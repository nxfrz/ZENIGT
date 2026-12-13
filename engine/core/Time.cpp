#include "core/Time.h"

namespace zenigh {

Time::Time(double fixedStep, double maxFrame)
    : m_fixedStep(fixedStep), m_maxFrame(maxFrame), m_last(Steady::now()) {}

double Time::Tick() {
    const auto now = Steady::now();
    const double dt = std::chrono::duration<double>(now - m_last).count();
    m_last = now;
    return Advance(dt);
}

double Time::TickManual(double dt) { return Advance(dt); }

double Time::Advance(double dt) {
    if (dt < 0.0) dt = 0.0;
    if (dt > m_maxFrame) dt = m_maxFrame;
    m_accumulator += dt;
    m_total += dt;
    ++m_frames;
    return dt;
}

bool Time::ConsumeFixedStep() {
    if (m_accumulator < m_fixedStep) return false;
    m_accumulator -= m_fixedStep;
    m_simTime += m_fixedStep;
    return true;
}

} // namespace zenigh
