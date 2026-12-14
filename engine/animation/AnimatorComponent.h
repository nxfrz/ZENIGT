#pragma once
#include <string>

namespace zenigh {

// État d'un lecteur d'animation attaché à une entité. Les pistes de keyframes
// sont décrites par animation/Animation.h et stockées hors scène (par nom).
struct AnimatorComponent {
    std::string clipName;
    double time = 0.0;
    bool playing = true;
    bool loop = true;
    float speed = 1.0f;
};

} // namespace zenigh
