#include <cassert>
#include <cstdio>

#include "../src/core/Math.h"

using namespace ewbs;
static bool Near(float a, float b) { return std::fabs(a - b) < 1e-4f; }

int main()
{
    const Vec3 left{1, 0, 0}, up{0, 1, 0}, fwd{0, 0, 1}, at{2, 0, 3};
    Mat34 bone{};
    bone.m[0][3] = 0.2f;
    bone.m[1][3] = 1.0f;
    const Vec3 w = BoneWorld(left, up, fwd, 1.0f, at, bone);
    assert(Near(w.x, 2.2f) && Near(w.y, 1.0f) && Near(w.z, 3.0f));

    const Vec3 basis[3]={{0,0,1},{0,1,0},{-1,0,0}};
    const Vec3 local={.12f,.06f,.04f};
    const Vec3 roundtrip=WorldToBasis(basis,BasisToWorld(basis,local));
    assert(Near(roundtrip.x,local.x)&&Near(roundtrip.y,local.y)&&Near(roundtrip.z,local.z));

    // shooter in front, firing toward -z, passing 0.2 m along +left
    ShotSide s = ClassifyShot({2.2f, 1.47f, 8}, {2.2f, 1.47f, 3.2f}, at, left, fwd);
    assert(s.valid && s.front && Near(s.side, 0.2f));
    s = ClassifyShot({1.8f, 1.47f, -8}, {1.8f, 1.47f, 2.8f}, at, left, fwd);
    assert(s.valid && !s.front && Near(s.side, -0.2f));
    assert(!ClassifyShot(at, at, at, left, fwd).valid);

    // OpenGL perspective (row-major, column vectors), camera 10 m back on +z
    Mat44 view{{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, -10, 0, 0, 0, 1}};
    Mat44 proj{{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, -1, -0.2f, 0, 0, -1, 0}};
    const int vp[4] = {0, 0, 800, 600};
    Vec2 p;
    assert(Project(view, proj, vp, 600, {0, 0, 0}, &p) && Near(p.x, 400) && Near(p.y, 300));
    assert(Project(view, proj, vp, 600, {1, 1, 0}, &p) && p.x > 400 && p.y < 300); // right and up
    assert(!Project(view, proj, vp, 600, {0, 0, 20}, &p));                          // behind the camera
    std::puts("math tests passed");
}
