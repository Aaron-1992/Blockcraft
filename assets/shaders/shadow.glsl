layout(binding = 7) uniform sampler2DArrayShadow tShadow;

#include "land.glsl"

int cascadeOf(vec3 p) {
    float d = length(p);
    for (int c = 0; c < 4; ++c) if (d < uShadowFar[c]) return c;
    return -1;
}
// Soft shadows: a rotated spiral of samples, blended over time. `beyond` is the answer outside the shadow maps.
float shadowAt(vec3 p, vec3 n, vec2 pixel, int taps, float beyond) {
    int c = cascadeOf(p);
    if (c < 0) return beyond;
    float turn = dither(pixel, 7.0) * 2.0 * PI, blend = smoothstep(0.84, 0.99, length(p) / uShadowFar[c]);
    if (c < 3 && uShadowFar[c + 1] > 0.0 && dither(pixel, 11.0) < blend) ++c;
    p += n * uShadowTexel[c] * (1.6 + 1.2 * (1.0 - abs(dot(n, uLight.xyz))));
    vec3 s = (uShadow[c] * vec4(p, 1.0)).xyz;
    float reach = max(1.5, 0.055 / uShadowTexel[c]) / float(textureSize(tShadow, 0).x), lit = 0.0;
    for (int i = 0; i < taps; ++i) {
        float r = sqrt((float(i) + 0.5) / float(taps)), a = float(i) * 2.39996323 + turn;
        lit += texture(tShadow, vec4(s.xy + r * reach * vec2(cos(a), sin(a)), float(c), s.z));
    }
    lit /= float(taps);
    return c == 3 || uShadowFar[min(c + 1, 3)] <= 0.0 ? mix(lit, beyond, blend) : lit;
}
float shadowOnce(vec3 p) {
    int c = cascadeOf(p);
    if (c < 0) return 1.0;
    vec3 s = (uShadow[c] * vec4(p, 1.0)).xyz;
    return texture(tShadow, vec4(s.xy, float(c), s.z));
}
