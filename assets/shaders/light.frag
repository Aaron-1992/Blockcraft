// Puts light on what the G-buffer holds, and paints the sky where it holds nothing.
#include "common.glsl"
#include "sky.glsl"
#include "shadow.glsl"
#include "clouds.glsl"
#include "brdf.glsl"
#include "air.glsl"
#include "reflect.glsl"
layout(binding = 0) uniform sampler2D tDepth;
layout(binding = 1) uniform sampler2D tColour;
layout(binding = 2) uniform sampler2D tNormal;
layout(binding = 3) uniform sampler2D tMaterial;
layout(binding = 4) uniform sampler2D tLight;
layout(binding = 6) uniform sampler2D tClouds;
layout(binding = 11) uniform sampler2D tBefore;   // the finished picture of the last frame, for reflections
in vec2 vUv;
out vec4 oColour;

vec3 stars(vec3 dir) {
    vec3 d = vec3(dir.x * uTurn.x + dir.y * uTurn.y, dir.y * uTurn.x - dir.x * uTurn.y, dir.z);   // turns with the sun
    vec3 a = abs(d);
    vec2 uv = a.x > a.y && a.x > a.z ? d.yz / a.x : a.y > a.z ? d.xz / a.y : d.xy / a.z;
    float face = a.x > a.y && a.x > a.z ? sign(d.x) : a.y > a.z ? 2.0 + sign(d.y) : 4.0 + sign(d.z);
    vec2 cell = uv * 110.0, id = floor(cell);
    uint h = hash(uvec3(ivec3(id, face)) + 100u);
    vec3 light = vec3(0.0);
    float band = exp(-sq(dot(d, normalize(vec3(0.35, 0.5, 0.79)))) * 9.0);
    if (unit(h) < 0.05 + 0.17 * band) {
        vec2 at = id + 0.2 + 0.6 * vec2(unit(hash(h)), unit(hash(h + 7u)));
        float size = unit(hash(h + 3u)), warm = unit(hash(h + 5u));
        light = exp(-dot(cell - at, cell - at) * 60.0) * (0.06 + 1.3 * pow(size, 11.0)) * mix(vec3(0.72, 0.84, 1.15), vec3(1.15, 0.92, 0.72), warm);
        light *= 0.75 + 0.25 * sin(uCameraFract.w * (2.0 + 4.0 * warm) + float(h & 255u));
    }
    float cloudy = valueNoise(uv * 5.0 + face) * 0.6 + valueNoise(uv * 13.0 + face) * 0.4;
    light += band * smoothstep(0.35, 0.95, cloudy) * vec3(0.010, 0.012, 0.019);
    return light * uTurn.z * smoothstep(-0.02, 0.16, dir.y);
}

vec3 background(vec3 dir) {
    vec3 c = skyAt(dir);
    float clear = 1.0 - uLightColour.w;
    float sun = dot(dir, uSun.xyz), moon = dot(dir, uMoon.xyz);
    c += stars(dir) * clear;
    vec3 sunTone = mix(vec3(1.0, 0.36, 0.10), vec3(1.0, 0.94, 0.84), smoothstep(-0.02, 0.28, uSun.y));
    float disc = smoothstep(0.99970, 0.99982, sun);
    c += disc * clear * sunTone * 190.0 * smoothstep(-0.03, 0.02, dir.y);
    if (moon > 0.9992 && dir.y > -0.03) {   // a sphere lit from one side
        vec3 side = normalize(cross(uMoon.xyz, vec3(0.0, 0.0, 1.0))), over = cross(side, uMoon.xyz);
        vec2 q = vec2(dot(dir, side), dot(dir, over)) / 0.034;
        float r2 = dot(q, q);
        if (r2 < 1.0) {
            float z = sqrt(1.0 - r2), a = uMoon.w * PI;   // 0 = new, pi = full
            float lit = smoothstep(-0.05, 0.25, dot(vec3(q, z), vec3(sin(a), 0.0, -cos(a))));
            float maria = 0.62 + 0.38 * smoothstep(0.35, 0.65, valueNoise(q * 2.3 + 9.0) * 0.65 + valueNoise(q * 6.1 + 3.0) * 0.35);
            c = mix(c, vec3(0.75, 0.80, 0.92) * maria * (0.012 + 0.55 * lit), smoothstep(1.0, 0.93, r2) * clear);
        }
    }
    vec4 cloud = texture(tClouds, vUv);
    c = c * cloud.a + cloud.rgb;
    c *= 1.0 + uWeather.w * 2.5;
    c *= 1.0 - blockedByRock(dir);
    if (uMedium.w > 0.5) return throughAir(c, dir, 400.0, vUv);
    vec4 v = volumeAt(vUv);
    return c * v.a + v.rgb;
}

float caustics(vec3 world) {
    vec2 p = (world.xz + world.y * 0.4) * 0.55;
    float t = uCameraFract.w * 0.55, a = 1.0;
    for (int k = 0; k < 2; ++k) {
        vec2 q = p * (1.0 + 0.6 * float(k)) + vec2(t * (k == 0 ? 0.6 : -0.45), t * 0.35);
        q += 0.35 * vec2(sin(q.y * 2.1 + t), cos(q.x * 1.9 - t));
        vec2 f = abs(fract(q) - 0.5);
        a = min(a, abs(valueNoise(q * 1.7) - 0.5) * 2.0);
    }
    return pow(1.0 - a, 7.0);
}

