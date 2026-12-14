#include "renderer/Mesh.h"
#include <algorithm>
#include <cmath>

namespace zenigh {

void MeshData::Normalize(float size) {
    if (!IsValid()) return;
    RecomputeBounds();
    const Vec3 c = bounds.Center();
    const Vec3 extent = bounds.max - bounds.min;
    const float largest = std::max({extent.x, extent.y, extent.z});
    const float scale = largest > 1e-9f ? size / largest : 1.0f;
    for (Vertex& v : vertices) v.position = (v.position - c) * scale;
    RecomputeBounds();
}

void MeshData::Transform(const Mat4& matrix) {
    const Mat3 normalMatrix = Mat3::NormalMatrixFromMat4(matrix);
    for (Vertex& v : vertices) {
        v.position = matrix.TransformPoint(v.position);
        v.normal = Normalized(normalMatrix * v.normal);
    }
    RecomputeBounds();
}

namespace {

void AddTriangle(MeshData& m, const Vertex& a, const Vertex& b, const Vertex& c) {
    const std::uint32_t base = static_cast<std::uint32_t>(m.vertices.size());
    m.vertices.push_back(a);
    m.vertices.push_back(b);
    m.vertices.push_back(c);
    m.indices.push_back(base);
    m.indices.push_back(base + 1);
    m.indices.push_back(base + 2);
}

Vertex V(const Vec3& p, const Vec3& n, float u, float v) { return Vertex{p, n, {u, v}}; }

} // namespace

MeshData MakeCube(float size) {
    const float h = size * 0.5f;
    MeshData m;
    // 6 faces x 4 sommets, normales par face (arêtes nettes).
    const Vec3 normals[6] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
    for (int f = 0; f < 6; ++f) {
        const Vec3 n = normals[f];
        Vec3 u, v;
        // Base orthogonale de la face.
        if (std::fabs(n.x) > 0.5f) { u = {0, 0, 1}; v = {0, 1, 0}; }
        else if (std::fabs(n.y) > 0.5f) { u = {1, 0, 0}; v = {0, 0, 1}; }
        else { u = {1, 0, 0}; v = {0, 1, 0}; }
        const Vec3 center = n * h;
        const std::uint32_t base = static_cast<std::uint32_t>(m.vertices.size());
        m.vertices.push_back(V(center - u * h - v * h, n, 0, 1));
        m.vertices.push_back(V(center + u * h - v * h, n, 1, 1));
        m.vertices.push_back(V(center + u * h + v * h, n, 1, 0));
        m.vertices.push_back(V(center - u * h + v * h, n, 0, 0));
        // Ordre antihoraire vu de l'extérieur (le sens du contour de la face,
        // vu depuis l'extérieur, fait que (b-a) x (c-a) suit la normale).
        if (Dot(n, Cross(m.vertices[base + 1].position - m.vertices[base].position,
                         m.vertices[base + 2].position - m.vertices[base].position)) >= 0) {
            m.indices.insert(m.indices.end(), {base, base + 1, base + 2, base, base + 2, base + 3});
        } else {
            m.indices.insert(m.indices.end(), {base, base + 2, base + 1, base, base + 3, base + 2});
        }
    }
    m.RecomputeBounds();
    return m;
}

MeshData MakeSphere(int segments, int rings, float radius) {
    segments = std::max(3, segments);
    rings = std::max(2, rings);
    MeshData m;
    for (int y = 0; y <= rings; ++y) {
        const float v = static_cast<float>(y) / static_cast<float>(rings);
        const float phi = v * kPi;
        for (int x = 0; x <= segments; ++x) {
            const float u = static_cast<float>(x) / static_cast<float>(segments);
            const float theta = u * 2.0f * kPi;
            const Vec3 n{std::sin(phi) * std::cos(theta), std::cos(phi), std::sin(phi) * std::sin(theta)};
            m.vertices.push_back(V(n * radius, n, u, v));
        }
    }
    const int stride = segments + 1;
    for (int y = 0; y < rings; ++y) {
        for (int x = 0; x < segments; ++x) {
            const std::uint32_t a = static_cast<std::uint32_t>(y * stride + x);
            const std::uint32_t b = a + static_cast<std::uint32_t>(stride);
            m.indices.insert(m.indices.end(), {a, b, a + 1, a + 1, b, b + 1});
        }
    }
    m.RecomputeBounds();
    return m;
}

MeshData MakePlane(float size, int subdivisions) {
    subdivisions = std::max(1, subdivisions);
    MeshData m;
    const float h = size * 0.5f;
    for (int z = 0; z <= subdivisions; ++z) {
        for (int x = 0; x <= subdivisions; ++x) {
            const float u = static_cast<float>(x) / static_cast<float>(subdivisions);
            const float v = static_cast<float>(z) / static_cast<float>(subdivisions);
            m.vertices.push_back(V({(u - 0.5f) * size, 0.0f, (v - 0.5f) * size}, {0, 1, 0}, u, v));
        }
    }
    const int stride = subdivisions + 1;
    for (int z = 0; z < subdivisions; ++z)
        for (int x = 0; x < subdivisions; ++x) {
            const std::uint32_t a = static_cast<std::uint32_t>(z * stride + x);
            const std::uint32_t b = a + static_cast<std::uint32_t>(stride);
            m.indices.insert(m.indices.end(), {a, b, a + 1, a + 1, b, b + 1});
        }
    (void)h;
    m.RecomputeBounds();
    return m;
}

MeshData MakeCylinder(int segments, float radius, float height) {
    segments = std::max(3, segments);
    MeshData m;
    const float hy = height * 0.5f;
    // Côté.
    for (int i = 0; i <= segments; ++i) {
        const float u = static_cast<float>(i) / static_cast<float>(segments);
        const float theta = u * 2.0f * kPi;
        const Vec3 n{std::cos(theta), 0.0f, std::sin(theta)};
        m.vertices.push_back(V({n.x * radius, -hy, n.z * radius}, n, u, 1));
    }
    for (int i = 0; i <= segments; ++i) {
        const float u = static_cast<float>(i) / static_cast<float>(segments);
        const float theta = u * 2.0f * kPi;
        const Vec3 n{std::cos(theta), 0.0f, std::sin(theta)};
        m.vertices.push_back(V({n.x * radius, hy, n.z * radius}, n, u, 0));
    }
    for (int i = 0; i < segments; ++i) {
        const std::uint32_t a = static_cast<std::uint32_t>(i);
        const std::uint32_t b = static_cast<std::uint32_t>(segments + 1 + i);
        m.indices.insert(m.indices.end(), {a, a + 1, b, a + 1, b + 1, b});
    }
    // Capuchons.
    for (int cap = 0; cap < 2; ++cap) {
        const float y = cap == 0 ? -hy : hy;
        const Vec3 n = cap == 0 ? Vec3{0, -1, 0} : Vec3{0, 1, 0};
        const std::uint32_t center = static_cast<std::uint32_t>(m.vertices.size());
        m.vertices.push_back(V({0, y, 0}, n, 0.5f, 0.5f));
        for (int i = 0; i <= segments; ++i) {
            const float theta = static_cast<float>(i) / static_cast<float>(segments) * 2.0f * kPi;
            m.vertices.push_back(V({std::cos(theta) * radius, y, std::sin(theta) * radius}, n,
                                   0.5f + 0.5f * std::cos(theta), 0.5f + 0.5f * std::sin(theta)));
        }
        for (int i = 0; i < segments; ++i) {
            const std::uint32_t a = center + 1 + static_cast<std::uint32_t>(i);
            const std::uint32_t b = a + 1;
            if (cap == 0) m.indices.insert(m.indices.end(), {center, b, a});
            else m.indices.insert(m.indices.end(), {center, a, b});
        }
    }
    m.RecomputeBounds();
    return m;
}

MeshData MakeCone(int segments, float radius, float height) {
    segments = std::max(3, segments);
    MeshData m;
    const float hy = height * 0.5f;
    const float slant = std::sqrt(radius * radius + height * height);
    const Vec3 apex{0, hy, 0};
    for (int i = 0; i < segments; ++i) {
        const float a0 = static_cast<float>(i) / static_cast<float>(segments) * 2.0f * kPi;
        const float a1 = static_cast<float>(i + 1) / static_cast<float>(segments) * 2.0f * kPi;
        const Vec3 p0{std::cos(a0) * radius, -hy, std::sin(a0) * radius};
        const Vec3 p1{std::cos(a1) * radius, -hy, std::sin(a1) * radius};
        const Vec3 n0 = Normalized(Vec3{std::cos(a0) * height, radius, std::sin(a0) * height});
        const Vec3 n1 = Normalized(Vec3{std::cos(a1) * height, radius, std::sin(a1) * height});
        AddTriangle(m, V(p0, n0, 0, 1), V(p1, n1, 1, 1), V(apex, Normalized(n0 + n1), 0.5f, 0));
        (void)slant;
    }
    // Base.
    const std::uint32_t center = static_cast<std::uint32_t>(m.vertices.size());
    m.vertices.push_back(V({0, -hy, 0}, {0, -1, 0}, 0.5f, 0.5f));
    for (int i = 0; i <= segments; ++i) {
        const float a0 = static_cast<float>(i) / static_cast<float>(segments) * 2.0f * kPi;
        m.vertices.push_back(V({std::cos(a0) * radius, -hy, std::sin(a0) * radius}, {0, -1, 0},
                               0.5f + 0.5f * std::cos(a0), 0.5f + 0.5f * std::sin(a0)));
    }
    for (int i = 0; i < segments; ++i) {
        const std::uint32_t a = center + 1 + static_cast<std::uint32_t>(i);
        m.indices.insert(m.indices.end(), {center, a + 1, a});
    }
    m.RecomputeBounds();
    return m;
}

void Merge(MeshData& into, const MeshData& other) {
    const std::uint32_t offset = static_cast<std::uint32_t>(into.vertices.size());
    into.vertices.insert(into.vertices.end(), other.vertices.begin(), other.vertices.end());
    for (std::uint32_t i : other.indices) into.indices.push_back(i + offset);
    into.RecomputeBounds();
}

} // namespace zenigh
