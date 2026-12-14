#pragma once
#include <cstdint>
#include <vector>
#include "math/Math.h"
#include "renderer/Mesh.h"

namespace zenigh {

// Image RGBA8 non prémultipliée, stockée ligne par ligne (ligne 0 = haut de l'image).
struct Framebuffer {
    int width = 0;
    int height = 0;
    std::vector<std::uint8_t> pixels;      // RGBA8

    void Resize(int w, int h);
    bool IsValid() const noexcept {
        return width > 0 && height > 0 &&
               pixels.size() == static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4;
    }
    std::uint8_t* PixelAt(int x, int y) {
        return &pixels[(static_cast<std::size_t>(y) * static_cast<std::size_t>(width) +
                        static_cast<std::size_t>(x)) * 4];
    }
    const std::uint8_t* PixelAt(int x, int y) const {
        return &pixels[(static_cast<std::size_t>(y) * static_cast<std::size_t>(width) +
                        static_cast<std::size_t>(x)) * 4];
    }
    void Clear(const Vec4& color);
    // Écrit un PPM (RGB binaire) : image vérifiable par les tests et la CI.
    bool SavePpm(const char* path) const;
    // Fraction de pixels non noirs, mesure simple de « l'image n'est pas vide ».
    float Coverage() const;
};

struct DirectionalLight {
    Vec3 direction{0.0f, -1.0f, 0.0f};     // sens de propagation (du ciel vers le sol)
    Vec3 color{1.0f, 0.96f, 0.9f};
    float intensity = 1.0f;
};

struct PointLight {
    Vec3 position{};
    Vec3 color{1.0f, 1.0f, 1.0f};
    float intensity = 1.0f;
    float range = 10.0f;
};

struct Camera {
    Vec3 position{0, 2, -6};
    Vec3 target{0, 0, 0};
    Vec3 up{0, 1, 0};
    float fovYDegrees = 60.0f;
    float nearZ = 0.1f;
    float farZ = 500.0f;

    Mat4 View() const { return Mat4::LookAt(position, target, up); }
    Mat4 Projection(float aspect) const {
        return Mat4::Perspective(fovYDegrees * kDegToRad, aspect, nearZ, farZ);
    }
    Mat4 ViewProjection(float aspect) const { return Projection(aspect) * View(); }
};

// Un objet à dessiner : maillage + matrice monde + matériau.
struct RasterItem {
    const MeshData* mesh = nullptr;
    Mat4 model = Mat4::Identity();
    Vec3 baseColor{0.8f, 0.8f, 0.85f};
    float roughness = 0.6f;
    float metallic = 0.0f;
    Vec3 emission{};
    bool doubleSided = false;              // plans / sprites : pas de culling
};

struct RenderStats {
    std::uint64_t trianglesSubmitted = 0;
    std::uint64_t trianglesCulled = 0;
    std::uint64_t trianglesDrawn = 0;
    std::uint64_t fragments = 0;
};

struct RenderSettings {
    Vec3 skyTop{0.10f, 0.13f, 0.20f};
    Vec3 skyBottom{0.03f, 0.04f, 0.06f};
    Vec3 ambient{0.07f, 0.08f, 0.11f};
    Vec3 fogColor{0.07f, 0.09f, 0.14f};
    float fogDensity = 0.006f;             // 0 = pas de brouillard
    bool depthTest = true;
    int supersampling = 2;                  // 1 = aucun, 2 = 2x2, 3 = 3x3
    float specularStrength = 0.35f;
    float gamma = 2.2f;                     // correction de gamma à l'écriture
};

// Rasterizer logiciel de référence : c'est le backend de rendu réellement
// opérationnel du moteur (le backend Vulkan exposera la même SceneView).
// Il produit une image RGBA8 complète et déterministe, sur CPU : z-buffer,
// back-face culling, rejet du plan proche, éclairage directionnel + ponctuel,
// spéculaire, brouillard et anticrénelage SSAA.
class SoftwareRasterizer {
public:
    // Table de conversion linéaire -> sRGB, construite une fois par image.
    struct GammaTable {
        std::uint8_t v[4097]{};
        float gamma = 0.0f;
        void Build(float g);
    };

    void Render(Framebuffer& target, const Camera& camera, const std::vector<RasterItem>& items,
                const std::vector<DirectionalLight>& dirLights,
                const std::vector<PointLight>& pointLights, const RenderSettings& settings,
                RenderStats* stats = nullptr);

private:
    // Sommet en espace de découpe (homogène) : le clipping du plan proche est
    // fait AVANT la division perspective, sinon les grands triangles (sol) qui
    // traversent la caméra seraient entièrement rejetés.
    struct ClipVertex {
        Vec4 clip;           // position après matrice vue-projection
        Vec3 worldPos;
        Vec3 normal;
        Vec3 color;
        Vec3 emission;
        float roughness = 0.6f;
        float metallic = 0.0f;
    };

    struct ShadedVertex {
        float sx = 0.0f, sy = 0.0f;   // coordonnées écran (pixels)
        float zClip = 0.0f;           // z en espace de découpe (NON divisé par w)
        float w = 1.0f;               // w en espace de découpe
        Vec3 worldPos;
        Vec3 normal;
        Vec3 color;
        Vec3 emission;
        float roughness = 0.6f;
        float metallic = 0.0f;
    };

    struct Target {
        Framebuffer* fb = nullptr;
        float* depth = nullptr;
        const Camera* camera = nullptr;
        const std::vector<DirectionalLight>* dirs = nullptr;
        // Directions « vers la lumière » précalculées (une par lumière
        // directionnelle) : évite un sqrt par fragment et par lumière.
        const std::vector<Vec3>* dirNormals = nullptr;
        const GammaTable* gammaTable = nullptr;
        const std::vector<PointLight>* points = nullptr;
        const RenderSettings* settings = nullptr;
        RenderStats* stats = nullptr;
    };

    void DrawClipped(ClipVertex a, ClipVertex b, ClipVertex c, const Target& target, bool doubleSided,
                     int width, int height);
    void Rasterize(const ShadedVertex& v0, const ShadedVertex& v1, const ShadedVertex& v2,
                   const Target& target, bool doubleSided);
};

} // namespace zenigh
