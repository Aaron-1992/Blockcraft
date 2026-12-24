#include "common.glsl"
in vec2 vUv;
flat in vec4 vColour;
in float vAway;
layout(binding = 14) uniform sampler2D tDepth;
layout(location = 0) out vec4 oColour;
void main() {
    if (distanceOf(texelFetch(tDepth, ivec2(gl_FragCoord.xy), 0).r) < vAway) discard;
    float a = vColour.a * (1.0 - sq(abs(vUv.x * 2.0 - 1.0))) * smoothstep(0.0, 0.12, vUv.y) * smoothstep(1.0, 0.6, vUv.y);
    oColour = vec4(vColour.rgb * a, a);
}
