#include "physics/Collision.h"
#include <algorithm>
#include <cmath>
#include <limits>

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
// Boîte/boîte : manifold multi-points par clipping de faces
// ---------------------------------------------------------------------------
namespace {

// Repère d'une boîte : axes + centre.
struct ObbFrame {
    Vec3 axes[3];
    Vec3 half;
    Vec3 center;
};

ObbFrame MakeFrame(const Vec3& c, const Vec3& h, const Rotation3& r) {
    return {{r.AxisX(), r.AxisY(), r.AxisZ()}, h, c};
}

// Trouve l'axe de plus faible recouvrement (SAT, 6 axes de faces) avec le
// signe orienté de A vers B.
bool BestSatAxis(const ObbFrame& A, const ObbFrame& B, Vec3& axis, float& overlap) {
    const Vec3 d = B.center - A.center;
    float best = std::numeric_limits<float>::max();
    Vec3 bestAxis{0, 1, 0};

    auto overlapOn = [&](const Vec3& n) {
        const float projA = A.half.x * std::fabs(Dot(A.axes[0], n)) +
                            A.half.y * std::fabs(Dot(A.axes[1], n)) +
                            A.half.z * std::fabs(Dot(A.axes[2], n));
        const float projB = B.half.x * std::fabs(Dot(B.axes[0], n)) +
                            B.half.y * std::fabs(Dot(B.axes[1], n)) +
                            B.half.z * std::fabs(Dot(B.axes[2], n));
        return projA + projB - std::fabs(Dot(d, n));
    };

    // SAT sur les 6 axes de faces. Les axes d'arêtes croisées sont volontairement
    // ignorés : pour deux boîtes presque parallèles (un cube posé à 10° sur le
    // sol), Cross(a, b) est numériquement instable et renvoie un recouvrement
    // artificiellement faible (0,005 au lieu de 0,014), ce qui faisait « léviter »
    // un cube sur un coin. Les 6 axes de faces sont exacts pour les boîtes
    // axis-alignées et très robustes sinon ; les contacts obliques sont approchés
    // par la face la moins pénétrante, suffisant pour faire basculer un cube.
    for (const Vec3& a : A.axes) {
        const float o = overlapOn(a);
        if (o <= 0.0f) return false;
        if (o < best) { best = o; bestAxis = Dot(d, a) < 0.0f ? -a : a; }
    }
    for (const Vec3& b : B.axes) {
        const float o = overlapOn(b);
        if (o <= 0.0f) return false;
        if (o < best) { best = o; bestAxis = Dot(d, b) < 0.0f ? -b : b; }
    }
    if (best == std::numeric_limits<float>::max()) return false;
    axis = bestAxis;
    overlap = best;
    return true;
}


// Indice de l'axe de la boîte le plus proche de la normale (0=x,1=y,2=z).
int FaceAxis(const ObbFrame& f, const Vec3& n) {
    int best = 0;
    float bestDot = -2.0f;
    for (int i = 0; i < 3; ++i) {
        const float d = std::fabs(Dot(f.axes[i], n));
        if (d > bestDot) { bestDot = d; best = i; }
    }
    return best;
}

// Sommets d'une face de la boîte (4 points), orientés dans le sens direct.
void FaceVerts(const ObbFrame& f, int axis, float sign, Vec3 out[4]) {
    const int u = (axis + 1) % 3, v = (axis + 2) % 3;
    const Vec3 h = f.half;                       // Vec3 n'a pas d'operator[]
    const float halfs[3] = {h.x, h.y, h.z};
    const Vec3 center = f.center + f.axes[axis] * (sign * halfs[axis]);
    const float hu = halfs[u], hv = halfs[v];
    out[0] = center - f.axes[u] * hu - f.axes[v] * hv;
    out[1] = center + f.axes[u] * hu - f.axes[v] * hv;
    out[2] = center + f.axes[u] * hu + f.axes[v] * hv;
    out[3] = center - f.axes[u] * hu + f.axes[v] * hv;
}

// Sutherland-Hodgman : garde le polygone du côté `Dot(p, n) <= offset`.
int ClipPoly(const Vec3 in[8], int count, const Vec3& n, float offset, Vec3 out[8]) {
    int written = 0;
    for (int i = 0; i < count; ++i) {
        const Vec3& cur = in[i];
        const Vec3& next = in[(i + 1) % count];
        const float dc = Dot(cur, n) - offset;
        const float dn = Dot(next, n) - offset;
        if (dc <= 0.0f) out[written++] = cur;
        if ((dc < 0.0f && dn > 0.0f) || (dc > 0.0f && dn < 0.0f)) {
            const float t = dc / (dc - dn);
            out[written++] = cur + (next - cur) * t;
        }
        if (written >= 8) break;
    }
    return written;
}

// Sommet de la boîte le plus avancé dans la direction `dir` (support mapping).
Vec3 SupportPoint(const ObbFrame& f, const Vec3& dir) {
    Vec3 p = f.center;
    const float halfs[3] = {f.half.x, f.half.y, f.half.z};
    for (int i = 0; i < 3; ++i) {
        const float s = Dot(f.axes[i], dir) >= 0.0f ? 1.0f : -1.0f;
        p += f.axes[i] * (halfs[i] * s);
    }
    return p;
}

} // namespace

