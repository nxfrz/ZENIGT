#pragma once
#include <string>
#include <vector>
#include "scene/Transform.h"

namespace zenigh {

// Structure de données seulement (V0.1) : pas encore d'animation squelettique.
struct Bone {
    std::string name;
    int parent = -1;
    Transform bindPose{};
};

struct Skeleton {
    std::vector<Bone> bones;
    int FindBone(const std::string& name) const {
        for (std::size_t i = 0; i < bones.size(); ++i)
            if (bones[i].name == name) return static_cast<int>(i);
        return -1;
    }
};

} // namespace zenigh
