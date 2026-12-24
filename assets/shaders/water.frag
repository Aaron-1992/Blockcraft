// See-through surfaces: water with waves, refraction and reflections; glass and ice.
#include "common.glsl"
#include "sky.glsl"
#include "shadow.glsl"
#include "clouds.glsl"
#include "brdf.glsl"
#include "air.glsl"
#include "reflect.glsl"
layout(binding = 0) uniform sampler2DArray tColour;
layout(binding = 2) uniform sampler2DArray tSpecular;
layout(binding = 3) uniform sampler2D tScene;    // everything behind, already lit
layout(binding = 4) uniform sampler2D tDepth;
uniform int uLiquids;                            // 1: draw liquids, 0: draw the rest
in Surface {
    vec3 position;
    vec2 uv;
    vec4 light;
    vec3 tint;
    float shade;
    flat vec3 normal, right, down;
    flat uint layer, style;
} i;
out vec4 oColour;

float waveHeight(vec2 p) {
    float t = uCameraFract.w, h = 0.0, a = 0.5;
    p += 0.35 * vec2(sin(p.y * 0.31 + t * 0.4), cos(p.x * 0.27 - t * 0.33));
    for (int k = 0; k < 4; ++k) {
        h += a * (valueNoise(p + t * vec2(0.9, 0.55)) + valueNoise(p * 1.13 - t * vec2(0.6, 0.85) + 7.0)) * 0.5;
        p = mat2(1.62, 1.21, -1.21, 1.62) * p;
        a *= 0.46;
    }
    return h;
}

flat in float vShown;