bool CollideObbObbManifold(const Vec3& ca, const Vec3& ha, const Rotation3& ra, const Vec3& cb,
                           const Vec3& hb, const Rotation3& rb, Manifold& out) {
    const ObbFrame A = MakeFrame(ca, ha, ra);
    const ObbFrame B = MakeFrame(cb, hb, rb);

    Vec3 axis{0, 1, 0};
    float overlap = 0.0f;
    if (!BestSatAxis(A, B, axis, overlap)) return false;

    // Clipping uniquement quand l'axe est une face (pas une arête croisée) :
    // sinon on retombe sur un seul point au centre (cas rare, contacts obliques).
    const int axisA = FaceAxis(A, axis);
    const int axisB = FaceAxis(B, axis);
    const float faceA = std::fabs(Dot(A.axes[axisA], axis));
    const float faceB = std::fabs(Dot(B.axes[axisB], axis));
    if (faceA < 0.95f && faceB < 0.95f) {
        // Contact par une arête : le point au milieu des centres ne crée aucun
        // couple, un cube posé sur un coin resterait alors en lévitation. On
        // prend le point de support réel : sommet de A le plus avancé vers B et
        // sommet de B le plus avancé vers A, moyennés.
        out.normal = axis;
        out.penetration = overlap;
        out.count = 1;
        out.points[0] = 0.5f * (SupportPoint(A, axis) + SupportPoint(B, -axis));
        out.depths[0] = overlap;
        return true;
    }

    // La face de référence doit être la plus PETITE des deux (Box2D/Bullet) :
    // si on prenait la plus grande (le sol), la face incidente (le cube) serait
    // entièrement contenue dans le polygone de référence et le clipping
    // dégénérerait en un seul point. En prenant la petite face (le cube), le
    // clipping de la face du sol donne les 4 coins d'appui.
    const float areaA = (axisA == 0 ? ha.y * ha.z : axisA == 1 ? ha.x * ha.z : ha.x * ha.y);
    const float areaB = (axisB == 0 ? hb.y * hb.z : axisB == 1 ? hb.x * hb.z : hb.x * hb.y);
    const bool aIsReference = areaA <= areaB;
    const ObbFrame& ref = aIsReference ? A : B;
    const ObbFrame& inc = aIsReference ? B : A;
    const int refAxis = aIsReference ? axisA : axisB;
    const Vec3 n = axis;                                 // de A vers B
    // La face de référence est celle dont la normale extérieure pointe vers
    // l'autre boîte, c'est-à-dire exactement `axis`. Son signe dépend donc de
    // l'orientation de l'axe de la boîte, pas du rôle référence/incidente.
    const int incAxis = aIsReference ? axisB : axisA;
    // Normale extérieure de la face de référence : elle doit pointer vers
    // l'autre boîte. Si la référence est A, c'est `axis` ; si c'est B, c'est
    // `-axis`. La face incidente est celle qui lui fait face.
    const Vec3 refOut = aIsReference ? axis : axis * -1.0f;
    const float refSign = Dot(refOut, ref.axes[refAxis]) < 0.0f ? -1.0f : 1.0f;
    const float incSign = Dot(refOut, inc.axes[incAxis]) < 0.0f ? 1.0f : -1.0f;

    Vec3 refFace[4];
    FaceVerts(ref, refAxis, refSign, refFace);
    Vec3 incFace[4];
    FaceVerts(inc, incAxis, incSign, incFace);

    // Profondeur mesurée vers l'intérieur de la boîte de référence : un point
    // incident est pénétré quand il se trouve derrière la face de référence.
    const Vec3 inward = ref.axes[refAxis] * (refSign * -1.0f);

    // Clip de la face incidente par les 4 plans latéraux de la face de référence.
    Vec3 poly[8], tmp[8];
    std::copy(incFace, incFace + 4, poly);
    int count = 4;
    // Les 4 plans latéraux du quadrilatère de référence. Comme la face est un
    // rectangle et que l'on connaît déjà son centre et ses deux axes, on clippe
    // directement sur ses deux directions : robuste et sans dépendre de
    // l'orientation des sommets.
    {
        const int u = (refAxis + 1) % 3, v = (refAxis + 2) % 3;
        const Vec3 h = ref.half;
        const float halfs[3] = {h.x, h.y, h.z};
        const Vec3 axesH[3] = {ref.axes[0], ref.axes[1], ref.axes[2]};
        count = ClipPoly(poly, count, axesH[u], Dot(ref.center, axesH[u]) + halfs[u], tmp);
        std::copy(tmp, tmp + count, poly);
        count = ClipPoly(poly, count, axesH[u] * -1.0f, -Dot(ref.center, axesH[u]) + halfs[u], tmp);
        std::copy(tmp, tmp + count, poly);
        count = ClipPoly(poly, count, axesH[v], Dot(ref.center, axesH[v]) + halfs[v], tmp);
        std::copy(tmp, tmp + count, poly);
        count = ClipPoly(poly, count, axesH[v] * -1.0f, -Dot(ref.center, axesH[v]) + halfs[v], tmp);
        std::copy(tmp, tmp + count, poly);
    }

    out.normal = n;
    out.count = 0;
    out.penetration = overlap;
    for (int i = 0; i < count && out.count < 4; ++i) {
        // Ne garder que les points sous la face de référence (pénétrés). La
        // profondeur est bornée par la pénétration SAT : au-delà, le point est
        // une imprécision du clipping, pas un vrai contact.
        const float depth = Dot(poly[i] - refFace[0], inward);
        if (depth < 0.0f) continue;
        if (depth > overlap + 1e-3f) continue;
        out.points[out.count] = poly[i];
        out.depths[out.count] = depth;
        ++out.count;
    }
    if (out.count == 0) {
        // Polygone entièrement au-dessus : contact par l'arête la plus proche.
        out.normal = axis;
        out.penetration = overlap;
        out.count = 1;
        out.points[0] = (A.center + B.center) * 0.5f;
        out.depths[0] = overlap;
    }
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
