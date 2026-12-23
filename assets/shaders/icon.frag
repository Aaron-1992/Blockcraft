layout(binding = 0) uniform sampler2DArray tColour;
layout(binding = 1) uniform sampler2DArray tNormal;
layout(binding = 2) uniform sampler2DArray tSpecular;
uniform int uCutout;
in vec2 vUv;
in float vShade;
flat in vec3 vNormal, vRight, vDown, vTint;
flat in uint vLayer, vStyle;
out vec4 oColour;

void main() {
    vec3 at = vec3((floor(clamp(vUv, 0.0, 0.9999) * 16.0) + 0.5) / 16.0, vLayer);
    vec4 c = textureLod(tColour, at, 0.0), bump = textureLod(tNormal, at, 0.0), s = textureLod(tSpecular, at, 0.0);
    bool tinted = (vStyle >> 19 & 3u) != 0u;
    if (uCutout == 1) { if (c.a < 0.3) discard; if (tinted) c.rgb *= vTint; }
    else if (tinted) c.rgb *= mix(vec3(1.0), vTint, c.a);
    vec3 n = vNormal.z < 0.0 ? -vNormal : vNormal;
    vec2 slope = bump.xy * 2.0 - 1.0;
    n = normalize(vRight * slope.x + vDown * slope.y + n * sqrt(max(0.05, 1.0 - dot(slope, slope))));
    const vec3 sun = normalize(vec3(-0.42, 0.78, 0.47)), up = vec3(0.0, 1.0, 0.0);
    float glow = s.a > 0.998 ? 0.0 : s.a, gloss = s.r * s.r;
    vec3 light = c.rgb * (0.42 + 0.22 * n.y + 1.05 * max(dot(n, sun), 0.0)) * mix(0.55, 1.0, bump.b) * vShade;
    light += mix(vec3(0.06), c.rgb, step(0.9, s.g)) * gloss * 1.6 * pow(max(dot(n, normalize(sun + vec3(0.0, 0.0, 1.0))), 0.0), 24.0);
    light += c.rgb * glow * 1.6;
    oColour = vec4(pow(light / (1.0 + 0.18 * light), vec3(1.0 / 2.2)), 1.0);
}
