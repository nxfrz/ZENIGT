#pragma once

namespace zenigh {

struct Vec3 {
    float x = 0.0f, y = 0.0f, z = 0.0f;
};

struct Transform {
    Vec3 position{};
    Vec3 rotation{};            // angles d'Euler en degrés
    Vec3 scale{1.0f, 1.0f, 1.0f};
};

} // namespace zenigh
