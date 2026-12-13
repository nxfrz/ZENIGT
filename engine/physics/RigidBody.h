#pragma once
#include "scene/Transform.h"

namespace zenigh {

struct RigidBody {
    Vec3 velocity{};
    float mass = 1.0f;
    bool useGravity = true;
    bool isStatic = false;
};

} // namespace zenigh
