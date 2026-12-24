// Unpacks the quads made by src/world/mesher.cpp, four vertices each.
struct Quad { uvec4 a, b; };
layout(std430, binding = 0) readonly buffer Quads { Quad quads[]; };

#ifdef MODEL
layout(location = 0) in vec4 aRow0;   // object to camera-relative world
layout(location = 1) in vec4 aRow1;
layout(location = 2) in vec4 aRow2;
layout(location = 3) in vec4 aLight;  // red, green, blue, sky
layout(location = 4) in vec4 aGlow;   // colour mixed in by w: hurt, about to explode
layout(location = 5) in vec4 aTint;   // colour of the land for textures that take it on
#else
layout(std430, binding = 1) readonly buffer TintTable { uint tints[]; };   // 75 for each chunk
layout(location = 0) in ivec4 aOrigin;   // of the section, relative to the camera's block; w = place of its chunk in the table, 8 bits how much of it is there
#endif

ivec3 unpack10(uint v, int bias) { return ivec3(v & 1023u, v >> 10 & 1023u, v >> 20 & 1023u) - bias; }

struct Vertex {
    vec3 local;       // blocks, inside the section or model
    vec3 position;    // relative to the camera
    vec2 uv;
    uint layer, style;
    int corner;
};

vec3 windAt(vec3 world, float strength) {
    float t = uCameraFract.w;
    vec2 gust = vec2(sin(world.x * 0.11 + t * 1.1) + sin(world.z * 0.17 - t * 0.7), 0.0);
    float push = 0.5 + 0.5 * gust.x * 0.5;
    return uNear.y * strength * vec3(sin(t * 2.1 + world.x * 0.9 + world.y * 0.6) * (0.4 + push), 0.35 * sin(t * 1.7 + world.z * 1.1 + world.x * 0.7), cos(t * 1.9 + world.z * 0.8 + world.y * 0.5) * (0.4 + push));
}

Vertex unpackVertex() {
    Quad q = quads[gl_VertexID >> 2];
    Vertex v;
    v.style = q.b.x;
    v.corner = (gl_VertexID + int(v.style >> 18 & 1u)) & 3;
    vec2 at = vec2(v.corner == 1 || v.corner == 2, v.corner >= 2);
    vec3 origin = vec3(unpack10(q.a.x, 64)), u = vec3(unpack10(q.a.y, 512)), w = vec3(unpack10(q.a.z, 512));
    v.local = (origin + u * at.x + w * at.y) / 16.0;
    v.local.y -= float(q.b.w >> (v.corner * 8) & 255u) / 128.0;
    v.layer = q.a.w & 4095u;
    vec2 start = vec2(q.a.w >> 12 & 31u, q.a.w >> 17 & 31u), size = vec2(int(q.a.w >> 22) - 512, int(v.style & 1023u) - 512);
    v.uv = (start + size * at) / 16.0;
#ifdef MODEL
    v.position = vec3(dot(aRow0, vec4(v.local, 1.0)), dot(aRow1, vec4(v.local, 1.0)), dot(aRow2, vec4(v.local, 1.0)));
#else
    v.position = vec3(aOrigin.xyz) + v.local - uCameraFract.xyz;
    if ((v.style >> 27 & 1u) != 0u) v.position = mix(v.position, vec3(aOrigin.xyz) + (origin + 0.5 * (u + w)) / 16.0 - uCameraFract.xyz, smoothstep(60.0, 86.0, length(v.position)));   // twigs
    uint wave = v.style >> 23 & 3u;
    if (wave == 1u) v.position += windAt(worldOf(v.position), 0.035 * (1.0 + uWeather.x));
    if (wave == 2u) {
        const bool hangs = (v.style >> 26 & 1u) != 0u && (v.style >> 25 & 1u) == 0u;   // a vine: fixed at the top, free at the loose end
        float high = hangs ? 1.0 - at.y : at.y + float(v.style >> 26 & 1u);
        if (high > 0.0) { vec3 d = windAt(worldOf(vec3(v.position.x, 0.0, v.position.z)), 0.07 * (1.0 + 1.5 * uWeather.x)); v.position.xz += d.xz * high; }
    }
#endif
    return v;
}

vec4 lightOf(Vertex v) {   // red, green, blue, sky
    Quad q = quads[gl_VertexID >> 2];
    uint pair = v.corner < 2 ? q.b.y : q.b.z, l = (v.corner & 1) == 0 ? pair & 0xFFFFu : pair >> 16;
    return vec4(l >> 8 & 15u, l >> 4 & 15u, l & 15u, l >> 12) / 15.0;
}

#ifndef MODEL
vec3 tintOf(Vertex v) {
    uint kind = v.style >> 19 & 3u;
    if (kind == 0u) return vec3(1.0);
    vec2 p = clamp(v.local.xz / 8.0, 0.0, 3.999);   // colours are given every 8 blocks
    ivec2 i = ivec2(p);
    vec2 f = p - vec2(i);
    uint base = uint(aOrigin.w & 0xFFFF) * 75u + (kind - 1u) * 25u + uint(i.y * 5 + i.x);
    return mix(mix(unpackUnorm4x8(tints[base]).rgb, unpackUnorm4x8(tints[base + 1u]).rgb, f.x), mix(unpackUnorm4x8(tints[base + 5u]).rgb, unpackUnorm4x8(tints[base + 6u]).rgb, f.x), f.y);
}
#endif