void main() {
    if (vShown < 1.0 && dither(gl_FragCoord.xy, 3.0) >= vShown) discard;
    bool liquid = (i.style >> 23 & 3u) == 3u;
    if (liquid != (uLiquids == 1)) discard;
    vec3 p = i.position, n = i.normal, world = worldOf(p);
    float away = length(p);
    vec3 dir = p / away;
    vec2 uv = gl_FragCoord.xy * uScreen.zw;
    if (dot(n, dir) > 0.0) n = -n;
    float seen = i.light.a * i.light.a;
    vec3 lamp = lampLight(i.light.rgb, away, max(dot(n, -dir), 0.0));
    float shaded = i.light.a > 0.01 ? shadowAt(p, n, gl_FragCoord.xy, 4, smoothstep(0.80, 0.97, i.light.a) * horizonShadow(p)) * cloudShadow(p + uCameraFract.xyz + vec3(uCamera.xyz & 65535), uLight.xyz) : 0.0;
    vec3 sun = uLightColour.rgb * uLight.w * shaded;

    if (!liquid) {
        vec4 c = texture(tColour, vec3(fract(i.uv), i.layer));
        Material m = materialOf(c.rgb, texture(tSpecular, vec3(fract(i.uv), i.layer)));
        vec3 light = m.albedo / PI * (sun * max(dot(n, uLight.xyz), 0.0) + ambientOn(n) * seen + lamp * 3.0);
        vec3 r = reflect(dir, n);
        vec3 mirror = mirrored(m.f0, m.rough, max(dot(n, -dir), 0.0)), image = skyAt(normalize(vec3(r.x, abs(r.y) + 0.02, r.z))) * smoothstep(0.2, 0.95, i.light.a);
        vec4 near = uTurn.w > 0.5 ? mirrorOnScreen(tScene, tDepth, p + n * 0.02, r, gl_FragCoord.xy, 14) : vec4(0.0);
        vec3 shine = mirror * mix(image, near.rgb, near.a) + specular(m, n, -dir, uLight.xyz) * sun;
        float cover = c.a;
        if (cover < 0.99) shine *= 0.30;   // glass stays quiet glass: a faint sheen, not a mirror that shouts at every angle
        vec3 total = throughAir(light, dir, away, uv);
        oColour = vec4(total * cover + shine, min(1.0, cover + luma(mirror)));
        return;
    }

    // --- waves
    bool top = abs(i.normal.y) > 0.5;
    float calm = 1.0 / (1.0 + away * 0.018);
    vec3 fine = n;
    if (top) {
        vec2 q = world.xz * 0.62;
        const float e = 0.07;
        float h = waveHeight(q), hx = waveHeight(q + vec2(e, 0.0)), hz = waveHeight(q + vec2(0.0, e));
        vec2 slope = vec2(h - hx, h - hz) / e * (0.16 + 0.14 * uWeather.x) * calm;
        fine = normalize(vec3(slope.x, 1.0, slope.y)) * sign(n.y);
    } else {
        vec2 q = vec2(dot(world, i.right) * 1.6, world.y * 0.5 + uCameraFract.w * 1.7);
        float h = valueNoise(q * 2.0), hx = valueNoise(q * 2.0 + vec2(0.1, 0.0));
        fine = normalize(n + i.right * (h - hx) * 2.2);
    }
    float nv = clamp(dot(fine, -dir), 0.02, 1.0);

    // --- what lies behind, bent by the waves
    float behind = texture(tDepth, uv).r;
    float thick = behind > 0.0 ? max(length(positionAt(uv, behind)) - away, 0.0) : 60.0;
    vec4 bentTo = uSteadyViewProj * vec4(p + (fine - n) * min(thick, 3.0) * 0.55, 1.0);
    vec2 bent = clamp(bentTo.xy / bentTo.w * 0.5 + 0.5, vec2(0.002), vec2(0.998));
    float there = texture(tDepth, bent).r;
    if (there > 0.0 && distanceOf(there) < bentTo.w) bent = uv;   // something in front of the water: do not smear it
    else thick = there > 0.0 ? max(length(positionAt(bent, there)) - away, 0.0) : 60.0;
    vec3 scene = textureLod(tScene, bent, 0.0).rgb;

    vec3 tint = i.tint, colour;
    vec3 r = reflect(dir, fine);
    vec3 image = skyAt(normalize(vec3(r.x, max(r.y, 0.01), r.z))) * smoothstep(0.1, 0.9, i.light.a);
    if (uTurn.w > 0.5) {
        vec4 near = mirrorOnScreen(tScene, tDepth, p + n * 0.03, r, gl_FragCoord.xy, 26);
        image = mix(image, near.rgb, near.a);
    }
    image += lamp * 0.06;
    if (uMedium.w > 0.5) {   // looking up from below: outside a cone the surface is a mirror
        float window = smoothstep(0.60, 0.72, nv);
        colour = mix(throughWater(image * 0.6, 12.0), scene, window * 0.94);
        oColour = vec4(throughWater(colour, away), 1.0);
        return;
    }
    vec3 sigma = 0.045 + 0.42 * (1.0 - tint) * (1.0 - tint), through = exp(-sigma * thick * 1.15);
    vec3 filled = (ambientOn(vec3(0.0, 1.0, 0.0)) * seen + sun * max(uLight.y, 0.0) * 0.7 + lamp * 2.5) * tint * tint * 0.085;
    colour = scene * through + filled * (1.0 - through);
    float foam = top ? smoothstep(0.30, 0.0, thick - 0.10 * waveHeight(world.xz * 2.3 + 11.0)) * 0.30 : 0.10 * smoothstep(0.55, 0.9, valueNoise(vec2(dot(world, i.right) * 3.0, world.y * 0.9 + uCameraFract.w * 3.4)));
    colour = mix(colour, (ambientOn(vec3(0.0, 1.0, 0.0)) * seen + sun * max(uLight.y, 0.0) + lamp * 3.0) * 0.25, foam);
    float f = 0.02 + 0.98 * pow(1.0 - nv, 5.0);
    colour = mix(colour, image, f);
    vec3 h = normalize(uLight.xyz - dir);
    float glint = pow(max(dot(fine, h), 0.0), mix(900.0, 260.0, clamp(away / 160.0, 0.0, 1.0)));
    colour += sun * glint * f * 0.5;   // sun already carries the ~21 strength: 26x on top of it was a white sheet, 0.5x is a sparkle
    oColour = vec4(throughAir(colour, dir, away, uv), 1.0);
}
