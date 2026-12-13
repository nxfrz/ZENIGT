#pragma once
#include <cstdint>
#include <vector>
#include "math/Math.h"

namespace zenigh {

// Sommet standard du moteur (layout 0 : position, 1 : normale, 2 : UV).
struct Vertex {
    Vec3 position;
    Vec3 normal;
    Vec2 uv;
};

struct Bounds {
    Vec3 min{1e30f, 1e30f, 1e30f};
    Vec3 max{-1e30f, -1e30f, -1e30f};
    bool valid = false;

    void Expand(const Vec3& p) {
        min = valid ? Min(min, p) : p;
        max = valid ? Max(max, p) : p;
        valid = true;
    }
    Vec3 Center() const { return valid ? (min + max) * 0.5f : Vec3{}; }
    float Radius() const { return valid ? Length(max - min) * 0.5f : 0.0f; }
};

// Maillage CPU : sommets + indices 32 bits + bornes. Le backend GPU
// (Vulkan) crée un VkBuffer parallèle à partir de ces données.
struct MeshData {
    std::vector<Vertex> vertices;
    std::vector<std::uint32_t> indices;
    Bounds bounds;

    bool IsValid() const { return !vertices.empty() && indices.size() % 3 == 0 && !indices.empty(); }
    std::size_t TriangleCount() const { return indices.size() / 3; }

    void RecomputeBounds() {
        bounds = Bounds{};
        for (const Vertex& v : vertices) bounds.Expand(v.position);
    }
    // Recentre sur l'origine et normalise la plus grande dimension à `size`.
    void Normalize(float size = 1.0f);
    // Transforme tous les sommets (positions + normales).
    void Transform(const Mat4& matrix);
};

// Générateurs de primitives procédurales (bornées à [-0.5, 0.5] sur Y pour
// les formes debout, unité 1). Aucune ressource externe requise.
MeshData MakeCube(float size = 1.0f);
MeshData MakeSphere(int segments = 32, int rings = 16, float radius = 0.5f);
MeshData MakePlane(float size = 1.0f, int subdivisions = 1);
MeshData MakeCylinder(int segments = 32, float radius = 0.5f, float height = 1.0f);
MeshData MakeCone(int segments = 32, float radius = 0.5f, float height = 1.0f);

// Fusionne deux maillages (instanciation simple, chargement multi-parties).
void Merge(MeshData& into, const MeshData& other);

} // namespace zenigh
