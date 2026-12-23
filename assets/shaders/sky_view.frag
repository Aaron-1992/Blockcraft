#include "common.glsl"
#include "atmosphere.glsl"
#include "sky.glsl"
layout(binding = 0) uniform sampler2D tTransmittance;
layout(binding = 1) uniform sampler2D tMultiple;
uniform vec3 uSunPower, uMoonPower;
in vec2 vUv;
out vec4 oColour;

float rayleighPhase(float c) { return 3.0 / (16.0 * PI) * (1.0 + c * c); }
float miePhase(float c) { const float g = 0.78; return 3.0 / (8.0 * PI) * (1.0 - g * g) * (1.0 + c * c) / ((2.0 + g * g) * pow(1.0 + g * g - 2.0 * g * c, 1.5)); }

void main() {
    vec3 dir = skyDir(vUv);
    dir.y = max(dir.y, -0.12);   // the ground hides what lies below; a soft gradient is enough
    dir = normalize(dir);
    vec3 from = vec3(0.0, GROUND + 0.35, 0.0);
    float ground = toSphere(from, dir, GROUND), len = ground > 0.0 ? ground : toSphere(from, dir, TOP);
    vec3 light = vec3(0.0), through = vec3(1.0);
    float cs = dot(dir, uSun.xyz), cm = dot(dir, uMoon.xyz), before = 0.0;
    const int STEPS = 32;
    for (int i = 0; i < STEPS; ++i) {
        float t = len * sq((float(i) + 1.0) / float(STEPS)), dt = t - before;
        vec3 p = from + dir * (before + dt * 0.4);
        before = t;
        float height = length(p) - GROUND;
        vec3 up = normalize(p);
        Air air = airAt(height);
        vec3 stepped = exp(-air.extinction * dt), part = through * (1.0 - stepped) / max(air.extinction, 1e-7);
        vec2 atSun = lutUv(height, dot(up, uSun.xyz)), atMoon = lutUv(height, dot(up, uMoon.xyz));
        light += part * uSunPower * (texture(tTransmittance, atSun).rgb * (air.rayleigh * rayleighPhase(cs) + air.mie * miePhase(cs)) + texture(tMultiple, atSun).rgb * (air.rayleigh + air.mie));
        light += part * uMoonPower * (texture(tTransmittance, atMoon).rgb * (air.rayleigh * rayleighPhase(cm) + air.mie * miePhase(cm)) + texture(tMultiple, atMoon).rgb * (air.rayleigh + air.mie));
        through *= stepped;
    }
    light += vec3(0.0066, 0.0096, 0.0175) * (0.6 + 0.4 * smoothstep(-0.1, 0.6, dir.y));   // airglow: nights are never black
    float grey = luma(light);
    vec3 overcast = vec3(0.92, 0.97, 1.04) * mix(grey, luma(uSunPower) * 0.028 * max(uSun.w, 0.004), 0.7) * (0.75 + 0.45 * smoothstep(-0.1, 0.9, dir.y));
    light = mix(light, overcast, uLightColour.w * 0.93);
    oColour = vec4(light, 1.0);
}
