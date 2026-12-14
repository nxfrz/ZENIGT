#pragma once
#include <memory>
#include <unordered_map>
#include <vector>
#include "ecs/EntityManager.h"
#include "renderer/Mesh.h"
#include "renderer/SoftwareRasterizer.h"

namespace zenigh {

class World;
class Scene;

// Vue d'une scène, prête pour un backend de rendu. Le même objet alimente le
// rasterizer logiciel (implémenté) et, à terme, le backend Vulkan : c'est le
// point d'échange unique entre le jeu et le GPU.
struct SceneView {
    Camera camera;
    std::vector<RasterItem> items;
    std::vector<DirectionalLight> directionalLights;
    std::vector<PointLight> pointLights;
    RenderSettings settings;
};

// Construit une SceneView à partir des composants d'un monde :
//  - MeshRendererComponent -> RasterItem (primitive mise en cache)
//  - LightComponent        -> lumière directionnelle ou ponctuelle
//  - CameraComponent       -> caméra active (position/rotation de l'entité)
// La hiérarchie est résolue (matrices monde) et les entités invisibles/éteintes
// sont ignorées.
class SceneRenderer {
public:
    // Extrait la vue. Les primitives sont générées une seule fois et réutilisées.
    SceneView BuildView(const World& world, const std::vector<EntityId>& order, int width, int height,
                        const Vec3& fallbackCameraPosition = {6, 5, 9});

    // Cache des maillages procéduraux (cube, sphère, plan, cylindre, cône).
    const MeshData& Primitive(int type);

    // Rendu complet (pratique pour l'éditeur et le runner).
    void Render(Framebuffer& target, const SceneView& view, RenderStats* stats = nullptr);

    std::size_t CachedMeshCount() const noexcept { return m_meshes.size(); }

private:
    void EnsurePrimitives();
    std::vector<MeshData> m_meshes;
    std::unordered_map<std::uint64_t, Mat4> m_worldMatrices;
    SoftwareRasterizer m_rasterizer;
};

} // namespace zenigh
