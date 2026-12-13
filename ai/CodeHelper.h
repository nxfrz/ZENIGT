#pragma once
#include <optional>
#include <string>

namespace zenigh {

// NON IMPLÉMENTÉ (V0.1) : génération/explication de code via un fournisseur d'IA.
class CodeHelper {
public:
    static constexpr bool kImplemented = false;
    std::optional<std::string> ExplainError(const std::string& log);
};

} // namespace zenigh
