#include "atmosphere.glsl"
in vec2 vUv;
out vec4 oColour;
void main() {
    float c = vUv.x * 2.0 - 1.0, h = mix(0.005, TOP - GROUND - 0.005, vUv.y);
    vec3 from = vec3(0.0, GROUND + h, 0.0), dir = vec3(sqrt(max(0.0, 1.0 - c * c)), c, 0.0);
    if (toSphere(from, dir, GROUND) > 0.0) { oColour = vec4(0.0); return; }
    float len = toSphere(from, dir, TOP);
    vec3 depth = vec3(0.0);
    const int N = 48;
    for (int i = 0; i < N; ++i) depth += airAt(length(from + dir * len * (float(i) + 0.5) / float(N)) - GROUND).extinction;
    oColour = vec4(exp(-depth * len / float(N)), 1.0);
}
