// Lines as thin quads of the same width everywhere.
#include "common.glsl"
layout(location = 0) in vec4 aFrom;
layout(location = 1) in vec4 aTo;
uniform float uThick;   // pixels
void main() {
    int corner = gl_VertexID & 3;
    vec4 a = uViewProj * vec4(aFrom.xyz * 0.9985, 1.0), b = uViewProj * vec4(aTo.xyz * 0.9985, 1.0);
    if (a.w < NEAR) a = mix(a, b, (NEAR - a.w) / max(b.w - a.w, 1e-5));   // cut at the near plane, or they turn around
    if (b.w < NEAR) b = mix(b, a, (NEAR - b.w) / max(a.w - b.w, 1e-5));
    vec2 along = normalize((b.xy / b.w - a.xy / a.w) * uScreen.xy + 1e-5), side = vec2(-along.y, along.x);
    vec4 p = corner == 1 || corner == 2 ? b : a;
    p.xy += (side * (corner >= 2 ? 1.0 : -1.0) + along * (corner == 1 || corner == 2 ? 1.0 : -1.0)) * uThick * uScreen.zw * p.w;
    gl_Position = p;
}
