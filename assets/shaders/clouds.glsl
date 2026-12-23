// A layer of clouds between two heights; density comes from tiling 3D noise.
layout(binding = 9) uniform sampler3D tCloudShape;    // x: billows, y: erosion
const float CLOUD_BASE = 432.0, CLOUD_TOP = 560.0;

float cloudCover(vec2 p) {   // 0 clear .. 1 closed
    vec2 q = p * 0.00022 + uCameraFract.w * 0.00042;
    float large = texture(tCloudShape, vec3(q, 0.13)).x, small = texture(tCloudShape, vec3(q * 3.7 + 0.3, 0.71)).x;
    float overcast = uLightColour.w;
    return smoothstep(0.52 - 0.45 * overcast, 0.86 - 0.40 * overcast, large * 0.68 + small * 0.38);
}
float cloudDensity(vec3 p, float cover, bool fine) {
    float h = (p.y - CLOUD_BASE) / (CLOUD_TOP - CLOUD_BASE);
    if (h <= 0.0 || h >= 1.0 || cover <= 0.0) return 0.0;
    float profile = smoothstep(0.0, 0.10, h) * smoothstep(1.0, 0.25, h / (0.25 + 0.75 * cover));
    vec3 q = p * 0.0021 + vec3(uCameraFract.w * 0.0040, 0.0, uCameraFract.w * 0.0024);
    float d = texture(tCloudShape, q).x * profile - (1.0 - cover * 0.86);
    if (fine && d > 0.0) d -= (1.0 - texture(tCloudShape, q * 5.3).y) * 0.16 * (1.0 - d);
    return max(d, 0.0) * 2.4;
}
// Share of sunlight that gets through to a place on the ground.
float cloudShadow(vec3 world, vec3 toLight) {
    float t = (CLOUD_BASE + 30.0 - world.y) / max(toLight.y, 0.12);
    if (t < 0.0) return 1.0;
    return mix(1.0, 0.24, smoothstep(0.12, 0.62, cloudCover(world.xz + toLight.xz * t)));
}
