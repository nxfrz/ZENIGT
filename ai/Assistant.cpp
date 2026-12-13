#include "ai/Assistant.h"
#include "core/Logger.h"

namespace zenigh {

std::optional<std::string> Assistant::Ask(const std::string& prompt) {
    if (!m_provider) {
        Logger::Warn("Assistant : aucun fournisseur d'IA configuré");
        return std::nullopt;
    }
    return m_provider->Complete(prompt);
}

} // namespace zenigh
