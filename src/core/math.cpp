#include "core/math.h"

namespace bc {

Mat4 Mat4::inverse() const {
    const float* a = m;
    const float s0 = a[0] * a[5] - a[1] * a[4], s1 = a[0] * a[6] - a[2] * a[4], s2 = a[0] * a[7] - a[3] * a[4];
    const float s3 = a[1] * a[6] - a[2] * a[5], s4 = a[1] * a[7] - a[3] * a[5], s5 = a[2] * a[7] - a[3] * a[6];
    const float c5 = a[10] * a[15] - a[11] * a[14], c4 = a[9] * a[15] - a[11] * a[13], c3 = a[9] * a[14] - a[10] * a[13];
    const float c2 = a[8] * a[15] - a[11] * a[12], c1 = a[8] * a[14] - a[10] * a[12], c0 = a[8] * a[13] - a[9] * a[12];
    const float det = s0 * c5 - s1 * c4 + s2 * c3 + s3 * c2 - s4 * c1 + s5 * c0;
    const float d = det != 0 ? 1.f / det : 0.f;
    Mat4 r;
    float* o = r.m;
    o[0] = (a[5] * c5 - a[6] * c4 + a[7] * c3) * d;    o[1] = (-a[1] * c5 + a[2] * c4 - a[3] * c3) * d;
    o[2] = (a[13] * s5 - a[14] * s4 + a[15] * s3) * d; o[3] = (-a[9] * s5 + a[10] * s4 - a[11] * s3) * d;
    o[4] = (-a[4] * c5 + a[6] * c2 - a[7] * c1) * d;   o[5] = (a[0] * c5 - a[2] * c2 + a[3] * c1) * d;
    o[6] = (-a[12] * s5 + a[14] * s2 - a[15] * s1) * d; o[7] = (a[8] * s5 - a[10] * s2 + a[11] * s1) * d;
    o[8] = (a[4] * c4 - a[5] * c2 + a[7] * c0) * d;    o[9] = (-a[0] * c4 + a[1] * c2 - a[3] * c0) * d;
    o[10] = (a[12] * s4 - a[13] * s2 + a[15] * s0) * d; o[11] = (-a[8] * s4 + a[9] * s2 - a[11] * s0) * d;
    o[12] = (-a[4] * c3 + a[5] * c1 - a[6] * c0) * d;  o[13] = (a[0] * c3 - a[1] * c1 + a[2] * c0) * d;
    o[14] = (-a[12] * s3 + a[13] * s1 - a[14] * s0) * d; o[15] = (a[8] * s3 - a[9] * s1 + a[10] * s0) * d;
    return r;
}

}  // namespace bc
