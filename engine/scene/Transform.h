#pragma once
// Vec3 et les mathématiques vivent dans math/Math.h ; Transform ne fait que les
// exposer aux scènes pour rester compatible avec le code existant.
#include "math/Math.h"

namespace zenigh {

// Transformation locale d'une entité (repère de son parent).
struct Transform {
    Vec3 position{};
    Vec3 rotation{};            // angles d'Euler en degrés (Rz * Ry * Rx)
    Vec3 scale{1.0f, 1.0f, 1.0f};

    // Matrice locale (TRS). La hiérarchie est résolue dans scene/Hierarchy.h.
    Mat4 LocalMatrix() const { return Mat4::Trs(position, rotation, scale); }
};

} // namespace zenigh
