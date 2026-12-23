// Mist and the shafts of light in it, at half resolution.
#include "common.glsl"
#include "sky.glsl"
#include "shadow.glsl"
#include "clouds.glsl"
layout(binding = 0) uniform sampler2D tDepth;
uniform int uSteps;
in vec2 vUv;
out vec4 oColour;   // light, transmittance

float mist(vec3 p) {
    float ground = uFog.y * exp(-max(p.y - uFog.z, 0.0) * 0.055);
    vec3 w = (p + uCameraFract.xyz + vec3(uCamera.xyz & 65535)) * 0.013 + vec3(uCameraFract.w * 0.012, 0.0, 0.0);
    return ground * (0.35 + 1.3 * texture(tCloudShape, w).x) + uFog.x * 1.4;
}

void main() {
    float depth = texelFetch(tDepth, ivec2(gl_FragCoord.xy) * textureSize(tDepth, 0) / ivec2(uScreen.xy * 0.5), 0).r;
    vec3 dir = viewRay(vUv);
    float len = depth > 0.0 ? length(positionAt(vUv, depth)) : 1e9, reach = min(len, 190.0);
    float c = dot(dir, uLight.xyz), phase = mix((1.0 - 0.49) / (4.0 * PI * pow(1.49 - 1.4 * c, 1.5)), 1.0 / (4.0 * PI), 0.35);
    vec3 sun = uLightColour.rgb * phase * uLight.w, sky = textureLod(tAmbient, vec2(0.5), 0.0).rgb / (4.0 * PI) * (1.0 - uExposure.z);
    float jitter = dither(gl_FragCoord.xy, 5.0), before = 0.0, through = 1.0;
    vec3 light = vec3(0.0);
    for (int i = 0; i < uSteps; ++i) {
        float t = reach * sq((float(i) + jitter) / float(uSteps)), dt = reach * (sq((float(i) + 1.0) / float(uSteps)) - sq(float(i) / float(uSteps)));
        vec3 p = dir * t;
        float d = mist(p), stepped = exp(-d * dt);
        light += through * (1.0 - stepped) * (sun * shadowOnce(p) + sky);
        through *= stepped;
    }
    oColour = vec4(light, through);
}
