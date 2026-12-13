#pragma once
#include <string>

namespace zenigh {

// Composant de source sonore. V0.1 : données seulement, la lecture audio
// (backend) n'est pas encore implémentée (AudioEngine::kImplemented == false).
struct AudioSource {
    std::string clip;          // chemin relatif au projet
    float volume = 1.0f;
    bool loop = false;
    bool playOnStart = true;
};

// Point d'écoute (un seul actif par scène).
struct AudioListener {
    bool active = true;
};

} // namespace zenigh
