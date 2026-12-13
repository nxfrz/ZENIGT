#include "physics/Collision.h"
#include <algorithm>
#include <cmath>

namespace zenigh {

AABB AabbOfObb(const Vec3& center, const Vec3& half, const Rotation3& rot) {
    const Vec3 ex = Abs(rot.AxisX()) * half.x;
    const Vec3 ey = Abs(rot.AxisY()) * half.y;
    const Vec3 ez = Abs(rot.AxisZ()) * half.z;
    const Vec3 extent = ex + ey + ez;
    return {center - extent, center + extent};
}

// ---------------------------------------------------------------------------
// Sphère / sphère
// ---------------------------------------------------------------------------
bool CollideSphereSphere(const Vec3& ca, float ra, const Vec3& cb, float rb, Contact& out) {
    const Vec3 d = cb - ca;
    const float r = ra + rb;
    const float dist2 = LengthSq(d);
    if (dist2 >= r * r) return false;
    const float dist = std::sqrt(dist2);
    out.normal = dist > 1e-8f ? d * (1.0f / dist) : Vec3{0, 1, 0};
    out.penetration = r - dist;
    out.point = ca + out.normal * (dist > 1e-8f ? dist - ra : -ra);
    return true;
}

// ---------------------------------------------------------------------------
// Sphère / boîte orientée
// ---------------------------------------------------------------------------
bool CollideSphereObb(const Vec3& cs, float r, const Vec3& cb, const Vec3& half, const Rotation3& rot,
                      Contact& out) {
    const Vec3 ax = rot.AxisX(), ay = rot.AxisY(), az = rot.AxisZ();
    const Vec3 rel = cs - cb;
    const Vec3 local{Dot(rel, ax), Dot(rel, ay), Dot(rel, az)};
    const Vec3 closest{std::clamp(local.x, -half.x, half.x), std::clamp(local.y, -half.y, half.y),
                       std::clamp(local.z, -half.z, half.z)};
    const Vec3 diff = local - closest;            // de la boîte vers la sphère (repère local)
    const float dist2 = LengthSq(diff);
    if (dist2 > 1e-12f) {
        if (dist2 >= r * r) return false;
        const float dist = std::sqrt(dist2);
        const Vec3 nLocal = diff * (1.0f / dist);
        const Vec3 nWorld = ax * nLocal.x + ay * nLocal.y + az * nLocal.z;
        out.normal = -nWorld;                    // de la sphère (A) vers la boîte (B)
        out.penetration = r - dist;
        out.point = cs - nWorld * r;
        return true;
    }
    // Centre de la sphère dans la boîte : sortie par la face la plus proche.
    const float px = half.x - std::fabs(local.x), py = half.y - std::fabs(local.y),
                pz = half.z - std::fabs(local.z);
    Vec3 nLocal;
    float depth;
    if (px <= py && px <= pz)      { nLocal = {local.x < 0 ? -1.0f : 1.0f, 0, 0}; depth = px; }
    else if (py <= pz)             { nLocal = {0, local.y < 0 ? -1.0f : 1.0f, 0}; depth = py; }
    else                           { nLocal = {0, 0, local.z < 0 ? -1.0f : 1.0f}; depth = pz; }
    out.normal = ax * nLocal.x + ay * nLocal.y + az * nLocal.z;   // pousse A hors de B
    out.penetration = depth + r;
    out.point = cb + (ax * closest.x + ay * closest.y + az * closest.z);
    return true;
}

// ---------------------------------------------------------------------------
// Boîte orientée / boîte orientée (SAT, 15 axes)
// ---------------------------------------------------------------------------
namespace {

bool SatAxis(const Vec3& axis, const Vec3& d, const Vec3& ha, const Rotation3& ra,
             const Vec3& hb, const Rotation3& rb, float& bestOverlap, Vec3& bestAxis) {
    const float lenSq = LengthSq(axis);
    if (lenSq < 1e-10f) return true;             // arêtes parallèles : axe dégénéré ignoré
    const Vec3 n = axis * (1.0f / std::sqrt(lenSq));
    const Vec3 ax = ra.AxisX(), ay = ra.AxisY(), az = ra.AxisZ();
    const Vec3 bx = rb.AxisX(), by = rb.AxisY(), bz = rb.AxisZ();
    const float raProj = ha.x * std::fabs(Dot(ax, n)) + ha.y * std::fabs(Dot(ay, n)) +
                         ha.z * std::fabs(Dot(az, n));
    const float rbProj = hb.x * std::fabs(Dot(bx, n)) + hb.y * std::fabs(Dot(by, n)) +
                         hb.z * std::fabs(Dot(bz, n));
    const float dist = Dot(d, n);
    const float overlap = raProj + rbProj - std::fabs(dist);
    if (overlap <= 0.0f) return false;
    if (overlap < bestOverlap) {
        bestOverlap = overlap;
        // L'axe pointe de A vers B.
        bestAxis = dist < 0.0f ? -n : n;
    }
    return true;
}

} // namespace

bool CollideObbObb(const Vec3& ca, const Vec3& ha, const Rotation3& ra, const Vec3& cb, const Vec3& hb,
                   const Rotation3& rb, Contact& out) {
    const Vec3 d = cb - ca;
    float best = std::numeric_limits<float>::max();
    Vec3 axis{0, 1, 0};

    const Vec3 aAxes[3] = {ra.AxisX(), ra.AxisY(), ra.AxisZ()};
    const Vec3 bAxes[3] = {rb.AxisX(), rb.AxisY(), rb.AxisZ()};

    for (const Vec3& a : aAxes)
        if (!SatAxis(a, d, ha, ra, hb, rb, best, axis)) return false;
    for (const Vec3& b : bAxes)
        if (!SatAxis(b, d, ha, ra, hb, rb, best, axis)) return false;
    for (const Vec3& a : aAxes)
        for (const Vec3& b : bAxes)
            if (!SatAxis(Cross(a, b), d, ha, ra, hb, rb, best, axis)) return false;

    out.normal = axis;
    out.penetration = best;
    // Point d'application approximatif : milieu des centres projeté sur la face.
    out.point = ca + d * 0.5f;
    return true;
}

// ---------------------------------------------------------------------------
// Capsules
// ---------------------------------------------------------------------------
namespace {
Vec3 ClosestPointOnSegment(const Vec3& p, const Vec3& a, const Vec3& b) {
    const Vec3 ab = b - a;
    const float lenSq = LengthSq(ab);
    if (lenSq < 1e-12f) return a;
    const float t = Clampf(Dot(p - a, ab) / lenSq, 0.0f, 1.0f);
    return a + ab * t;
}
} // namespace

bool CollideSphereCapsule(const Vec3& cs, float r, const Vec3& cc, float halfHeight, float cr,
                          Contact& out) {
    const Vec3 a{cc.x, cc.y - halfHeight, cc.z};
    const Vec3 b{cc.x, cc.y + halfHeight, cc.z};
    const Vec3 closest = ClosestPointOnSegment(cs, a, b);
    return CollideSphereSphere(cs, r, closest, cr, out);
}

bool CollideCapsuleCapsule(const Vec3& ca, float ha, float ra, const Vec3& cb, float hb, float rb,
                           Contact& out) {
    // Segments verticaux : la distance la plus courte se calcule en 2D XZ avec
    // recouvrement vertical. On approxime par les points les plus proches en Y.
    const float aLow = ca.y - ha, aHigh = ca.y + ha;
    const float bLow = cb.y - hb, bHigh = cb.y + hb;
    float ya = Clampf(cb.y, aLow, aHigh);
    Vec3 pa{ca.x, ya, ca.z};
    float yb = Clampf(ya, bLow, bHigh);
    Vec3 pb{cb.x, yb, cb.z};
    return CollideSphereSphere(pa, ra, pb, rb, out);
}

// ---------------------------------------------------------------------------
// Rayons
// ---------------------------------------------------------------------------
bool RayBox(const Ray& ray, const Vec3& center, const Vec3& half, float maxDist, float& t, Vec3& normal) {
    const Vec3 dir = Normalized(ray.direction);
    if (LengthSq(dir) == 0.0f) return false;
    const float o[3] = {ray.origin.x - center.x, ray.origin.y - center.y, ray.origin.z - center.z};
    const float d[3] = {dir.x, dir.y, dir.z};
    const float h[3] = {half.x, half.y, half.z};
    float tmin = 0.0f, tmax = maxDist;
    int axis = -1;
    float sign = 0.0f;
    for (int i = 0; i < 3; ++i) {
        if (std::fabs(d[i]) < 1e-12f) {
            if (std::fabs(o[i]) > h[i]) return false;   // parallèle et hors de la dalle
            continue;
        }
        float t1 = (-h[i] - o[i]) / d[i], t2 = (h[i] - o[i]) / d[i];
        float s = -1.0f;
        if (t1 > t2) { std::swap(t1, t2); s = 1.0f; }
        if (t1 > tmin) { tmin = t1; axis = i; sign = s; }
        tmax = std::min(tmax, t2);
        if (tmin > tmax) return false;
    }
    t = tmin;
    if (axis < 0) { normal = -dir; return true; }       // origine dans la boîte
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
    if (c > 0.0f && b > 0.0f) return false;             // devant et qui s'éloigne
    const float disc = b * b - c;
    if (disc < 0.0f) return false;
    float hit = -b - std::sqrt(disc);
    if (hit < 0.0f) hit = 0.0f;                          // origine dans la sphère
    if (hit > maxDist) return false;
    t = hit;
    const Vec3 p = ray.origin + dir * hit;
    normal = hit > 0.0f ? Normalized(p - center) : -dir;
    return true;
}

bool RayObb(const Ray& ray, const Vec3& center, const Vec3& half, const Rotation3& rot, float maxDist,
            float& t, Vec3& normal) {
    const Vec3 ax = rot.AxisX(), ay = rot.AxisY(), az = rot.AxisZ();
    const Vec3 rel = ray.origin - center;
    Ray local{{Dot(rel, ax), Dot(rel, ay), Dot(rel, az)},
              {Dot(ray.direction, ax), Dot(ray.direction, ay), Dot(ray.direction, az)}};
    Vec3 localNormal;
    if (!RayBox(local, Vec3{}, half, maxDist, t, localNormal)) return false;
    normal = ax * localNormal.x + ay * localNormal.y + az * localNormal.z;
    return true;
}

bool RayCapsule(const Ray& ray, const Vec3& center, float halfHeight, float radius, float maxDist,
                float& t, Vec3& normal) {
    const Vec3 dir = Normalized(ray.direction);
    if (LengthSq(dir) == 0.0f) return false;
    bool hit = false;
    float bestT = maxDist;
    Vec3 bestNormal{0, 1, 0};

    // Partie cylindrique : (ox + t dx)^2 + (oz + t dz)^2 = r^2 dans [y0, y1].
    const float ox = ray.origin.x - center.x, oz = ray.origin.z - center.z;
    const float a = dir.x * dir.x + dir.z * dir.z;
    if (a > 1e-12f) {
        const float b = 2.0f * (ox * dir.x + oz * dir.z);
        const float c = ox * ox + oz * oz - radius * radius;
        const float disc = b * b - 4.0f * a * c;
        if (disc >= 0.0f) {
            const float sq = std::sqrt(disc);
            for (float cand : {(-b - sq) / (2.0f * a), (-b + sq) / (2.0f * a)}) {
                if (cand < 0.0f || cand > bestT) continue;
                const float y = ray.origin.y + dir.y * cand;
                if (y < center.y - halfHeight || y > center.y + halfHeight) continue;
                bestT = cand;
                const Vec3 p{ray.origin.x + dir.x * cand, y, ray.origin.z + dir.z * cand};
                bestNormal = Normalized(Vec3{p.x - center.x, 0.0f, p.z - center.z});
                hit = true;
                break;
            }
        }
    }
    // Calottes sphériques.
    for (float sign : {-1.0f, 1.0f}) {
        const Vec3 capCenter{center.x, center.y + sign * halfHeight, center.z};
        float tt = 0.0f;
        Vec3 nn;
        if (RaySphere(ray, capCenter, radius, bestT, tt, nn)) {
            bestT = tt;
            bestNormal = nn;
            hit = true;
        }
    }
    if (hit) { t = bestT; normal = bestNormal; }
    return hit;
}

} // namespace zenigh
