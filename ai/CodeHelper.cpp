#include "ai/CodeHelper.h"
#include "core/Logger.h"

namespace zenigh {

std::optional<std::string> CodeHelper::ExplainError(const std::string&) {
    Logger::Warn("CodeHelper : non implémenté dans cette version");
    return std::nullopt;
}

} // namespace zenigh
