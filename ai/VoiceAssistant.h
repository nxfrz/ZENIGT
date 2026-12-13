#pragma once

namespace zenigh {

// NON IMPLÉMENTÉ (V0.1) : TTS et reconnaissance vocale à écrire. Le micro restera désactivé par défaut.
// Initialize() échoue volontairement et l'indique dans le log.
class VoiceAssistant {
public:
    static constexpr bool kImplemented = false;
    bool Initialize();
    void Shutdown() {}
    bool IsInitialized() const noexcept { return false; }
};

} // namespace zenigh
