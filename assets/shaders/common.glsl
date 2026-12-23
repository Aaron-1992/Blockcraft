// Shared by all shaders. Positions are in blocks relative to the camera unless stated otherwise.
layout(std140, binding = 0) uniform Frame {
    mat4 uViewProj;        // with this frame's jitter; depth is reversed: 1 near, 0 infinitely far
    mat4 uInvViewProj;
    mat4 uSteadyViewProj;  // without jitter
    mat4 uPrevViewProj;    // last frame's, for positions relative to this frame's camera, without jitter
    mat4 uShadow[4];       // to shadow map coordinates, 0..1
    vec4 uShadowFar;       // reach of each cascade
    vec4 uShadowTexel;     // blocks per texel of each cascade
    vec4 uShadowLayer;     // where in the texture it is
    ivec4 uCamera;         // the block the camera is in; w = frame number
    vec4 uCameraFract;     // the rest of its position; w = seconds, for waves and wind
    vec4 uSun;             // direction; w = how much it is day, 0..1
    vec4 uMoon;            // direction; w = phase, 0 new .. 1 full
    vec4 uLight;           // direction to whichever of them casts shadows; w = shadow strength
    vec4 uLightColour;     // its light on the ground; w = overcast 0..1
    vec4 uScreen;          // width, height and their inverses
    vec4 uJitter;          // this frame's xy, last frame's zw, in uv
    vec4 uFog;             // haze per block, ground mist per block, its top (y relative to the camera), far limit of the view
    vec4 uWeather;         // rain, wetness, snow, lightning
    vec4 uMedium;          // colour of the water the camera is in, w = 1 under water, 2 in lava
    vec4 uHand;            // light held by the player; w = reach
    vec4 uExposure;        // exposure, gamma, underground 0..1, render scale
    vec4 uNear;            // blocks to the edge of the loaded chunks, how much plants move
    vec4 uTurn;            // cosine and sine of the time of day as an angle, brightness of the stars, reflections on or off
};

const float PI = 3.14159265;
const float NEAR = 0.05;

float sq(float x) { return x * x; }
float luma(vec3 c) { return dot(c, vec3(0.2126, 0.7152, 0.0722)); }
vec3 worldOf(vec3 rel) { return rel + uCameraFract.xyz + vec3(uCamera.xyz & 4095); }   // repeats every 4096 blocks

uint hash(uint x) { x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; return x ^ (x >> 16); }
uint hash(uvec3 v) { return hash(v.x * 0x9E3779B1u ^ hash(v.y * 0x85EBCA77u ^ hash(v.z * 0xC2B2AE3Du))); }
float unit(uint h) { return float(h >> 8) / 16777216.0; }

// Low-discrepancy noise over the screen; moves every frame so that temporal anti-aliasing averages it away.
float dither(vec2 pixel, float salt) {
    float n = fract(52.9829189 * fract(dot(pixel, vec2(0.06711056, 0.00583715)) + salt * 0.137));
    return fract(n + float(uCamera.w & 63) * 0.61803399);
}

// The lowest bit of the red lamp light marks what moves by itself; anti-aliasing must not blend it with older frames.
vec4 lightOut(vec4 light, bool moves) { return vec4((floor(light.r * 127.0 + 0.5) * 2.0 + (moves ? 1.0 : 0.0)) / 255.0, light.gba); }
bool movesByItself(vec4 light) { return (int(light.r * 255.0 + 0.5) & 1) == 1; }

vec2 octEncode(vec3 n) {
    n /= abs(n.x) + abs(n.y) + abs(n.z);
    vec2 p = n.z >= 0.0 ? n.xy : (1.0 - abs(n.yx)) * vec2(n.x >= 0.0 ? 1.0 : -1.0, n.y >= 0.0 ? 1.0 : -1.0);
    return p * 0.5 + 0.5;
}
vec3 octDecode(vec2 p) {
    p = p * 2.0 - 1.0;
    vec3 n = vec3(p, 1.0 - abs(p.x) - abs(p.y));
    float t = max(-n.z, 0.0);
    n.xy += vec2(n.x >= 0.0 ? -t : t, n.y >= 0.0 ? -t : t);
    return normalize(n);
}

vec3 viewRay(vec2 uv) { vec4 p = uInvViewProj * vec4(uv * 2.0 - 1.0, 1.0, 1.0); return normalize(p.xyz / p.w); }
vec3 positionAt(vec2 uv, float depth) { vec4 p = uInvViewProj * vec4(uv * 2.0 - 1.0, depth, 1.0); return p.xyz / p.w; }
float distanceOf(float depth) { return NEAR / max(depth, 1e-7); }   // along the view axis

float valueNoise(vec2 p) {
    vec2 i = floor(p), f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    uvec2 u = uvec2(ivec2(i));
    float a = unit(hash(uvec3(u, 1u))), b = unit(hash(uvec3(u + uvec2(1, 0), 1u))), c = unit(hash(uvec3(u + uvec2(0, 1), 1u))), d = unit(hash(uvec3(u + uvec2(1), 1u)));
    return mix(mix(a, b, f.x), mix(c, d, f.x), f.y);
}
