// A coarse map of the whole planet: how steeply the sun has to stand to clear the land to the east and to the west, and
// how high the ground is.
layout(binding = 13) uniform sampler2D tLand;

vec4 landAt(vec3 p) { return textureLod(tLand, (vec2(uCamera.xz & 32767) + uCameraFract.xz + p.xz) / 32768.0, 0.0); }

// Mountains far away throw shadows too.
float horizonShadow(vec3 p) {
    vec4 land = landAt(p);
    float steep = uLight.x > 0.0 ? land.x : land.y, sun = uLight.y / max(abs(uLight.x), 0.02);
    return smoothstep(steep - 0.02, steep + 0.05, sun + 0.015);
}

// From a cave one must not look out into the open where chunks are missing: 1 where the way leads through rock.
float blockedByRock(vec3 dir) {
    if (uExposure.z < 0.01) return 0.0;
    vec3 p = dir * (uNear.x / max(length(dir.xz), 0.05));   // where the ray leaves the loaded chunks
    float ground = landAt(p).z * 512.0, y = p.y + float(uCamera.y);
    return smoothstep(ground - 4.0, ground - 16.0, y) * smoothstep(0.0, 0.3, uExposure.z);
}
