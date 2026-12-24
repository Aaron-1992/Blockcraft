// Temporal anti-aliasing: keeps what the last frames saw as long as it fits the colours around the pixel now.
#include "common.glsl"
layout(binding = 0) uniform sampler2D tNow;
layout(binding = 1) uniform sampler2D tBefore;
layout(binding = 2) uniform sampler2D tDepth;
layout(binding = 4) uniform sampler2D tLight;
uniform float uKeep;
in vec2 vUv;
out vec4 oColour;

vec3 squash(vec3 c) { return c / (1.0 + luma(c) * uExposure.x); }
vec3 stretch(vec3 c) { return c / max(1.0 - luma(c) * uExposure.x, 1e-4); }
vec3 toYcc(vec3 c) { return vec3(0.25 * c.r + 0.5 * c.g + 0.25 * c.b, 0.5 * c.r - 0.5 * c.b, -0.25 * c.r + 0.5 * c.g - 0.25 * c.b); }
vec3 toRgb(vec3 c) { return vec3(c.x + c.y - c.z, c.x + c.z, c.x - c.y - c.z); }

vec3 history(vec2 uv) {   // Catmull-Rom in five reads: stays sharp
    vec2 size = uScreen.xy, at = uv * size, c = floor(at - 0.5) + 0.5, f = at - c, f2 = f * f, f3 = f2 * f;
    vec2 w0 = -0.5 * f3 + f2 - 0.5 * f, w1 = 1.5 * f3 - 2.5 * f2 + 1.0, w2 = -1.5 * f3 + 2.0 * f2 + 0.5 * f, w3 = 0.5 * f3 - 0.5 * f2, w12 = w1 + w2;
    vec2 a = (c - 1.0) / size, b = (c + w2 / w12) / size, d = (c + 2.0) / size;
    vec4 sum = vec4(textureLod(tBefore, vec2(b.x, a.y), 0.0).rgb, 1.0) * w12.x * w0.y + vec4(textureLod(tBefore, vec2(a.x, b.y), 0.0).rgb, 1.0) * w0.x * w12.y
             + vec4(textureLod(tBefore, b, 0.0).rgb, 1.0) * w12.x * w12.y + vec4(textureLod(tBefore, vec2(d.x, b.y), 0.0).rgb, 1.0) * w3.x * w12.y
             + vec4(textureLod(tBefore, vec2(b.x, d.y), 0.0).rgb, 1.0) * w12.x * w3.y;
    return max(sum.rgb / sum.w, vec3(0.0));
}

void main() {
    ivec2 px = ivec2(gl_FragCoord.xy), last = textureSize(tNow, 0) - 1;
    vec3 now = texelFetch(tNow, px, 0).rgb, mean = vec3(0.0), square = vec3(0.0), lo = vec3(1e9), hi = vec3(-1e9);
    float nearest = 0.0;
    ivec2 at = px;
    for (int y = -1; y <= 1; ++y)
        for (int x = -1; x <= 1; ++x) {
            ivec2 q = clamp(px + ivec2(x, y), ivec2(0), last);
            vec3 c = toYcc(squash(texelFetch(tNow, q, 0).rgb));
            mean += c; square += c * c; lo = min(lo, c); hi = max(hi, c);
            float d = texelFetch(tDepth, q, 0).r;
            if (d > nearest) { nearest = d; at = q; }
        }
    mean /= 9.0;
    vec3 spread = sqrt(max(square / 9.0 - mean * mean, vec3(0.0))) * 1.25;
    lo = max(lo, mean - spread);
    hi = min(hi, mean + spread);

    // where was this spot in the last frame?
    vec2 uv = (vec2(at) + 0.5) * uScreen.zw;
    vec4 p = uInvViewProj * vec4(uv * 2.0 - 1.0, max(nearest, 1e-6), 1.0);
    vec4 was = uPrevViewProj * vec4(p.xyz / p.w, 1.0), is = uSteadyViewProj * vec4(p.xyz / p.w, 1.0);
    vec2 moved = nearest > 0.4 ? vec2(0.0) : (is.xy / is.w - was.xy / was.w) * 0.5, old = vUv - moved;   // so near is only the player's hand
    float keep = nearest > 0.0 && nearest <= 0.4 && movesByItself(texelFetch(tLight, at, 0)) ? min(uKeep, 0.25) : uKeep;
    if (nearest > 0.4) keep = 0.0;   // the hand is drawn anew every frame; blending it with older frames smears the held item
    if (nearest <= 1e-4) {
        // Sky and clouds have no depth to reproject with: move the history by the turning of the camera only.
        vec4 d1 = uInvViewProj * vec4(vUv * 2.0 - 1.0, 0.0, 1.0);
        vec4 d0 = uPrevViewProj * vec4(normalize(d1.xyz / d1.w), 0.0);
        if (d0.w > 0.0) old = d0.xy / d0.w * 0.5 + 0.5; else keep = 0.0;
        keep *= 0.55;
    }
    if (was.w <= 0.0 || any(lessThan(old, vec2(0.0))) || any(greaterThan(old, vec2(1.0)))) keep = 0.0;
    vec3 before = clamp(toYcc(squash(history(old))), lo, hi);
    keep *= 1.0 - 0.25 * clamp(length(moved * uScreen.xy) / 40.0, 0.0, 1.0);
    vec3 c = stretch(toRgb(mix(toYcc(squash(now)), before, keep)));
    oColour = vec4(any(isnan(c)) || any(isinf(c)) ? vec3(0.0) : c, 1.0);
}
