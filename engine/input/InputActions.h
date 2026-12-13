#pragma once
#include <string>
#include <unordered_map>
#include "input/InputManager.h"

namespace zenigh {

// Associe un nom d'action (« jump ») à un code de touche.
class ActionMap {
public:
    void Bind(const std::string& action, int keyCode) { m_bindings[action] = keyCode; }
    bool IsActive(const std::string& action, const InputManager& input) const {
        auto it = m_bindings.find(action);
        return it != m_bindings.end() && input.IsDown(it->second);
    }

private:
    std::unordered_map<std::string, int> m_bindings;
};

} // namespace zenigh
