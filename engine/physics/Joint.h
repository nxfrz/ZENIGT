#pragma once
#include "ecs/EntityManager.h"

namespace zenigh {

enum class JointType { Distance, Spring };

// Contrainte entre les centres de deux entités.
//  - Distance : maintient la distance `length` (tige rigide).
//  - Spring   : ressort de longueur au repos `length`, raideur et amortissement.
struct Joint {
    int handle = 0;
    JointType type = JointType::Distance;
    EntityId a, b;
    float length = 1.0f;
    float stiffness = 50.0f;    // N/m (Spring)
    float damping = 2.0f;       // N·s/m (Spring)
};

} // namespace zenigh
