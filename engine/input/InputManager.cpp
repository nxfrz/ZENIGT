#include "input/InputManager.h"

namespace zenigh {

void InputManager::BeginFrame() {
    m_pressed.clear();
    m_released.clear();
}

void InputManager::SetKey(int code, bool down) {
    if (down) {
        if (m_down.insert(code).second) m_pressed.insert(code);
    } else {
        if (m_down.erase(code) != 0) m_released.insert(code);
    }
}

bool InputManager::IsDown(int code) const { return m_down.count(code) != 0; }
bool InputManager::WasPressed(int code) const { return m_pressed.count(code) != 0; }
bool InputManager::WasReleased(int code) const { return m_released.count(code) != 0; }

} // namespace zenigh
