// Finds what a mirroring surface shows by following the ray over the screen. rgb, w = how sure we are.
vec4 mirrorOnScreen(sampler2D scene, sampler2D depths, vec3 from, vec3 dir, vec2 pixel, int steps) {
    float t = 0.12 + 0.02 * length(from), grow = 1.32;
    t *= mix(1.0, grow, dither(pixel, 13.0));
    float before = 0.0;
    for (int i = 0; i < steps; ++i) {
        vec3 p = from + dir * t;
        vec4 c = uViewProj * vec4(p, 1.0);
        if (c.w <= NEAR) break;
        vec2 uv = c.xy / c.w * 0.5 + 0.5;
        if (any(lessThan(uv, vec2(0.0))) || any(greaterThan(uv, vec2(1.0)))) break;
        float there = textureLod(depths, uv, 0.0).r, gap = c.w - distanceOf(there);
        if (there > 0.0 && gap > 0.0 && gap < (t - before) * 1.6 + 0.35) {
            float lo = before, hi = t;   // close in on the crossing
            for (int k = 0; k < 5; ++k) {
                float mid = 0.5 * (lo + hi);
                vec4 q = uViewProj * vec4(from + dir * mid, 1.0);
                uv = q.xy / q.w * 0.5 + 0.5;
                if (q.w > distanceOf(textureLod(depths, uv, 0.0).r)) hi = mid; else lo = mid;
            }
            vec2 edge = smoothstep(vec2(0.0), vec2(0.09), uv) * smoothstep(vec2(1.0), vec2(0.91), uv);
            return vec4(textureLod(scene, uv, 0.0).rgb, edge.x * edge.y);
        }
        before = t;
        t *= grow;
    }
    return vec4(0.0);
}
