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

// No displacement: relief is shading only (below). A displaced sample cannot cross a block edge into the
// neighbouring face - that face has a different texture frame - so every variant of it ended in a smeared
// wall at the border. Flat to the geometric edge, the picture continues cleanly and the eye sees past it.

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

#ifdef PARALLAX
    float relief = 0.55 * smoothstep(48.0, 16.0, length(i.position));   // shading relief, full strength to the face edge; only distance calms it (anti-shimmer, not a border fade)
#else
    float relief = 0.0;
#endif
    vec2 slope = p.turn * (bump.xy * 2.0 - 1.0) * relief;
    vec3 detail = vec3(slope, sqrt(max(0.05, 1.0 - dot(slope, slope))));
#ifdef CUTOUT
    if ((i.style >> 25 & 1u) != 0u) n = normalize(vec3(0.0, 1.0, 0.0) + 0.25 * n);   // plants are lit like the ground they stand on
#endif
    vec3 fine = normalize(i.right * detail.x + i.down * detail.y + n * detail.z);

#ifdef MODEL
    c.rgb = mix(c.rgb, oGlow.rgb, oGlow.w);
#endif
    oColour = vec4(sqrt(c.rgb), i.shade * mix(0.35, 1.0, bump.b));
    oNormal = vec4(octEncode(fine), octEncode(n));
    oMaterial = s;
#ifdef MODEL
    oLight = lightOut(i.light, true);
#else
    oLight = lightOut(i.light, false);
#endif
}
