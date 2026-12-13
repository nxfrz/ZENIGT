#pragma once
#include <unordered_set>

namespace zenigh {

// État clavier/boutons par code de touche. La plateforme appelle SetKey ;
// le moteur appelle BeginFrame au début de chaque frame.
class InputManager {
public:
    void BeginFrame();
    void SetKey(int code, bool down);
    bool IsDown(int code) const;
    bool WasPressed(int code) const;    // pressé pendant cette frame
    bool WasReleased(int code) const;   // relâché pendant cette frame

private:
    std::unordered_set<int> m_down, m_pressed, m_released;
};

} // namespace zenigh
