// Light that has been scattered more than once, taken as equal from all sides.
#include "atmosphere.glsl"
layout(binding = 0) uniform sampler2D tTransmittance;
in vec2 vUv;
out vec4 oColour;
void main() {
    float c = vUv.x * 2.0 - 1.0, h = mix(0.005, TOP - GROUND - 0.005, vUv.y);
    vec3 from = vec3(0.0, GROUND + h, 0.0), sun = vec3(sqrt(max(0.0, 1.0 - c * c)), c, 0.0);
    vec3 light = vec3(0.0), again = vec3(0.0);
    const int DIRS = 8, STEPS = 20;
    for (int a = 0; a < DIRS; ++a)
        for (int b = 0; b < DIRS; ++b) {
            float phi = 6.2831853 * (float(a) + 0.5) / float(DIRS), z = 1.0 - 2.0 * (float(b) + 0.5) / float(DIRS), r = sqrt(1.0 - z * z);
            vec3 dir = vec3(r * cos(phi), z, r * sin(phi));
            float ground = toSphere(from, dir, GROUND), len = ground > 0.0 ? ground : toSphere(from, dir, TOP), dt = len / float(STEPS);
            vec3 through = vec3(1.0);
            for (int s = 0; s < STEPS; ++s) {
                vec3 p = from + dir * dt * (float(s) + 0.5);
                float height = length(p) - GROUND;
                Air air = airAt(height);
                vec3 scatter = air.rayleigh + air.mie, stepped = exp(-air.extinction * dt), part = (1.0 - stepped) / max(air.extinction, 1e-7);
                vec3 lit = texture(tTransmittance, lutUv(height, dot(normalize(p), sun))).rgb;
                light += through * part * scatter * lit;
                again += through * part * scatter;
                through *= stepped;
            }
            if (ground > 0.0) {
                vec3 up = normalize(from + dir * ground);
                light += through * 0.3 * max(dot(up, sun), 0.0) * texture(tTransmittance, lutUv(0.005, dot(up, sun))).rgb;
            }
        }
    const float n = float(DIRS * DIRS);
    oColour = vec4(light / n / (4.0 * 3.14159265) / (1.0 - min(again / n, vec3(0.95))), 1.0);
}
