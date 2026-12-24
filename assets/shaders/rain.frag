#include "common.glsl"
in vec2 vUv;
flat in vec4 vColour;
in float vAway;
layout(binding = 0) uniform sampler2DArray tColour;
layout(binding = 14) uniform sampler2D tDepth;
uniform int uDrop;
layout(location = 0) out vec4 oColour;
void main() {
    if (distanceOf(texelFetch(tDepth, ivec2(gl_FragCoord.xy), 0).r) < vAway) discard;
    vec4 drop = textureLod(tColour, vec3(vUv, float(uDrop)), 0.0);   // a painted drop, not a maths streak
    float a = vColour.a * drop.a;
    oColour = vec4(vColour.rgb * drop.rgb * a, a);
}
