// Little squares that face the camera.
#include "common.glsl"
#include "sky.glsl"
layout(location = 0) in vec4 aAt;       // relative to the camera; w = half its size
layout(location = 1) in vec4 aColour;   // w: glow, or opacity of smoke
layout(location = 2) in vec4 aLight;    // red, green, blue, sky
layout(location = 3) in ivec4 aLook;    // kind, texture, texels to its corner
uniform vec3 uRight, uUp;
out vec2 vUv;
out vec4 vColour, vLight;
flat out ivec4 vLook;
flat out vec3 vNormal;
#ifdef SOFT
out float vAway;
#endif

void main() {
    vec2 at = vec2((gl_VertexID & 3) == 1 || (gl_VertexID & 3) == 2, (gl_VertexID & 3) >= 2);
    vUv = vec2(at.x, 1.0 - at.y);
    vLook = aLook;
    vLight = aLight;
    vColour = aColour;
    vec2 size = aLook.x == 3 ? vec2(0.6, 1.5) : vec2(1.0);
    vec3 p = aAt.xyz + (uRight * (at.x - 0.5) * size.x + uUp * (at.y - 0.5) * size.y) * 2.0 * aAt.w;
    vNormal = normalize(normalize(-aAt.xyz) + vec3(0.0, 1.0, 0.0));
#ifdef SOFT
    float seen = aLight.a * aLight.a;
    vec3 lamp = aLight.rgb * aLight.rgb * (0.25 + 1.9 * aLight.rgb * aLight.rgb);
    vColour.rgb = aColour.rgb * aColour.rgb / PI * (ambientOn(vec3(0.0, 1.0, 0.0)) * seen + uLightColour.rgb * uLight.w * 0.5 * smoothstep(0.75, 0.97, aLight.a) + lamp * 3.0);
#endif
#ifdef SOFT
    gl_Position = uSteadyViewProj * vec4(p, 1.0);
    vAway = gl_Position.w;
#else
    gl_Position = uViewProj * vec4(p, 1.0);
#endif
}
