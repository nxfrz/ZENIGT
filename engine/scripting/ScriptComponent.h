#pragma once
#include <string>

namespace zenigh {

// Liaison entre une entité et une classe de script (Lua, V0.3).
// V0.1 : données seulement, ScriptEngine::kImplemented == false.
struct ScriptComponent {
    std::string scriptPath;    // ex. "Scripts/spin.lua"
    std::string className;     // nom du script / table exposée
};

} // namespace zenigh
