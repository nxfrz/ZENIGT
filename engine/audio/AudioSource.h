#pragma once
#include <string>

namespace zenigh {

// Données seulement (V0.1) : aucune lecture audio n'est implémentée.
struct AudioSource {
    std::string clip;
    float volume = 1.0f;
    bool loop = false;
};

} // namespace zenigh
