#include "renderer/SceneRenderer.h"
#include <cmath>
#include "ecs/World.h"
#include "scene/Component.h"
#include "scene/Hierarchy.h"
#include "scene/Scene.h"

namespace zenigh {

void SceneRenderer::EnsurePrimitives() {
    if (!m_meshes.empty()) return;
    m_meshes.reserve(5);
    m_meshes.push_back(MakeCube());
    m_meshes.push_back(MakeSphere());
    m_meshes.push_back(MakePlane());
    m_meshes.push_back(MakeCylinder());
    m_meshes.push_back(MakeCone());
}

const MeshData& SceneRenderer::Primitive(int type) {
    EnsurePrimitives();
    int index = type;
    if (index < 0 || index > 4) index = 0;
    return m_meshes[static_cast<std::size_t>(index)];
}

SceneView SceneRenderer::BuildView(const World& world, const std::vector<EntityId>& order, int width,
                                   int height, const Vec3& fallbackCameraPosition) {
    EnsurePrimitives();
    SceneView view;
    view.settings.supersampling = 1;

    // Matrices monde en une passe.
    Hierarchy::ComputeWorldMatrices(world, order, m_worldMatrices);

    bool cameraSet = false;
    for (EntityId id : order) {
        if (!world.IsAlive(id)) continue;
        auto it = m_worldMatrices.find(id.Key());
        const Mat4 worldMatrix = it != m_worldMatrices.end() ? it->second : Mat4::Identity();

        // Caméra : prioritise la première caméra active rencontrée.
        if (!cameraSet) {
            if (const auto* cam = world.Get<CameraComponent>(id); cam && cam->active) {
                const Vec3 pos = worldMatrix.TransformPoint(Vec3{});
                // La caméra regarde vers -Z local (comme la convention GLSL).
                const Vec3 forward = Normalized(worldMatrix.TransformDirection(Vec3{0, 0, -1}));
                view.camera.position = pos;
                view.camera.target = pos + forward;
                view.camera.up = Normalized(worldMatrix.TransformDirection(Vec3{0, 1, 0}));
                view.camera.fovYDegrees = cam->fovYDegrees;
                view.camera.nearZ = cam->nearZ;
                view.camera.farZ = cam->farZ;
                cameraSet = true;
            }
        }

        if (const auto* mesh = world.Get<MeshRendererComponent>(id); mesh && mesh->visible) {
            RasterItem item;
            item.mesh = &Primitive(static_cast<int>(mesh->primitive));
            item.model = worldMatrix;
            item.baseColor = mesh->material.baseColor;
            item.roughness = mesh->material.roughness;
            item.metallic = mesh->material.metallic;
            item.emission = mesh->material.emission;
            item.doubleSided = mesh->primitive == PrimitiveType::Plane;
            view.items.push_back(item);
        }

        if (const auto* light = world.Get<LightComponent>(id); light && light->enabled) {
            if (light->type == LightType::Directional) {
                DirectionalLight dl;
                dl.direction = Normalized(worldMatrix.TransformDirection(light->direction));
                dl.color = light->color;
                dl.intensity = light->intensity;
                view.directionalLights.push_back(dl);
            } else {
                PointLight pl;
                pl.position = worldMatrix.TransformPoint(Vec3{});
                pl.color = light->color;
                pl.intensity = light->intensity;
                pl.range = light->range;
                view.pointLights.push_back(pl);
            }
        }
    }

    // Valeurs par défaut si la scène n'a ni caméra ni lumière.
    if (!cameraSet) {
        view.camera.position = fallbackCameraPosition;
        view.camera.target = Vec3{0, 0.5f, 0};
        view.camera.up = Vec3{0, 1, 0};
    }
    if (view.directionalLights.empty()) {
        DirectionalLight sun;
        sun.direction = Normalized(Vec3{-0.4f, -1.0f, -0.3f});
        sun.intensity = 1.0f;
        view.directionalLights.push_back(sun);
    }
    (void)width;
    (void)height;
    return view;
}

void SceneRenderer::Render(Framebuffer& target, const SceneView& view, RenderStats* stats) {
    m_rasterizer.Render(target, view.camera, view.items, view.directionalLights, view.pointLights,
                        view.settings, stats);
}

} // namespace zenigh
