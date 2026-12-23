// Light arriving from the whole sky on a surface, for every orientation; octahedral map.
#include "common.glsl"
#include "sky.glsl"
in vec2 vUv;
out vec4 oColour;
void main() {
    vec3 n = octDecode(vUv).xzy;   // the pole of the map points up
    vec3 sum = vec3(0.0);
    const int N = 96;
    vec3 ground = vec3(0.0);
    for (int i = 0; i < N; ++i) {
        float y = 1.0 - 2.0 * (float(i) + 0.5) / float(N), r = sqrt(1.0 - y * y), a = float(i) * 2.39996323;
        vec3 d = vec3(r * cos(a), y, r * sin(a));
        vec3 l = d.y > 0.0 ? skyAt(d) : vec3(0.0);
        sum += l * max(dot(n, d), 0.0);
        ground += l * max(d.y, 0.0);
    }
    const float each = 4.0 * PI / float(N);
    vec3 bounce = (ground * each + uLightColour.rgb * max(uLight.y, 0.0)) * vec3(0.16, 0.15, 0.12);   // what the land throws back
    oColour = vec4(sum * each + bounce * (0.5 - 0.5 * n.y), 1.0);
}
