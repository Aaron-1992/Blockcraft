// Land beyond the loaded chunks; see src/render/distant.h.
#include "common.glsl"
layout(std430, binding = 0) readonly buffer FarQuads { uvec4 quads[]; };
layout(location = 0) in ivec4 aOrigin;   // relative to the camera's block; w = blocks per cell, 8 bits how far it has faded, 1 bit out instead of in
out vec3 vPosition;
flat out vec3 vFace, vSmooth;
flat out vec4 vColour;                    // rgb, roughness
flat out vec3 vSoil;                      // colour of the top of a wall
out float vDown;                          // blocks below that top
flat out float vAo;
flat out uint vFlags;
flat out vec2 vPart;
flat out int vBits;                       // the size of a cell as a power of two

void main() {
    uvec4 q = quads[gl_VertexID >> 2];
    int corner = gl_VertexID & 3;
    vec2 at = vec2(corner == 1 || corner == 2, corner >= 2);
    float step = float(aOrigin.w & 255);
    vBits = findMSB(aOrigin.w & 255);
    vPart = vec2(float(aOrigin.w >> 8 & 255) / 255.0, float(aOrigin.w >> 16));
    vec3 p = vec3(q.x & 127u, 0.0, q.x >> 7 & 127u);
    vec2 size = vec2(q.x >> 17 & 127u, q.x >> 24 & 127u);
    uint face = q.x >> 14 & 7u;
    float top = float(q.y & 1023u), wall = float(q.y >> 10 & 1023u);
    vDown = 0.0;
    vFlags = q.y >> 20;
    vec3 n = vec3(0.0);
    if (face == 3u || face == 2u) {
        p.xz += (face == 3u ? at.yx : at.xy) * size;
        n.y = face == 3u ? 1.0 : -1.0;
        p = vec3(p.x * step, top - ((vFlags & 1u) != 0u ? 0.12 : 0.0), p.z * step);
    } else {
        bool alongX = face >= 4u, positive = (face & 1u) == 1u;
        n[alongX ? 2 : 0] = positive ? 1.0 : -1.0;
        float a = positive == alongX ? at.x : 1.0 - at.x;
        if (alongX) { p.x += a * size.x; if (positive) p.z += 1.0; } else { p.z += a * size.y; if (positive) p.x += 1.0; }
        vDown = wall * (1.0 - at.y);
        p = vec3(p.x * step, top - vDown, p.z * step);
    }
    vFace = n;
    vec2 s = vec2(int(q.w << 24) >> 24, int(q.w << 16) >> 24) / 127.0;
    vSmooth = vec3(s.x, sqrt(max(0.04, 1.0 - dot(s, s))), s.y);
    vec4 c = unpackUnorm4x8(q.z);
    vColour = c;
    vSoil = c.rgb;
    if ((vFlags & 4u) != 0u) {
        uint soil = q.z >> 24 | q.w >> 24 << 8;
        vSoil = vec3(soil & 31u, soil >> 5 & 63u, soil >> 11) / vec3(31.0, 63.0, 31.0);
        vColour.a = 0.9;
    }
    vAo = float(q.w >> 16 & 255u) / 255.0;
    vPosition = vec3(aOrigin.xyz) + p - uCameraFract.xyz;
    gl_Position = uViewProj * vec4(vPosition, 1.0);
}
