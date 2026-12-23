// Small vector / matrix library. Column-major matrices, right-handed view space, reversed-Z projection.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace bc {

constexpr float kPi = 3.14159265358979f;
constexpr float kTau = 2.f * kPi;

struct Vec2 {
    float x = 0, y = 0;
    constexpr Vec2 operator+(Vec2 o) const { return {x + o.x, y + o.y}; }
    constexpr Vec2 operator-(Vec2 o) const { return {x - o.x, y - o.y}; }
    constexpr Vec2 operator*(float s) const { return {x * s, y * s}; }
    constexpr Vec2 operator/(float s) const { return {x / s, y / s}; }
    constexpr Vec2 operator-() const { return {-x, -y}; }
    constexpr Vec2& operator+=(Vec2 o) { x += o.x; y += o.y; return *this; }
};
constexpr float dot(Vec2 a, Vec2 b) { return a.x * b.x + a.y * b.y; }
inline float length(Vec2 v) { return std::sqrt(dot(v, v)); }
inline Vec2 normalize(Vec2 v) { const float l = length(v); return l > 1e-12f ? v / l : Vec2{}; }

struct Vec3 {
    float x = 0, y = 0, z = 0;
    constexpr Vec3 operator+(Vec3 o) const { return {x + o.x, y + o.y, z + o.z}; }
    constexpr Vec3 operator-(Vec3 o) const { return {x - o.x, y - o.y, z - o.z}; }
    constexpr Vec3 operator*(Vec3 o) const { return {x * o.x, y * o.y, z * o.z}; }
    constexpr Vec3 operator*(float s) const { return {x * s, y * s, z * s}; }
    constexpr Vec3 operator/(float s) const { return {x / s, y / s, z / s}; }
    constexpr Vec3 operator-() const { return {-x, -y, -z}; }
    constexpr Vec3& operator+=(Vec3 o) { x += o.x; y += o.y; z += o.z; return *this; }
    constexpr Vec3& operator-=(Vec3 o) { x -= o.x; y -= o.y; z -= o.z; return *this; }
    constexpr Vec3& operator*=(float s) { x *= s; y *= s; z *= s; return *this; }
    float& operator[](int i) { return i == 0 ? x : i == 1 ? y : z; }
    float operator[](int i) const { return i == 0 ? x : i == 1 ? y : z; }
};
constexpr float dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
constexpr Vec3 cross(Vec3 a, Vec3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline float length(Vec3 v) { return std::sqrt(dot(v, v)); }
inline Vec3 normalize(Vec3 v) { const float l = length(v); return l > 1e-12f ? v / l : Vec3{}; }

struct Vec4 {
    float x = 0, y = 0, z = 0, w = 0;
    constexpr Vec4() = default;
    constexpr Vec4(float x, float y, float z, float w) : x(x), y(y), z(z), w(w) {}
    constexpr Vec4(Vec3 v, float w) : x(v.x), y(v.y), z(v.z), w(w) {}
    constexpr Vec3 xyz() const { return {x, y, z}; }
    float& operator[](int i) { return i == 0 ? x : i == 1 ? y : i == 2 ? z : w; }
};
constexpr float dot(Vec4 a, Vec4 b) { return a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w; }

struct IVec3 {
    int x = 0, y = 0, z = 0;
    constexpr bool operator==(const IVec3&) const = default;
    constexpr IVec3 operator+(IVec3 o) const { return {x + o.x, y + o.y, z + o.z}; }
    constexpr IVec3 operator-(IVec3 o) const { return {x - o.x, y - o.y, z - o.z}; }
    constexpr Vec3 toVec() const { return {float(x), float(y), float(z)}; }
};

// Double precision positions: float has 1/256 block steps at 32 768 blocks, which is visible as camera jitter.
struct DVec3 {
    double x = 0, y = 0, z = 0;
    constexpr DVec3 operator+(DVec3 o) const { return {x + o.x, y + o.y, z + o.z}; }
    constexpr DVec3 operator+(Vec3 o) const { return {x + o.x, y + o.y, z + o.z}; }
    constexpr DVec3& operator+=(Vec3 o) { x += o.x; y += o.y; z += o.z; return *this; }
    constexpr Vec3 operator-(DVec3 o) const { return {float(x - o.x), float(y - o.y), float(z - o.z)}; }
    constexpr DVec3 operator-(Vec3 o) const { return {x - o.x, y - o.y, z - o.z}; }
    IVec3 floor() const { return {int(std::floor(x)), int(std::floor(y)), int(std::floor(z))}; }
};

struct Mat4 {
    float m[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    float& at(int col, int row) { return m[col * 4 + row]; }
    float at(int col, int row) const { return m[col * 4 + row]; }

    Mat4 operator*(const Mat4& b) const {
        Mat4 r;
        for (int c = 0; c < 4; ++c)
            for (int row = 0; row < 4; ++row) {
                float s = 0;
                for (int k = 0; k < 4; ++k) s += at(k, row) * b.at(c, k);
                r.at(c, row) = s;
            }
        return r;
    }
    Vec4 operator*(Vec4 v) const {
        return {m[0] * v.x + m[4] * v.y + m[8] * v.z + m[12] * v.w, m[1] * v.x + m[5] * v.y + m[9] * v.z + m[13] * v.w,
                m[2] * v.x + m[6] * v.y + m[10] * v.z + m[14] * v.w, m[3] * v.x + m[7] * v.y + m[11] * v.z + m[15] * v.w};
    }

    static Mat4 translate(Vec3 t) { Mat4 r; r.m[12] = t.x; r.m[13] = t.y; r.m[14] = t.z; return r; }
    static Mat4 scale(Vec3 s) { Mat4 r; r.m[0] = s.x; r.m[5] = s.y; r.m[10] = s.z; return r; }
    static Mat4 rotateX(float a) { Mat4 r; const float c = std::cos(a), s = std::sin(a); r.m[5] = c; r.m[6] = s; r.m[9] = -s; r.m[10] = c; return r; }
    static Mat4 rotateY(float a) { Mat4 r; const float c = std::cos(a), s = std::sin(a); r.m[0] = c; r.m[2] = -s; r.m[8] = s; r.m[10] = c; return r; }
    static Mat4 rotateZ(float a) { Mat4 r; const float c = std::cos(a), s = std::sin(a); r.m[0] = c; r.m[1] = s; r.m[4] = -s; r.m[5] = c; return r; }

    // Infinite far plane with reversed depth (1 at the near plane, 0 at infinity): keeps precision over kilometres.
    static Mat4 perspectiveReversed(float fovY, float aspect, float zNear) {
        Mat4 r;
        const float f = 1.f / std::tan(fovY * 0.5f);
        r.m[0] = f / aspect; r.m[5] = f; r.m[10] = 0; r.m[11] = -1; r.m[14] = zNear; r.m[15] = 0;
        return r;
    }
    static Mat4 ortho(float l, float r, float b, float t, float zn, float zf) {   // clip z in [0,1], 1 = near
        Mat4 o;
        o.m[0] = 2 / (r - l); o.m[5] = 2 / (t - b); o.m[10] = 1 / (zf - zn);
        o.m[12] = -(r + l) / (r - l); o.m[13] = -(t + b) / (t - b); o.m[14] = zf / (zf - zn);
        return o;
    }
    static Mat4 lookDir(Vec3 eye, Vec3 dir, Vec3 up) {
        const Vec3 f = normalize(dir), s = normalize(cross(f, up)), u = cross(s, f);
        Mat4 r;
        r.m[0] = s.x; r.m[4] = s.y; r.m[8] = s.z;  r.m[12] = -dot(s, eye);
        r.m[1] = u.x; r.m[5] = u.y; r.m[9] = u.z;  r.m[13] = -dot(u, eye);
        r.m[2] = -f.x; r.m[6] = -f.y; r.m[10] = -f.z; r.m[14] = dot(f, eye);
        return r;
    }
    Mat4 inverse() const;
};

struct AABB {
    Vec3 min, max;
    constexpr AABB shifted(Vec3 o) const { return {min + o, max + o}; }
    constexpr bool overlaps(const AABB& o) const {
        return min.x < o.max.x && max.x > o.min.x && min.y < o.max.y && max.y > o.min.y && min.z < o.max.z && max.z > o.min.z;
    }
};

constexpr float clamp01(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }
constexpr float lerp(float a, float b, float t) { return a + (b - a) * t; }
constexpr Vec3 lerp(Vec3 a, Vec3 b, float t) { return a + (b - a) * t; }
constexpr float smoothstep(float a, float b, float x) { const float t = clamp01((x - a) / (b - a)); return t * t * (3 - 2 * t); }
constexpr float remap(float x, float a, float b, float c, float d) { return c + (d - c) * clamp01((x - a) / (b - a)); }
inline int floorDiv(int a, int b) { const int q = a / b; return q * b > a ? q - 1 : (a % b != 0 && ((a < 0) != (b < 0))) ? q - 1 : q; }
inline int floorMod(int a, int b) { const int r = a % b; return r < 0 ? r + b : r; }
inline int ifloor(float v) { const int i = int(v); return v < float(i) ? i - 1 : i; }
inline float radians(float d) { return d * (kPi / 180.f); }
inline float smoothMin(float a, float b, float k) { const float h = std::max(k - std::fabs(a - b), 0.f) / k; return std::min(a, b) - h * h * k * 0.25f; }
inline float smoothMax(float a, float b, float k) { return -smoothMin(-a, -b, k); }

}  // namespace bc
