#include <cmath>
#include <cstdio>
#include "TestUtil.h"
#include "math/Math.h"

using namespace zenigh;

static bool Near(float a, float b, float eps = 1e-4f) { return std::fabs(a - b) <= eps; }
static bool NearV(const Vec3& a, const Vec3& b, float eps = 1e-4f) {
    return Near(a.x, b.x, eps) && Near(a.y, b.y, eps) && Near(a.z, b.z, eps);
}

static void TestVectors() {
    const Vec3 a{1, 2, 3}, b{4, 5, 6};
    CHECK(NearV(a + b, {5, 7, 9}));
    CHECK(NearV(b - a, {3, 3, 3}));
    CHECK(NearV(a * 2.0f, {2, 4, 6}));
    CHECK(Near(Dot(a, b), 32.0f));
    CHECK(NearV(Cross({1, 0, 0}, {0, 1, 0}), {0, 0, 1}));
    CHECK(NearV(Cross({0, 1, 0}, {1, 0, 0}), {0, 0, -1}));
    CHECK(Near(Length(Vec3{3, 4, 0}), 5.0f));
    CHECK(NearV(Normalized(Vec3{0, 5, 0}), {0, 1, 0}));
    CHECK(NearV(Normalized(Vec3{}), {0, 0, 0}));            // jamais de NaN
    CHECK(NearV(Lerp(Vec3{0, 0, 0}, Vec3{10, 20, 0}, 0.5f), {5, 10, 0}));
    CHECK(NearV(Min({1, 5, -2}, {3, 2, -1}), {1, 2, -2}));
    CHECK(NearV(Max({1, 5, -2}, {3, 2, -1}), {3, 5, -1}));
    CHECK(NearV(Abs({-1, 2, -3}), {1, 2, 3}));
}

static void TestMatrices() {
    // Identité
    const Mat4 id = Mat4::Identity();
    const Vec3 p{1, 2, 3};
    CHECK(NearV(id.TransformPoint(p), p));

    // Translation / échelle
    const Mat4 t = Mat4::Translation({10, 0, 0});
    CHECK(NearV(t.TransformPoint(p), {11, 2, 3}));
    const Mat4 s = Mat4::Scale({2, 3, 4});
    CHECK(NearV(s.TransformPoint(p), {2, 6, 12}));
    CHECK(NearV(s.TransformDirection(p), {2, 6, 12}));      // direction : pas de translation

    // Composition : échelle puis translation
    const Mat4 combined = t * s;
    CHECK(NearV(combined.TransformPoint(p), {12, 6, 12}));

    // Rotations (sens trigonométrique, main droite)
    const Mat4 rx = Mat4::RotationX(kPi * 0.5f);
    CHECK(NearV(rx.TransformPoint({0, 1, 0}), {0, 0, 1}));
    const Mat4 ry = Mat4::RotationY(kPi * 0.5f);
    CHECK(NearV(ry.TransformPoint({1, 0, 0}), {0, 0, -1}));
    const Mat4 rz = Mat4::RotationZ(kPi * 0.5f);
    CHECK(NearV(rz.TransformPoint({1, 0, 0}), {0, 1, 0}));

    // Euler en degrés : 90° autour de Y
    const Mat4 euler = Mat4::RotationEulerDeg({0, 90, 0});
    CHECK(NearV(euler.TransformPoint({1, 0, 0}), {0, 0, -1}, 1e-3f));

    // TRS
    const Mat4 trs = Mat4::Trs({5, 0, 0}, {0, 0, 0}, {2, 2, 2});
    CHECK(NearV(trs.TransformPoint({1, 0, 0}), {7, 0, 0}));

    // Inverse : A * A^-1 = identité
    const Mat4 m = Mat4::Trs({3, -2, 7}, {20, 40, -10}, {2, 0.5f, 1.5f});
    const Mat4 inv = m.Inverse();
    const Vec3 wp = m.TransformPoint({1.3f, -2.2f, 0.7f});
    const Vec3 back = inv.TransformPoint(wp);
    CHECK(NearV(back, {1.3f, -2.2f, 0.7f}, 1e-3f));

    const Mat4 product = m * inv;
    CHECK(Near(product.At(0, 0), 1.0f, 1e-3f));
    CHECK(Near(product.At(1, 2), 0.0f, 1e-3f));

    // Matrice singulière : inverse = identité (pas de NaN)
    Mat4 singular = Mat4::Zero();
    CHECK(NearV(singular.Inverse().TransformPoint(p), p));
}

