// The sky as seen from the ground, looked up in the table that sky_view.frag fills every frame.
layout(binding = 8) uniform sampler2D tSky;

vec2 skyUv(vec3 dir) {
    float lat = asin(clamp(dir.y, -1.0, 1.0)), lon = atan(dir.z, dir.x);
    return vec2(lon / (2.0 * PI) + 0.5, 0.5 + 0.5 * sign(lat) * sqrt(abs(lat) / (0.5 * PI)));
}
vec3 skyDir(vec2 uv) {
    float lon = (uv.x - 0.5) * 2.0 * PI, l = uv.y * 2.0 - 1.0, lat = sign(l) * l * l * 0.5 * PI;
    return vec3(cos(lat) * cos(lon), sin(lat), cos(lat) * sin(lon));
}
vec3 skyAt(vec3 dir) { return textureLod(tSky, skyUv(dir), 0.0).rgb; }
// What haze takes on in a direction: the sky just above the horizon.
vec3 hazeAt(vec3 dir) { return skyAt(normalize(vec3(dir.x, max(dir.y, 0.015), dir.z))); }
// Light from the whole sky on a surface that looks towards n.
layout(binding = 10) uniform sampler2D tAmbient;
vec3 ambientOn(vec3 n) { return textureLod(tAmbient, octEncode(n.xzy), 0.0).rgb; }
