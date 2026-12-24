// Everything made of blocks. CUTOUT: leaves with holes, plants; CANOPY: leaves far away, without holes; FADING: chunks that appear.
#include "common.glsl"
#include "material.glsl"

in Surface {
    vec3 position;
    vec2 uv;
    vec4 light;
    vec3 tint;
    float shade;
    flat vec3 normal, right, down;
    flat uint layer, style;
} i;
flat in float vShown;
#ifdef MODEL
flat in vec4 oGlow;
#endif

layout(location = 0) out vec4 oColour;     // albedo, ambient occlusion
layout(location = 1) out vec4 oNormal;     // of the texture, of the surface (both octahedral)
layout(location = 2) out vec4 oMaterial;   // smoothness, reflectance or metal, porosity or subsurface, glow
layout(location = 3) out vec4 oLight;      // block light, sky light

#ifdef PARALLAX
// Follows the view ray down into the relief (alpha of the normal map), from texel to texel.
void sink(inout Picture p, vec3 toEye, vec3 n) {
    float ndv = clamp(dot(toEye, n), 0.0, 1.0);
    vec2 bf = fract(p.uv);
    float edge = smoothstep(0.0, 0.16, min(min(bf.x, 1.0 - bf.x), min(bf.y, 1.0 - bf.y)));   // no relief cliff at a block seam...
    float fade = smoothstep(24.0, 10.0, length(i.position)) * smoothstep(0.03, 0.5, ndv) * edge;   // ...and none at a silhouette, where the eye should see past the edge
    if (fade <= 0.0) return;
    vec2 flow = vec2(dot(toEye, i.right), dot(toEye, i.down)) * p.turn;
    vec2 way = -flow / max(ndv, 0.18) * (0.20 * 16.0 * fade);   // texels it crosses on the way to the lowest point
    vec2 at = p.uv * 16.0, cell = min(floor(at), 15.0), go = vec2(way.x < 0.0 ? -1.0 : 1.0, way.y < 0.0 ? -1.0 : 1.0);
    vec2 each = 1.0 / max(abs(way), 1e-4), next = (cell + max(go, 0.0) - at) * go * each;   // depths at which it enters the next texels
    float depth = 0.0;
    for (int k = 0; k < 20; ++k) {
        float ground = 1.0 - texelFetch(tNormal, ivec3(ivec2(cell), i.layer), 0).a, leaves = min(next.x, next.y);
        if (ground <= leaves) { depth = max(depth, ground); break; }
        depth = leaves;
        vec2 to = next.x < next.y ? vec2(go.x, 0.0) : vec2(0.0, go.y);
        if (cell + to != clamp(cell + to, 0.0, 15.0)) break;   // every block ends in a wall
        cell += to;
        next += abs(to) * each;
    }
    p.uv = clamp(at + way * depth, cell + 0.01, cell + 0.99) / 16.0;
}
#endif

void main() {
#if defined(CUTOUT) || defined(FADING)
    if (vShown < 1.0 && dither(gl_FragCoord.xy, 3.0) >= vShown) discard;
#endif
    vec3 n = i.normal;
    vec3 world = worldOf(i.position);
#ifdef CUTOUT
    Picture p = Picture(clamp(i.uv, 0.0, 1.0), dFdx(i.uv), dFdy(i.uv), mat2(1.0));
    if ((i.style >> 21 & 3u) != 0u) p = pictureAt(i.uv, i.style, world, n);   // leaves
    if (!gl_FrontFacing) n = -n;
#else
    Picture p = pictureAt(i.uv, i.style, world, n);
#ifdef PARALLAX
    sink(p, normalize(-i.position), n);
#endif
#endif
    vec4 c = read(tColour, p, i.layer);
#if defined(CUTOUT) || defined(CANOPY)
    if (c.a < 0.5) {   // the holes in a canopy fill with shade as it gets further away
#ifdef CUTOUT
        if ((i.style >> 21 & 3u) == 0u || dither(gl_FragCoord.xy, 9.0) >= smoothstep(44.0, 62.0, length(i.position))) discard;
#endif
        c.rgb *= 0.35;
    }
    c.rgb *= i.tint;
#else
    if ((i.style >> 19 & 3u) != 0u) c.rgb *= mix(vec3(1.0), i.tint, c.a);   // alpha says how much of the colour of the land a texel takes
#endif
    vec4 bump = read(tNormal, p, i.layer), s = readSurface(p, i.layer);

    // Relief lives in the middle of the face and dies out at its borders and with distance: no outlines round blocks, no shimmer far away.
    vec2 uvf = fract(i.uv);
    float relief = smoothstep(0.0, 0.16, min(min(uvf.x, 1.0 - uvf.x), min(uvf.y, 1.0 - uvf.y))) * smoothstep(44.0, 16.0, length(i.position));
    vec2 slope = p.turn * (bump.xy * 2.0 - 1.0) * 0.5 * relief;
    vec3 detail = vec3(slope, sqrt(max(0.05, 1.0 - dot(slope, slope))));
#ifdef CUTOUT
    if ((i.style >> 25 & 1u) != 0u) n = normalize(vec3(0.0, 1.0, 0.0) + 0.25 * n);   // plants are lit like the ground they stand on
#endif
    vec3 fine = normalize(i.right * detail.x + i.down * detail.y + n * detail.z);

#ifdef MODEL
    c.rgb = mix(c.rgb, oGlow.rgb, oGlow.w);
#endif
    oColour = vec4(sqrt(c.rgb), i.shade * mix(0.35, 1.0, mix(1.0, bump.b, relief)));
    oNormal = vec4(octEncode(fine), octEncode(n));
    oMaterial = s;
#ifdef MODEL
    oLight = lightOut(i.light, true);
#else
    oLight = lightOut(i.light, false);
#endif
}
