#pragma once
#include <string>
#include <vector>
#include "ecs/EntityManager.h"
#include "math/Math.h"
#include "scene/Transform.h"

namespace zenigh {

// Nom affiché dans l'éditeur. Non unique : l'identité d'une entité est son EntityId.
struct NameComponent {
    std::string name;
};

// Lien hiérarchique enfant -> parent. Le parent possède la liste des enfants
// (ChildrenComponent) maintenue par scene/Hierarchy.h.
struct ParentComponent {
    EntityId parent{};
};

struct ChildrenComponent {
    std::vector<EntityId> children;
};

// Primitives intégrées : le moteur génère leur maillage, aucune ressource requise.
enum class PrimitiveType { Cube = 0, Sphere = 1, Plane = 2, Cylinder = 3, Cone = 4 };

const char* ToString(PrimitiveType type) noexcept;

// Matériau PBR simplifié (couleur de base métal-rugosité).
struct Material {
    Vec3 baseColor{0.82f, 0.82f, 0.86f};
    float roughness = 0.55f;
    float metallic = 0.0f;
    Vec3 emission{0.0f, 0.0f, 0.0f};
    // Texture procédurale appliquée en plus de la couleur de base : "", "damier",
    // "briques", "grille" ou "bois". Aucun fichier externe, donc rien à installer.
    std::string texture;
};

// Rendu d'une primitive. meshPath est réservé à l'import de maillages (V0.2).
struct MeshRendererComponent {
    PrimitiveType primitive = PrimitiveType::Cube;
    Material material{};
    std::string meshPath;
    bool visible = true;
};

enum class LightType { Directional = 0, Point = 1 };

struct LightComponent {
    LightType type = LightType::Directional;
    Vec3 color{1.0f, 1.0f, 1.0f};
    float intensity = 1.0f;
    Vec3 direction{0.0f, -1.0f, 0.0f};   // directionnel uniquement
    float range = 12.0f;                  // ponctuel uniquement
    bool enabled = true;
};

struct CameraComponent {
    float fovYDegrees = 60.0f;
    float nearZ = 0.1f;
    float farZ = 600.0f;
    bool active = true;
};

} // namespace zenigh
