// Where the picture is taken from. Everything is drawn relative to the block the camera is in, so nothing trembles far
// away from the origin.
#pragma once
#include <array>

#include "core/math.h"

namespace bc {

struct View {
    DVec3 eye;
    IVec3 block;                  // floor(eye)
    Vec3 fract;                   // eye - block
    Mat4 viewProj;                // camera-relative, without jitter
    std::array<Vec4, 5> planes;   // left, right, bottom, top, near

    void set(DVec3 at, const Mat4& vp) {
        eye = at;
        block = at.floor();
        fract = at - DVec3{double(block.x), double(block.y), double(block.z)};
        viewProj = vp;
        auto row = [&](int i) { return Vec4{vp.m[i], vp.m[4 + i], vp.m[8 + i], vp.m[12 + i]}; };
        const Vec4 x = row(0), y = row(1), w = row(3);
        auto add = [](Vec4 a, Vec4 b, float s) { return Vec4{a.x + b.x * s, a.y + b.y * s, a.z + b.z * s, a.w + b.w * s}; };
        planes = {add(w, x, 1), add(w, x, -1), add(w, y, 1), add(w, y, -1), w};
    }
    // Is any part of a box (relative to the camera) inside the view?
    bool sees(Vec3 lo, Vec3 hi) const {
        for (const Vec4& p : planes)
            if (p.x * (p.x > 0 ? hi.x : lo.x) + p.y * (p.y > 0 ? hi.y : lo.y) + p.z * (p.z > 0 ? hi.z : lo.z) + p.w < 0) return false;
        return true;
    }
    Vec3 relative(int x, int y, int z) const { return {float(x - block.x) - fract.x, float(y - block.y) - fract.y, float(z - block.z) - fract.z}; }
};

}  // namespace bc
