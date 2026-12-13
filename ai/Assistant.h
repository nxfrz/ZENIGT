#pragma once
#include <memory>
#include <optional>
#include <string>

namespace zenigh {

// Fournisseur d'IA interchangeable. Les clés API ne doivent JAMAIS être
// dans le dépôt : un fournisseur les lit depuis l'environnement ou un fichier local ignoré par git.
class IAIProvider {
public:
    virtual ~IAIProvider() = default;
    virtual std::string Name() const = 0;
    virtual std::optional<std::string> Complete(const std::string& prompt) = 0;
};

// V0.1 : simple passerelle vers un fournisseur. Aucun fournisseur concret n'est fourni.
class Assistant {
public:
    void SetProvider(std::shared_ptr<IAIProvider> provider) { m_provider = std::move(provider); }
    bool HasProvider() const noexcept { return m_provider != nullptr; }
    // nullopt si aucun fournisseur n'est configuré ou en cas d'échec.
    std::optional<std::string> Ask(const std::string& prompt);

private:
    std::shared_ptr<IAIProvider> m_provider;
};

} // namespace zenigh