void main() {
    ivec2 px = ivec2(gl_FragCoord.xy);
    float depth = texelFetch(tDepth, px, 0).r;
    vec3 dir = viewRay(vUv);
    if (depth <= 0.0) { oColour = vec4(background(dir), 1.0); return; }

    vec3 p = positionAt(vUv, depth), v = -dir, world = worldOf(p);
    float away = length(p);
    vec4 g = texelFetch(tColour, px, 0), nn = texelFetch(tNormal, px, 0), l = texelFetch(tLight, px, 0);
    vec3 n = octDecode(nn.xy), face = octDecode(nn.zw);
    Material m = materialOf(g.rgb * g.rgb, texelFetch(tMaterial, px, 0));
    float ao = g.a, open = smoothstep(0.86, 0.96, l.a);

    // rain darkens what soaks it up and stands in puddles on level ground
    float wet = uWeather.y * open * smoothstep(-0.3, 0.6, face.y);
    if (wet > 0.01) {
        float puddle = smoothstep(0.50, 0.62, valueNoise(world.xz * 0.31) * 0.7 + valueNoise(world.xz * 1.1) * 0.3) * step(0.95, face.y) * wet * (1.0 - m.through);
        m.albedo *= mix(1.0, 0.52, wet * (0.35 + 0.65 * m.porous));
        m.rough = mix(m.rough * mix(1.0, 0.55, wet), 0.012, puddle);
        vec2 ring = vec2(sin(world.x * 9.0 + uCameraFract.w * 11.0), cos(world.z * 8.0 - uCameraFract.w * 12.0)) * 0.05 * uWeather.x;
        n = normalize(mix(n, normalize(face + vec3(ring.x, 0.0, ring.y)), puddle * 0.95));
    }

    // --- sun or moon
    vec3 L = uLight.xyz, light = vec3(0.0);   // what the player holds (depth > 0.4) must not lie in the shadow of their own head
    float nl = dot(n, L), facing = dot(face, L);
    if (l.a > 0.01 && uLight.w > 0.0) {
        vec3 power = uLightColour.rgb * uLight.w * cloudShadow(p + uCameraFract.xyz + vec3(uCamera.xyz & 65535), L);
        float lit = 0.0;
        if (facing > 0.0 || m.through > 0.0) lit = shadowAt(depth > 0.4 ? p + L * 1.6 : p, facing > 0.0 ? face : -face, gl_FragCoord.xy, SHADOW_TAPS, smoothstep(0.80, 0.97, l.a) * horizonShadow(p));
#ifdef CAUSTICS
        if (uMedium.w == 1.0 && l.a < 0.99) lit *= 0.55 + 2.4 * caustics(world) * max(face.y, 0.2);
#endif
        power *= lit;
        float front = smoothstep(0.0, 0.08, facing);
        light += power * (m.albedo / PI * max(nl, 0.0) + specular(m, n, v, L)) * front;
        if (m.through > 0.0) light += power * m.albedo * m.through * (0.06 + 0.24 * max(-nl, 0.0) + 0.32 * pow(max(dot(dir, L), 0.0), 7.0));
    }

    // --- the sky all around
    float seen = l.a * l.a * (0.35 + 0.65 * l.a), nv = max(dot(n, v), 1e-3);
    vec3 around = ambientOn(n);
    vec3 bounced = uLightColour.rgb * uLight.w * max(uLight.y, 0.0) * vec3(0.115, 0.105, 0.070) * (1.0 - 0.45 * n.y);   // off the sunlit ground around
    light += m.albedo / PI * (around * 1.3 + bounced * PI) * seen * ao;
    vec3 r = reflect(dir, n), shine = mirrored(m.f0, m.rough, nv);
    vec3 image = mix(skyAt(normalize(vec3(r.x, abs(r.y) + 0.02, r.z))) * (r.y > 0.0 ? 1.0 : 0.45), around / PI, sqrt(m.rough)) * smoothstep(0.15, 0.95, l.a) * mix(ao, 1.0, 0.3);
#ifdef MIRROR
    if (m.rough < 0.10 && uTurn.w > 0.5) {
        vec4 near = mirrorOnScreen(tBefore, tDepth, p + face * 0.03, r, gl_FragCoord.xy, 18);
        image = mix(image, near.rgb, near.a * smoothstep(0.10, 0.04, m.rough));
    }
#endif
    light += shine * image;

    // --- lamps
    vec3 lamp = l.rgb * l.rgb * (0.25 + 1.9 * l.rgb * l.rgb) * 1.15;
    if (uHand.w > 0.0) lamp += uHand.rgb * sq(max(0.0, 1.0 - away / uHand.w)) * (0.35 + 0.65 * max(dot(n, v), 0.0)) * 1.4;
    light += (m.albedo * (0.6 + 0.4 * ao) + shine * 0.35) * lamp * ao;
    light += m.albedo * vec3(0.0045, 0.0050, 0.0062) * ao;   // so that the darkest cave still has shapes
    vec3 own = m.metal ? m.f0 : m.albedo;
    light += own * m.glow * m.glow * 5.5;

    oColour = vec4(throughAir(light, dir, away, vUv), 1.0);
}
