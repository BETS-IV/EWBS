// Pure math, no game access: unit-tested on any machine (tests/test_math.cpp).
#pragma once
#include <cmath>

namespace ewbs {

struct Vec3 { float x, y, z; };
struct Vec2 { float x, y; };
struct Mat34 { float m[3][4]; }; // the game's Matrix3x4: row-major, translation in column 3
struct Mat44 { float m[16]; };   // the game's Matrix: row-major, column vectors

inline Vec3 operator+(Vec3 a, Vec3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline Vec3 operator-(Vec3 a, Vec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline Vec3 operator*(Vec3 a, float s) { return {a.x * s, a.y * s, a.z * s}; }
inline float Dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline Vec3 Normalized(Vec3 a) {
    float n=std::sqrt(Dot(a,a));
    return std::isfinite(n)&&n>1e-5f ? a*(1.f/n) : Vec3{};
}
inline Vec3 BasisToWorld(const Vec3 (&basis)[3],Vec3 local) {
    return basis[0]*local.x+basis[1]*local.y+basis[2]*local.z;
}
inline Vec3 WorldToBasis(const Vec3 (&basis)[3],Vec3 world) {
    return {Dot(world,basis[0]),Dot(world,basis[1]),Dot(world,basis[2])};
}

// A bone's world position: the entity's axes (times scale) and origin applied to the bone's translation.
inline Vec3 BoneWorld(Vec3 left, Vec3 up, Vec3 forward, float scale, Vec3 origin, const Mat34& bone)
{
    return origin + (left * bone.m[0][3] + up * bone.m[1][3] + forward * bone.m[2][3]) * scale;
}

// Where the shot line passes the body axis, in the ground plane. side > 0: on the body's `left` axis.
struct ShotSide { bool valid; float side; bool front; };

inline ShotSide ClassifyShot(Vec3 from, Vec3 hit, Vec3 axis, Vec3 left, Vec3 forward)
{
    const float dx = hit.x - from.x, dz = hit.z - from.z;
    const float len = std::sqrt(dx * dx + dz * dz);
    const float leftLen = std::sqrt(left.x * left.x + left.z * left.z);
    if (len < 0.05f || leftLen < 1e-4f) {
        return {false, 0.0f, false}; // explosion or point-blank: no usable direction
    }
    const float ux = dx / len, uz = dz / len;
    const float t = (axis.x - from.x) * ux + (axis.z - from.z) * uz;
    const float px = from.x + ux * t - axis.x, pz = from.z + uz * t - axis.z;
    return {true, (px * left.x + pz * left.z) / leftLen, ux * forward.x + uz * forward.z < 0.0f};
}

inline void Transform(const Mat44& a, const float v[4], float out[4])
{
    for (int r = 0; r < 4; ++r) {
        out[r] = a.m[4 * r] * v[0] + a.m[4 * r + 1] * v[1] + a.m[4 * r + 2] * v[2] + a.m[4 * r + 3] * v[3];
    }
}

// World -> window pixels (top-left origin). viewport = {x, y, width, height} with y from the bottom (OpenGL).
inline bool Project(const Mat44& view, const Mat44& proj, const int viewport[4], int windowHeight, Vec3 p, Vec2* out)
{
    const float world[4] = {p.x, p.y, p.z, 1.0f};
    float eye[4], clip[4];
    Transform(view, world, eye);
    Transform(proj, eye, clip);
    if (clip[3] <= 1e-4f) {
        return false;
    }
    out->x = viewport[0] + (clip[0] / clip[3] * 0.5f + 0.5f) * viewport[2];
    out->y = windowHeight - (viewport[1] + (clip[1] / clip[3] * 0.5f + 0.5f) * viewport[3]);
    return true;
}

} // namespace ewbs
