#include "common.glsl"
#include "land.glsl"
layout(binding = 12) uniform usampler2D tCovered;   // 255 = the chunk is drawn in full
uniform ivec4 uGrid;                                // middle of the chunk grid, its size, half of it
in vec3 vPosition;
flat in vec3 vFace, vSmooth;
flat in vec4 vColour;
flat in vec3 vSoil;
in float vDown;
flat in float vAo;
flat in uint vFlags;
flat in vec2 vPart;                       // share that is visible, and whether it is leaving
flat in int vBits;
layout(location = 0) out vec4 oColour;
layout(location = 1) out vec4 oNormal;
layout(location = 2) out vec4 oMaterial;
layout(location = 3) out vec4 oLight;

void main() {
    if (vPart.y > 0.5 ? dither(gl_FragCoord.xy, 5.0) < vPart.x : dither(gl_FragCoord.xy, 5.0) >= vPart.x && vPart.x < 1.0) discard;
    if (blockedByRock(normalize(vPosition)) > 0.5) discard;
    ivec3 block = uCamera.xyz + ivec3(floor(vPosition + uCameraFract.xyz - vFace * 0.02));
    if (uGrid.z > 0) {
        ivec2 chunk = block.xz >> 5;
        if (all(lessThan(abs(chunk - uGrid.xy), ivec2(uGrid.w))) && dither(gl_FragCoord.xy, 3.0) * 255.0 < float(texelFetch(tCovered, chunk & (uGrid.z - 1), 0).r)) discard;
    }
    bool water = (vFlags & 1u) != 0u;
    vec3 n = water ? vFace : normalize(mix(vFace, vSmooth, vFace.y > 0.5 ? 0.85 : 0.45));
    vec3 c = pow((vFlags & 4u) != 0u && vDown < 1.0 + float(1 << vBits >> 1) ? vSoil : vColour.rgb, vec3(2.2)) * (water ? 1.0 : 0.97 + 0.06 * unit(hash(uvec3(block >> 3))));   // tint keyed to a fixed 8-block cell, not the tile level: regrouping tiles on an LOD swap no longer re-tints the ground (that pulse read as wobble)
    oColour = vec4(sqrt(c), vAo);
    oNormal = vec4(octEncode(n), octEncode(water ? vFace : n));
    oMaterial = vec4(1.0 - sqrt(vColour.a), water ? 0.02 : 0.03, 0.0, (vFlags & 2u) != 0u ? 0.75 : 1.0);
    oLight = vec4(0.0, 0.0, 0.0, 1.0);
}
