// A block from the front, seen slightly from above; aRow0 to aRow2 turn and scale it.
#include "common.glsl"
#include "quad.glsl"
out vec2 vUv;
out float vShade;
flat out vec3 vNormal, vRight, vDown, vTint;
flat out uint vLayer, vStyle;

void main() {
    Vertex v = unpackVertex();
    Quad q = quads[gl_VertexID >> 2];
    mat3 m = transpose(mat3(aRow0.xyz, aRow1.xyz, aRow2.xyz * 2.5));   // the depth is squeezed, normals must not be
    vec3 u = m * vec3(unpack10(q.a.y, 512)), w = m * vec3(unpack10(q.a.z, 512));
    vNormal = normalize(cross(u, w));
    vRight = normalize(u) * sign(float(int(q.a.w >> 22) - 512));
    vDown = normalize(w) * sign(float(int(v.style & 1023u) - 512));
    const float shades[4] = float[4](0.42, 0.62, 0.81, 1.0);
    vShade = shades[v.style >> (10 + v.corner * 2) & 3u];
    vUv = v.uv;
    vTint = aTint.rgb;
    vLayer = v.layer;
    vStyle = v.style;
    gl_Position = vec4(v.position.xy, v.position.z * 0.5 + 0.5, 1.0);
}
