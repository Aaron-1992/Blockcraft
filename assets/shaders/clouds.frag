#include "common.glsl"
#include "sky.glsl"
#include "clouds.glsl"
layout(binding = 0) uniform sampler2D tDepth;
layout(binding = 1) uniform sampler2D tBefore;    // last frame's clouds
uniform int uSteps;
in vec2 vUv;
out vec4 oColour;   // light, transmittance

float henyey(float c, float g) { return (1.0 - g * g) / (4.0 * PI * pow(1.0 + g * g - 2.0 * g * c, 1.5)); }

void main() {
    vec3 dir = viewRay(vUv);
    float eye = uCameraFract.y + float(uCamera.y);
    vec3 origin = vec3(uCameraFract.xyz + vec3(uCamera.xyz & 65535));
    float a = (CLOUD_BASE - eye) / dir.y, b = (CLOUD_TOP - eye) / dir.y;
    float from = max(min(a, b), 0.0), to = min(max(a, b), 7000.0);
    float depth = texelFetch(tDepth, ivec2(vUv * vec2(textureSize(tDepth, 0))), 0).r;
    if (depth > 0.0) to = min(to, length(positionAt(vUv, depth)));
    oColour = vec4(0.0, 0.0, 0.0, 1.0);
    if (to > from && abs(dir.y) > 1e-4 && from < 7000.0) {
        float span = to - from, dt = span / float(uSteps), t = from + dt * dither(gl_FragCoord.xy, 3.0);
        float c = dot(dir, uLight.xyz);
        float phase = mix(henyey(c, 0.72), henyey(c, -0.12), 0.45);
        vec3 sun = uLightColour.rgb * mix(1.0, 0.35, uLightColour.w), above = skyAt(vec3(0.0, 1.0, 0.0)) * PI, side = hazeAt(dir) * PI;
        float through = 1.0, firstHit = -1.0;
        vec3 light = vec3(0.0);
        for (int i = 0; i < uSteps && through > 0.02; ++i, t += dt) {
            vec3 p = origin + dir * t;
            float cover = cloudCover(p.xz), d = cloudDensity(p, cover, true);
            if (d <= 0.0) continue;
            if (firstHit < 0.0) firstHit = t;
            float shade = 0.0;   // cloud between here and the sun
            for (int k = 1; k <= 4; ++k) shade += cloudDensity(p + uLight.xyz * float(k * k) * 5.0, cover, false) * float(2 * k - 1) * 5.0;
            float beer = exp(-shade * 0.045) * 0.75 + exp(-shade * 0.010) * 0.25, h = (p.y - CLOUD_BASE) / (CLOUD_TOP - CLOUD_BASE);
            vec3 lit = sun * beer * phase * 2.6 + mix(side, above, h) * 0.12 * (0.45 + 0.55 * h);
            float stepped = exp(-d * dt * 0.050);
            light += through * (1.0 - stepped) * lit;
            through *= stepped;
        }
        if (firstHit >= 0.0) {
            float haze = exp(-firstHit * uFog.x * 0.55);
            light = mix(hazeAt(dir) * (1.0 - through), light, haze);
        }
        float edge = smoothstep(7000.0, 4200.0, from);
        oColour = vec4(light * edge, mix(1.0, through, edge));
    }
    // Clouds move slowly, so most of the picture can be kept: only the turning of the camera has to be undone.
    vec4 was = uPrevViewProj * vec4(dir * 4000.0, 1.0);
    vec2 old = was.xy / was.w * 0.5 + 0.5;
    if (was.w > 0.0 && all(greaterThan(old, vec2(0.0))) && all(lessThan(old, vec2(1.0))) && depth <= 0.0) {
        vec4 before = texture(tBefore, old);
        if (before.a >= 0.0) oColour = mix(before, oColour, 0.30);   // kept clouds drift with the world, not just the camera: do not lean on them
    }
}
