// Rain and snow in a box that moves with the camera. Every drop follows from its number and the time.
#include "common.glsl"
#include "sky.glsl"
layout(binding = 8) uniform sampler2D tRoof;   // top of the blocks above and below, relative to the camera's block
uniform int uSnow;
out vec2 vUv;
flat out vec4 vColour;
out float vAway;

void main() {
    uint n = uint(gl_VertexID >> 2);
    int corner = gl_VertexID & 3;
    vec2 at = vec2(corner == 1 || corner == 2, corner >= 2);
    vUv = at;
    vec3 r = vec3(unit(hash(n * 3u + 1u)), unit(hash(n * 3u + 2u)), unit(hash(n * 3u + 3u)));
    vec3 box = uSnow == 1 ? vec3(32.0, 22.0, 32.0) : vec3(36.0, 26.0, 36.0);
    float t = uCameraFract.w;
    vec3 speed = vec3(0.0, uSnow == 1 ? -1.5 - r.x * 0.9 : -21.0 - r.y * 5.0, 0.0);
    vec3 here = vec3(uCamera.xyz % ivec3(box)) + uCameraFract.xyz;
    vec3 p = mod(r * box + mod(speed * t, box) - here, box) - box * 0.5;
    if (uSnow == 1) p += vec3(sin(t * 1.3 + r.y * 40.0), 0.0, cos(t * 1.1 + r.z * 40.0)) * 0.25;

    ivec3 block = ivec3(floor(p + uCameraFract.xyz));
    float roof = texelFetch(tRoof, (uCamera.xz + block.xz) & 63, 0).r;
    float away = length(p);
    vec3 along = normalize(speed), q;
    float fade = smoothstep(0.35, 1.4, away) * smoothstep(box.x * 0.5, box.x * 0.36, length(p.xz));
    if (uSnow == 1) {
        vec3 side = normalize(cross(vec3(0.0, 1.0, 0.0), p)), up = normalize(cross(p, side));
        q = p + (side * (at.x - 0.5) + up * (at.y - 0.5)) * (0.045 + 0.05 * r.z);
    } else {
        vec3 side = normalize(cross(along, p));
        q = p + side * (at.x - 0.5) * 0.017 * (1.0 + away * 0.05) - along * at.y * (0.35 + 0.35 * r.x);
    }
    vec3 light = ambientOn(vec3(0.0, 1.0, 0.0)) / PI + uLightColour.rgb * uLight.w * 0.06;
    vColour = vec4(light * (uSnow == 1 ? 0.85 : 0.75), fade * (uSnow == 1 ? 0.85 : 0.38));
    gl_Position = p.y + uCameraFract.y < roof ? vec4(2.0, 2.0, 2.0, 1.0) : uSteadyViewProj * vec4(q, 1.0);
    vAway = gl_Position.w;
}
