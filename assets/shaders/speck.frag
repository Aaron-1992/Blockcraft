#include "common.glsl"
in vec2 vUv;
in vec4 vColour, vLight;
flat in ivec4 vLook;
flat in vec3 vNormal;
#ifdef SOFT
layout(binding = 0) uniform sampler2DArray tColour;
layout(binding = 14) uniform sampler2D tDepth;
uniform int uSmoke;
layout(location = 0) out vec4 oColour;
in float vAway;
void main() {
    vec4 smoke = textureLod(tColour, vec3(vUv, float(uSmoke)), 0.0);   // a real puff, break-up and all
    float a = vColour.a * smoke.a * clamp(distanceOf(texelFetch(tDepth, ivec2(gl_FragCoord.xy), 0).r) - vAway, 0.0, 0.35) / 0.35;
    if (a < 0.01) discard;
    oColour = vec4(vColour.rgb * smoke.rgb * a, a);
}
#else
layout(binding = 0) uniform sampler2DArray tColour;
layout(location = 0) out vec4 oColour;
layout(location = 1) out vec4 oNormal;
layout(location = 2) out vec4 oMaterial;
layout(location = 3) out vec4 oLight;

const int kHeart[6] = int[6](0x36, 0x7F, 0x7F, 0x3E, 0x1C, 0x08);

void main() {
    vec3 c = vColour.rgb;
    if (vLook.x == 0 || vLook.x == 6) {   // a piece of a block
        vec4 t = textureLod(tColour, vec3((vec2(vLook.zw) + vUv * 4.0) / 16.0, float(vLook.y)), 0.0);
        if (vLook.x == 6) { if (t.a < 0.5) discard; c = t.rgb * vColour.rgb; }
        else c = t.rgb * mix(vec3(1.0), vColour.rgb, t.a);
    } else c *= c;
    if (vLook.x == 2 && length(vUv - 0.5) > 0.5) discard;
    if (vLook.x == 5) { ivec2 p = ivec2(vUv * vec2(7.0, 6.0)); if ((kHeart[p.y] >> p.x & 1) == 0) discard; }
    oColour = vec4(sqrt(c), 1.0);
    oNormal = vec4(octEncode(vNormal), octEncode(vNormal));
    oMaterial = vec4(0.2, 0.04, 0.0, vColour.a);
    oLight = lightOut(vLight, true);
}
#endif
