// Exposure, bloom, tone curve and a little sharpening.
#include "common.glsl"
layout(binding = 0) uniform sampler2D tScene;
layout(binding = 1) uniform sampler2D tBloom;
layout(binding = 2) uniform sampler2D tSoft;   // rain, smoke and the lines, drawn after time itself
uniform float uBloom, uSharpen, uHurt;
in vec2 vUv;
out vec4 oColour;

vec3 curve(vec3 x) {   // filmic: soft toe, long shoulder
    x = max(x, 0.0);
    return (x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14);
}

void main() {
    vec2 uv = vUv;
    if (uMedium.w > 0.5) uv += vec2(sin(vUv.y * 22.0 + uCameraFract.w * 1.9), cos(vUv.x * 19.0 + uCameraFract.w * 1.6)) * 0.0016;
    vec3 c = textureLod(tScene, uv, 0.0).rgb;
    if (uSharpen > 0.0) {
        vec2 e = 1.0 / vec2(textureSize(tScene, 0));
        vec3 a = textureLod(tScene, uv + vec2(e.x, 0.0), 0.0).rgb, b = textureLod(tScene, uv - vec2(e.x, 0.0), 0.0).rgb, d = textureLod(tScene, uv + vec2(0.0, e.y), 0.0).rgb, f = textureLod(tScene, uv - vec2(0.0, e.y), 0.0).rgb;
        vec3 sharp = c + (c - (a + b + d + f) * 0.25) * uSharpen;
        c = clamp(sharp, min(c, min(min(a, b), min(d, f))), max(c, max(max(a, b), max(d, f))));
    }
    c = mix(c, textureLod(tBloom, uv, 0.0).rgb, uBloom);
    vec4 soft = textureLod(tSoft, uv, 0.0);
    c = c * (1.0 - soft.a) + soft.rgb;
    c *= uExposure.x;
    float y = luma(c);
    c = mix(c, vec3(y), 0.35 * smoothstep(0.8, 6.0, y));   // very bright light bleaches
    float night = smoothstep(0.05, 0.0, luma(c)) * 0.35;   // eyes see little colour in the dark
    c = mix(c, vec3(y) * vec3(0.85, 0.95, 1.20), night);
    c = curve(c * 0.82);
    c = mix(vec3(luma(c)), c, 0.92);   // the curve above, applied to each colour alone, makes them stronger than they were
    vec2 q = vUv - 0.5;
    c *= 1.0 - 0.32 * smoothstep(0.25, 0.95, dot(q, q) * 2.0);
    c = mix(c, vec3(0.55, 0.02, 0.01), uHurt * smoothstep(0.1, 0.6, dot(q, q) * 2.0));
    c = pow(clamp(c, 0.0, 1.0), vec3(1.0 / uExposure.y));
    c += (unit(hash(uvec3(gl_FragCoord.xy, uCamera.w))) - 0.5) / 255.0;   // no banding in the sky
    oColour = vec4(c, 1.0);
}
