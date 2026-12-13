#pragma once
#include "animation/Animation.h"

namespace zenigh {

// Lit une Animation dans le temps. Ne possède pas l'Animation.
class Animator {
public:
    void Play(const Animation* animation, bool loop = false) {
        m_animation = animation; m_time = 0.0; m_loop = loop; m_playing = animation != nullptr;
    }
    void Stop() { m_playing = false; }
    void Update(double dt) {
        if (!m_playing || !m_animation) return;
        m_time += dt;
        const double d = m_animation->Duration();
        if (m_time >= d) {
            if (m_loop && d > 0.0) { while (m_time >= d) m_time -= d; }
            else { m_time = d; m_playing = false; }
        }
    }
    bool IsPlaying() const noexcept { return m_playing; }
    double Time() const noexcept { return m_time; }
    Vec3 Value() const { return m_animation ? m_animation->Sample(m_time) : Vec3{}; }

private:
    const Animation* m_animation = nullptr;
    double m_time = 0.0;
    bool m_loop = false, m_playing = false;
};

} // namespace zenigh