static void TestProjection() {
    // Perspective Vulkan : profondeur [0, 1]
    const Mat4 proj = Mat4::Perspective(60.0f * kDegToRad, 16.0f / 9.0f, 0.1f, 100.0f);
    Vec3 ndc;
    float w = 0.0f;
    // Convention : la caméra regarde vers -Z (espace vue). Un point devant a
    // donc z < 0 ; w = -z est positif. Le plan proche donne z_ndc = 0.
    CHECK(proj.TransformPointPerspective({0, 0, -0.1f}, ndc, w));
    CHECK(Near(ndc.z, 0.0f, 1e-3f) && w > 0.0f);
    // Le plan lointain donne z_ndc = 1.
    CHECK(proj.TransformPointPerspective({0, 0, -100.0f}, ndc, w));
    CHECK(Near(ndc.z, 1.0f, 1e-3f));
    // Un point au centre doit rester au centre.
    CHECK(proj.TransformPointPerspective({0, 0, -10.0f}, ndc, w));
    CHECK(Near(ndc.x, 0.0f) && Near(ndc.y, 0.0f));
    // Point derrière la caméra : w négatif (il sera clippé au plan proche).
    CHECK(proj.TransformPointPerspective({0, 0, 1.0f}, ndc, w));
    CHECK(w < 0.0f);

    // Ortho : projection 2D sans division perspective (w reste à 1).
    const Mat4 ortho = Mat4::Ortho(-1, 1, -1, 1, 0, 1);
    CHECK(ortho.TransformPointPerspective({0, 0, 0}, ndc, w) && Near(ndc.x, 0.0f) && Near(ndc.y, 0.0f));
    CHECK(ortho.TransformPointPerspective({1, 1, 0}, ndc, w) && Near(ndc.x, 1.0f) && Near(ndc.y, 1.0f));
    CHECK(std::fabs(w - 1.0f) < 1e-5f);
}

static void TestCamera() {
    const Vec3 eye{0, 0, -5};
    const Vec3 target{0, 0, 0};
    const Mat4 view = Mat4::LookAt(eye, target, {0, 1, 0});
    // La cible doit être devant la caméra : z négatif en espace vue
    const Vec3 center = view.TransformPoint(target);
    CHECK(Near(center.x, 0.0f) && Near(center.y, 0.0f));
    CHECK(center.z < -4.0f);
    // La caméra elle-même est à l'origine de l'espace vue
    const Vec3 origin = view.TransformPoint(eye);
    CHECK(NearV(origin, {0, 0, 0}));
    // Un objet à droite (x > 0) reste à droite en espace vue
    CHECK(view.TransformPoint({2, 0, 0}).x > 1.9f);
    // up colinéaire : pas de NaN
    const Mat4 degenerate = Mat4::LookAt(eye, target, {0, 0, 1});
    const Vec3 c2 = degenerate.TransformPoint(target);
    CHECK(std::isfinite(c2.x) && std::isfinite(c2.y) && std::isfinite(c2.z));
}

static void TestMat3() {
    const Mat4 rot = Mat4::RotationY(kPi * 0.5f);
    const Mat3 basis = Mat3::FromMat4(rot);
    const Vec3 r = basis * Vec3{1, 0, 0};
    CHECK(NearV(r, {0, 0, -1}, 1e-4f));
}

int main() {
    TestVectors();
    TestMatrices();
    TestProjection();
    TestCamera();
    TestMat3();
    return testutil::Finish("MathTests");
}
