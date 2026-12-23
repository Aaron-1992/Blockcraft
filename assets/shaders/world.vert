#include "common.glsl"
#include "quad.glsl"

out Surface {
    vec3 position;
    vec2 uv;
    vec4 light;
    vec3 tint;
    float shade;
    flat vec3 normal, right, down;   // the picture lies on the surface along right and down
    flat uint layer, style;
} o;
flat out float vShown;   // share of a chunk that fades in or out
#ifdef MODEL
flat out vec4 oGlow;
#endif

void main() {
    Vertex v = unpackVertex();
    Quad q = quads[gl_VertexID >> 2];
    vec3 u = vec3(unpack10(q.a.y, 512)), w = vec3(unpack10(q.a.z, 512));
    float du = float(int(q.a.w >> 22) - 512), dv = float(int(v.style & 1023u) - 512);
#ifdef MODEL
    mat3 m = transpose(mat3(aRow0.xyz, aRow1.xyz, aRow2.xyz));
    u = m * u; w = m * w;
    o.light = aLight;
    o.tint = aTint.rgb;
    oGlow = aGlow;
    vShown = 1.0;
#else
    vShown = float(aOrigin.w >> 16) / 255.0;
    o.light = lightOf(v);
    o.tint = pow(tintOf(v), vec3(2.2));
#endif
    o.position = v.position;
    o.uv = v.uv;
    o.right = normalize(u) * sign(du);
    o.down = normalize(w) * sign(dv);
    o.normal = normalize(cross(u, w));
    const float shades[4] = float[4](0.42, 0.62, 0.81, 1.0);
    o.shade = shades[v.style >> (10 + v.corner * 2) & 3u];
    o.layer = v.layer;
    o.style = v.style;
    gl_Position = uViewProj * vec4(v.position, 1.0);
}
