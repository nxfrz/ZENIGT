#pragma once
// Mathématiques du moteur : vecteurs, matrice 4x4 colonne-major (comme Vulkan/GLSL),
// caméra perspective à profondeur [0,1] (convention Vulkan), transformations.
// Aucune dépendance externe (pas de GLM) : tout est testé par tests/MathTests.cpp.

#include <cmath>
#include <cstddef>

namespace zenigh {

constexpr float kPi = 3.14159265358979323846f;
constexpr float kDegToRad = kPi / 180.0f;
constexpr float kRadToDeg = 180.0f / kPi;

// ---------------------------------------------------------------------------
// Vec2
// ---------------------------------------------------------------------------
struct Vec2 {
    float x = 0.0f, y = 0.0f;
    friend bool operator==(const Vec2&, const Vec2&) = default;
};

inline Vec2 operator+(const Vec2& a, const Vec2& b) { return {a.x + b.x, a.y + b.y}; }
inline Vec2 operator-(const Vec2& a, const Vec2& b) { return {a.x - b.x, a.y - b.y}; }
inline Vec2 operator*(const Vec2& a, float s) { return {a.x * s, a.y * s}; }
inline Vec2 operator*(float s, const Vec2& a) { return a * s; }

// ---------------------------------------------------------------------------
// Vec3
// ---------------------------------------------------------------------------
struct Vec3 {
    float x = 0.0f, y = 0.0f, z = 0.0f;
    friend bool operator==(const Vec3&, const Vec3&) = default;
};

inline Vec3 operator+(const Vec3& a, const Vec3& b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline Vec3 operator-(const Vec3& a, const Vec3& b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline Vec3 operator*(const Vec3& a, float s) { return {a.x * s, a.y * s, a.z * s}; }
inline Vec3 operator*(float s, const Vec3& a) { return a * s; }
inline Vec3 operator/(const Vec3& a, float s) { return {a.x / s, a.y / s, a.z / s}; }
// Produit composante par composante (couleurs, éclairage).
inline Vec3 Mul(const Vec3& a, const Vec3& b) { return {a.x * b.x, a.y * b.y, a.z * b.z}; }
inline Vec3 operator-(const Vec3& a) { return {-a.x, -a.y, -a.z}; }
inline Vec3& operator+=(Vec3& a, const Vec3& b) { a = a + b; return a; }
inline Vec3& operator-=(Vec3& a, const Vec3& b) { a = a - b; return a; }
inline Vec3& operator*=(Vec3& a, float s) { a = a * s; return a; }

inline float Dot(const Vec3& a, const Vec3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline Vec3 Cross(const Vec3& a, const Vec3& b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
inline float LengthSq(const Vec3& a) { return Dot(a, a); }
inline float Length(const Vec3& a) { return std::sqrt(Dot(a, a)); }
// Vecteur nul si la longueur est quasi nulle (jamais de NaN).
inline Vec3 Normalized(const Vec3& a) {
    const float l = Length(a);
    return l > 1e-12f ? a * (1.0f / l) : Vec3{};
}
inline Vec3 Lerp(const Vec3& a, const Vec3& b, float t) { return a + (b - a) * t; }
inline Vec3 Abs(const Vec3& a) { return {std::fabs(a.x), std::fabs(a.y), std::fabs(a.z)}; }
inline Vec3 Min(const Vec3& a, const Vec3& b) {
    return {a.x < b.x ? a.x : b.x, a.y < b.y ? a.y : b.y, a.z < b.z ? a.z : b.z};
}
inline Vec3 Max(const Vec3& a, const Vec3& b) {
    return {a.x > b.x ? a.x : b.x, a.y > b.y ? a.y : b.y, a.z > b.z ? a.z : b.z};
}
inline float Clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

// ---------------------------------------------------------------------------
// Vec4 (couleurs et coordonnées homogènes)
// ---------------------------------------------------------------------------
struct Vec4 {
    float x = 0.0f, y = 0.0f, z = 0.0f, w = 0.0f;
    friend bool operator==(const Vec4&, const Vec4&) = default;
};

inline Vec4 operator+(const Vec4& a, const Vec4& b) { return {a.x + b.x, a.y + b.y, a.z + b.z, a.w + b.w}; }
inline Vec4 operator-(const Vec4& a, const Vec4& b) { return {a.x - b.x, a.y - b.y, a.z - b.z, a.w - b.w}; }
inline Vec4 operator*(const Vec4& a, float s) { return {a.x * s, a.y * s, a.z * s, a.w * s}; }
inline Vec4 operator*(float s, const Vec4& a) { return a * s; }
inline Vec4 Lerp(const Vec4& a, const Vec4& b, float t) {
    return {a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t, a.w + (b.w - a.w) * t};
}

// ---------------------------------------------------------------------------
// Mat4 : stockage colonne-major (m[colonne * 4 + ligne]), compatible GLSL/Vulkan.
// C = A * B applique B puis A (produit matriciel classique).
// ---------------------------------------------------------------------------
struct Mat4 {
    float m[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};

    float& At(int row, int col) { return m[col * 4 + row]; }
    float At(int row, int col) const { return m[col * 4 + row]; }

    static Mat4 Identity() { return Mat4{}; }
    static Mat4 Zero() { Mat4 r; for (float& v : r.m) v = 0.0f; return r; }

    static Mat4 Translation(const Vec3& t) {
        Mat4 r;
        r.m[12] = t.x; r.m[13] = t.y; r.m[14] = t.z;
        return r;
    }
    static Mat4 Scale(const Vec3& s) {
        Mat4 r;
        r.m[0] = s.x; r.m[5] = s.y; r.m[10] = s.z;
        return r;
    }
    static Mat4 Scale(float s) { return Scale({s, s, s}); }
    static Mat4 RotationX(float rad) {
        Mat4 r;
        const float c = std::cos(rad), s = std::sin(rad);
        r.m[5] = c; r.m[6] = s; r.m[9] = -s; r.m[10] = c;
        return r;
    }
    static Mat4 RotationY(float rad) {
        Mat4 r;
        const float c = std::cos(rad), s = std::sin(rad);
        r.m[0] = c; r.m[2] = -s; r.m[8] = s; r.m[10] = c;
        return r;
    }
    static Mat4 RotationZ(float rad) {
        Mat4 r;
        const float c = std::cos(rad), s = std::sin(rad);
        r.m[0] = c; r.m[1] = s; r.m[4] = -s; r.m[5] = c;
        return r;
    }
    // R = Rz * Ry * Rx (lacet, tangage, roulis). Angles en degrés, comme Transform.
    static Mat4 RotationEulerDeg(const Vec3& degrees) {
        return RotationZ(degrees.z * kDegToRad) * RotationY(degrees.y * kDegToRad) *
               RotationX(degrees.x * kDegToRad);
    }
    // Matrice affine complète : translation * rotation * échelle (TRS).
    static Mat4 Trs(const Vec3& position, const Vec3& rotationDeg, const Vec3& scale) {
        return Translation(position) * RotationEulerDeg(rotationDeg) * Scale(scale);
    }
    // Caméra perspective main droite, profondeur dans [0,1] (Vulkan).
    // La caméra regarde vers -Z : w_clip = -z_eye, donc positif pour un point
    // devant. Formulaire exact : m[3][2] = -1, m[2][2] = f/(n-f), m[2][3] = nf/(n-f).
    static Mat4 Perspective(float fovYRad, float aspect, float nearZ, float farZ) {
        Mat4 r = Zero();
        const float f = 1.0f / std::tan(fovYRad * 0.5f);
        r.At(0, 0) = f / (aspect > 1e-6f ? aspect : 1e-6f);
        r.At(1, 1) = f;
        r.At(2, 2) = farZ / (nearZ - farZ);
        r.At(3, 2) = -1.0f;
        r.At(2, 3) = nearZ * farZ / (nearZ - farZ);
        return r;
    }
    // Vue regardant de eye vers center, main droite.
    static Mat4 LookAt(const Vec3& eye, const Vec3& center, const Vec3& up) {
        const Vec3 f = Normalized(center - eye);
        // Repère main droite : droite = up x forward (avec forward regardant vers
        // la cible). cross(forward, up) donnerait la GAUCHE pour cette convention.
        Vec3 s = Cross(up, f);
        if (LengthSq(s) < 1e-12f) s = Cross(Vec3{0, 0, 1}, f);   // up colinéaire : repli
        s = Normalized(s);
        const Vec3 u = Cross(f, s);
        // Colonne-major : ligne r, colonne c => m[c * 4 + r].
        Mat4 r;
        r.At(0, 0) = s.x;   r.At(0, 1) = s.y;   r.At(0, 2) = s.z;   r.At(0, 3) = -Dot(s, eye);
        r.At(1, 0) = u.x;   r.At(1, 1) = u.y;   r.At(1, 2) = u.z;   r.At(1, 3) = -Dot(u, eye);
        r.At(2, 0) = -f.x;  r.At(2, 1) = -f.y;  r.At(2, 2) = -f.z;  r.At(2, 3) = Dot(f, eye);
        r.At(3, 0) = 0.0f;  r.At(3, 1) = 0.0f;  r.At(3, 2) = 0.0f;  r.At(3, 3) = 1.0f;
        return r;
    }
    // Projection orthographique (vue 2D / éditeur).
    static Mat4 Ortho(float left, float right, float bottom, float top, float nearZ, float farZ) {
        Mat4 r;
        const float rl = right - left, tb = top - bottom, fn = farZ - nearZ;
        r.m[0] = 2.0f / rl;
        r.m[5] = 2.0f / tb;
        r.m[10] = -1.0f / fn;
        r.m[12] = -(right + left) / rl;
        r.m[13] = -(top + bottom) / tb;
        r.m[14] = -nearZ / fn;
        return r;
    }

    Mat4 operator*(const Mat4& b) const {
        Mat4 r = Zero();
        for (int col = 0; col < 4; ++col)
            for (int row = 0; row < 4; ++row) {
                float sum = 0.0f;
                for (int k = 0; k < 4; ++k) sum += m[k * 4 + row] * b.m[col * 4 + k];
                r.m[col * 4 + row] = sum;
            }
        return r;
    }
    Vec4 operator*(const Vec4& v) const {
        return {m[0] * v.x + m[4] * v.y + m[8] * v.z + m[12] * v.w,
                m[1] * v.x + m[5] * v.y + m[9] * v.z + m[13] * v.w,
                m[2] * v.x + m[6] * v.y + m[10] * v.z + m[14] * v.w,
                m[3] * v.x + m[7] * v.y + m[11] * v.z + m[15] * v.w};
    }
    // Point transformé (affine) : ignore la coordonnée w.
    Vec3 TransformPoint(const Vec3& p) const {
        return {m[0] * p.x + m[4] * p.y + m[8] * p.z + m[12],
                m[1] * p.x + m[5] * p.y + m[9] * p.z + m[13],
                m[2] * p.x + m[6] * p.y + m[10] * p.z + m[14]};
    }
    // Transformation de point homogène avec division par w (projection).
    bool TransformPointPerspective(const Vec3& p, Vec3& out, float& w) const {
        const Vec4 r = *this * Vec4{p.x, p.y, p.z, 1.0f};
        w = r.w;
        if (std::fabs(r.w) < 1e-9f) return false;
        out = {r.x / r.w, r.y / r.w, r.z / r.w};
        return true;
    }
    // Direction : ignore la translation.
    Vec3 TransformDirection(const Vec3& d) const {
        return {m[0] * d.x + m[4] * d.y + m[8] * d.z,
                m[1] * d.x + m[5] * d.y + m[9] * d.z,
                m[2] * d.x + m[6] * d.y + m[10] * d.z};
    }
    Mat4 Transposed() const {
        Mat4 r;
        for (int row = 0; row < 4; ++row)
            for (int col = 0; col < 4; ++col) r.m[col * 4 + row] = m[row * 4 + col];
        return r;
    }
    // Inverse par Gauss-Jordan avec pivot partiel. Retourne l'identité si singulière.
    Mat4 Inverse() const {
        float a[4][8];
        for (int row = 0; row < 4; ++row) {
            for (int col = 0; col < 4; ++col) a[row][col] = m[col * 4 + row];
            for (int col = 0; col < 4; ++col) a[row][4 + col] = (row == col) ? 1.0f : 0.0f;
        }
        for (int col = 0; col < 4; ++col) {
            int pivot = col;
            for (int row = col + 1; row < 4; ++row)
                if (std::fabs(a[row][col]) > std::fabs(a[pivot][col])) pivot = row;
            if (std::fabs(a[pivot][col]) < 1e-12f) return Mat4::Identity();
            if (pivot != col)
                for (int k = 0; k < 8; ++k) {
                    const float t = a[col][k];
                    a[col][k] = a[pivot][k];
                    a[pivot][k] = t;
                }
            const float inv = 1.0f / a[col][col];
            for (int k = 0; k < 8; ++k) a[col][k] *= inv;
            for (int row = 0; row < 4; ++row) {
                if (row == col) continue;
                const float f = a[row][col];
                if (f == 0.0f) continue;
                for (int k = 0; k < 8; ++k) a[row][k] -= f * a[col][k];
            }
        }
        Mat4 r;
        for (int row = 0; row < 4; ++row)
            for (int col = 0; col < 4; ++col) r.m[col * 4 + row] = a[row][4 + col];
        return r;
    }
};

// Matrice 3x3 (normales, rotations pures) stockée par lignes.
struct Mat3 {
    float m[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};

    Vec3 operator*(const Vec3& v) const {
        return {m[0] * v.x + m[1] * v.y + m[2] * v.z,
                m[3] * v.x + m[4] * v.y + m[5] * v.z,
                m[6] * v.x + m[7] * v.y + m[8] * v.z};
    }
    // Extrait la rotation 3x3 d'une matrice 4x4 affine (transformation LINÉAIRE
    // complète, échelles comprises).
    static Mat3 FromMat4(const Mat4& mat) {
        Mat3 r;
        for (int row = 0; row < 3; ++row)
            for (int col = 0; col < 3; ++col) r.m[row * 3 + col] = mat.At(row, col);
        return r;
    }
    // Matrice des normales = transposée de l'inverse de la partie 3x3.
    // Indispensable avec une mise à l'échelle non uniforme (ex. sol 24x1x24).
    static Mat3 NormalMatrixFromMat4(const Mat4& mat) {
        const Mat4 inv = mat.Inverse();
        Mat3 r;
        for (int row = 0; row < 3; ++row) {
            for (int col = 0; col < 3; ++col) r.m[row * 3 + col] = inv.At(col, row);
            const float len = std::sqrt(r.m[row * 3] * r.m[row * 3] + r.m[row * 3 + 1] * r.m[row * 3 + 1] +
                                        r.m[row * 3 + 2] * r.m[row * 3 + 2]);
            if (len > 1e-9f)
                for (int col = 0; col < 3; ++col) r.m[row * 3 + col] /= len;
        }
        return r;
    }
};


// Quaternion unitaire (rotation 3D). Utilisé par la physique pour intégrer la
// vitesse angulaire sans singularité de gimbal : rotation += ω·dt en Euler est
// faux dès que plusieurs axes tournent simultanément.
struct Quat {
    float w = 1.0f, x = 0.0f, y = 0.0f, z = 0.0f;

    static Quat FromAxisAngle(const Vec3& axis, float radians) {
        const Vec3 n = Normalized(axis);
        const float h = radians * 0.5f, s = std::sin(h);
        return {std::cos(h), n.x * s, n.y * s, n.z * s};
    }
    static Quat FromEulerDeg(const Vec3& degrees) {
        // R = Rz * Ry * Rx, cohérent avec Mat4::RotationEulerDeg.
        const Vec3 r = degrees * kDegToRad;
        const Quat qx = FromAxisAngle({1, 0, 0}, r.x);
        const Quat qy = FromAxisAngle({0, 1, 0}, r.y);
        const Quat qz = FromAxisAngle({0, 0, 1}, r.z);
        return qz * qy * qx;
    }
    Vec3 ToEulerDeg() const {
        // Extraction ZYX (lacet, tangage, roulis) depuis la matrice.
        const Mat4 m = ToMatrix();
        const float sy = std::sqrt(m.At(0, 0) * m.At(0, 0) + m.At(1, 0) * m.At(1, 0));
        Vec3 e;
        if (sy > 1e-6f) {
            e.x = std::atan2(m.At(2, 1), m.At(2, 2));
            e.y = std::atan2(-m.At(2, 0), sy);
            e.z = std::atan2(m.At(1, 0), m.At(0, 0));
        } else {
            e.x = std::atan2(-m.At(1, 2), m.At(1, 1));
            e.y = std::atan2(-m.At(2, 0), sy);
            e.z = 0.0f;
        }
        return e * kRadToDeg;
    }
    Mat4 ToMatrix() const {
        Mat4 m;
        const float xx = x * x, yy = y * y, zz = z * z;
        const float xy = x * y, xz = x * z, yz = y * z;
        const float wx = w * x, wy = w * y, wz = w * z;
        m.At(0, 0) = 1 - 2 * (yy + zz); m.At(0, 1) = 2 * (xy - wz);     m.At(0, 2) = 2 * (xz + wy);
        m.At(1, 0) = 2 * (xy + wz);     m.At(1, 1) = 1 - 2 * (xx + zz); m.At(1, 2) = 2 * (yz - wx);
        m.At(2, 0) = 2 * (xz - wy);     m.At(2, 1) = 2 * (yz + wx);     m.At(2, 2) = 1 - 2 * (xx + yy);
        return m;
    }
    Quat Unit() const {
        const float len = std::sqrt(w * w + x * x + y * y + z * z);
        if (len < 1e-8f) return {};
        const float inv = 1.0f / len;
        return {w * inv, x * inv, y * inv, z * inv};
    }
    Quat operator*(const Quat& b) const {
        return {w * b.w - x * b.x - y * b.y - z * b.z,
                w * b.x + x * b.w + y * b.z - z * b.y,
                w * b.y - x * b.z + y * b.w + z * b.x,
                w * b.z + x * b.y - y * b.x + z * b.w};
    }
};

} // namespace zenigh
