// The three texture arrays (labPBR 1.3, see tools/textures/core.py) and how pictures vary from block to block.
layout(binding = 0) uniform sampler2DArray tColour;
layout(binding = 1) uniform sampler2DArray tNormal;
layout(binding = 2) uniform sampler2DArray tSpecular;

struct Picture { vec2 uv, dx, dy; mat2 turn; };   // turn: from the picture's axes back to the surface's

// Merged quads run over many blocks: find the block, and turn or mirror its picture so that no pattern shows.
Picture pictureAt(vec2 uv, uint style, vec3 world, vec3 normal) {
    Picture p;
    p.dx = dFdx(uv);
    p.dy = dFdy(uv);
    p.turn = mat2(1.0);
    vec2 f = fract(uv);
    uint vary = style >> 21 & 3u;
    if (vary != 0u) {
        uint h = hash(uvec3(ivec3(floor(world - normal * 0.25))));   // well inside the block: faces lie on the boundary, where reconstruction noise would flip the hash as the camera moves
        mat2 m = mat2(1.0);
        if ((h & 1u) != 0u) m[0].x = -1.0;
        if (vary == 2u) {
            if ((h & 2u) != 0u) m = mat2(m[0].y, m[0].x, m[1].y, m[1].x);
            if ((h & 4u) != 0u) m = mat2(m[0].x, -m[0].y, m[1].x, -m[1].y);
        }
        f = m * (f - 0.5) + 0.5;
        p.dx = m * p.dx;
        p.dy = m * p.dy;
        p.turn = transpose(m);
    }
    p.uv = f;
    return p;
}
// Nearest filtering all the way: a texel is a crisp square at every distance, and the picture never swims or blends.
vec4 read(sampler2DArray t, Picture p, uint layer) {
    vec2 wuv = clamp(fract(p.uv), 0.5 / 16.0, 15.5 / 16.0);   // wrap past the edge, never clamp: relief that looks over a rim lands in the next block's picture
    return textureGrad(t, vec3(wuv, layer), p.dx, p.dy);
}
// Surface values contain codes for metals, which must not be blended.
vec4 readSurface(Picture p, uint layer) { return textureGrad(tSpecular, vec3((floor(p.uv * 16.0) + 0.5) / 16.0, layer), p.dx, p.dy); }
