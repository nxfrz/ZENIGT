#include "physics/Collision.h"
#include <algorithm>
#include <limits>

namespace zenigh {

bool CollideBoxBox(const Vec3& ca, const Vec3& ha, const Vec3& cb, const Vec3& hb, Contact& out) {
    const Vec3 d = cb - ca;
    const float ox = ha.x + hb.x - std::fabs(d.x);
    const float oy = ha.y + hb.y - std::fabs(d.y);
    const float oz = ha.z + hb.z - std::fabs(d.z);
    if (ox <= 0.0f || oy <= 0.0f || oz <= 0.0f) return false;
    if (ox <= oy && ox <= oz)      out = {{d.x < 0 ? -1.0f : 1.0f, 0, 0}, ox};
    else if (oy <= oz)             out = {{0, d.y < 0 ? -1.0f : 1.0f, 0}, oy};
    else                           out = {{0, 0, d.z < 0 ? -1.0f : 1.0f}, oz};
    return true;
}

bool CollideSphereSphere(const Vec3& ca, float ra, const Vec3& cb, float rb, Contact& out) {
    const Vec3 d = cb - ca;
    const float r = ra + rb;
    const float dist2 = LengthSq(d);
    if (dist2 >= r * r) return false;
    const float dist = std::sqrt(dist2);
    out.normal = dist > 1e-8f ? d * (1.0f / dist) : Vec3{0, 1, 0};
    out.penetration = r - dist;
    return true;
}

bool CollideSphereBox(const Vec3& cs, float r, const Vec3& cb, const Vec3& hb, Contact& out) {
    const Vec3 rel = cs - cb;
    const Vec3 closest{std::clamp(rel.x, -hb.x, hb.x), std::clamp(rel.y, -hb.y, hb.y),
                       std::clamp(rel.z, -hb.z, hb.z)};
    const Vec3 diff = rel - closest;            // de la boîte vers la sphère
    const float dist2 = LengthSq(diff);
    if (dist2 > 1e-12f) {
        if (dist2 >= r * r) return false;
        const float dist = std::sqrt(dist2);
        out.normal = -(diff * (1.0f / dist));   // de la sphère (A) vers la boîte (B)
        out.penetration = r - dist;
        return true;
    }
    // Centre de la sphère dans la boîte : sortie par la face la plus proche.
    const float px = hb.x - std::fabs(rel.x), py = hb.y - std::fabs(rel.y), pz = hb.z - std::fabs(rel.z);
    Vec3 n; float depth;
    if (px <= py && px <= pz)      { n = {rel.x < 0 ? 1.0f : -1.0f, 0, 0}; depth = px; }
    else if (py <= pz)             { n = {0, rel.y < 0 ? 1.0f : -1.0f, 0}; depth = py; }
    else                           { n = {0, 0, rel.z < 0 ? 1.0f : -1.0f}; depth = pz; }
    out.normal = n;                              // pousse la sphère hors de la boîte
    out.penetration = depth + r;
    return true;
}

bool RayBox(const Ray& ray, const Vec3& center, const Vec3& half, float maxDist, float& t, Vec3& normal) {
    const Vec3 dir = Normalized(ray.direction);
    if (LengthSq(dir) == 0.0f) return false;
    const float o[3] = {ray.origin.x - center.x, ray.origin.y - center.y, ray.origin.z - center.z};
    const float d[3] = {dir.x, dir.y, dir.z};
    const float h[3] = {half.x, half.y, half.z};
    float tmin = 0.0f, tmax = maxDist;
    int axis = -1; float sign = 0.0f;
    for (int i = 0; i < 3; ++i) {
        if (std::fabs(d[i]) < 1e-12f) {
            if (std::fabs(o[i]) > h[i]) return false;   // parallèle et hors de la dalle
            continue;
        }
        float t1 = (-h[i] - o[i]) / d[i], t2 = (h[i] - o[i]) / d[i];
        float s = -1.0f;                                  // face d'entrée : côté négatif
        if (t1 > t2) { std::swap(t1, t2); s = 1.0f; }
        if (t1 > tmin) { tmin = t1; axis = i; sign = s; }
        tmax = std::min(tmax, t2);
        if (tmin > tmax) return false;
    }
    t = tmin;
    if (axis < 0) { normal = -dir; return true; }         // origine dans la boîte
    Vec3 n{};
    (axis == 0 ? n.x : axis == 1 ? n.y : n.z) = sign;
    normal = n;
    return true;
}

bool RaySphere(const Ray& ray, const Vec3& center, float radius, float maxDist, float& t, Vec3& normal) {
    const Vec3 dir = Normalized(ray.direction);
    if (LengthSq(dir) == 0.0f) return false;
    const Vec3 m = ray.origin - center;
    const float b = Dot(m, dir);
    const float c = Dot(m, m) - radius * radius;
    if (c > 0.0f && b > 0.0f) return false;              // devant et qui s'éloigne
    const float disc = b * b - c;
    if (disc < 0.0f) return false;
    float hit = -b - std::sqrt(disc);
    if (hit < 0.0f) hit = 0.0f;                           // origine dans la sphère
    if (hit > maxDist) return false;
    t = hit;
    const Vec3 p = ray.origin + dir * hit;
    normal = hit > 0.0f ? Normalized(p - center) : -dir;
    return true;
}

} // namespace zenigh
