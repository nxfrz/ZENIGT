#include "scene/Component.h"

namespace zenigh {

const char* ToString(PrimitiveType type) noexcept {
    switch (type) {
        case PrimitiveType::Cube:     return "Cube";
        case PrimitiveType::Sphere:   return "Sphere";
        case PrimitiveType::Plane:    return "Plane";
        case PrimitiveType::Cylinder: return "Cylinder";
        case PrimitiveType::Cone:     return "Cone";
    }
    return "Cube";
}

} // namespace zenigh
