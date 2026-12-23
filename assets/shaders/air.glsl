// What lies between the eye and a surface: haze, mist, water.
layout(binding = 5) uniform sampler2D tVolume;   // half resolution; see volume.frag

vec4 volumeAt(vec2 uv) {
#ifdef VOLUME
    return textureLod(tVolume, uv, 0.0);
#else
    return vec4(0.0, 0.0, 0.0, 1.0);
#endif
}
vec3 throughWater(vec3 colour, float away) {
    vec3 tint = uMedium.rgb, sigma = 0.035 + 0.30 * (1.0 - tint) * (1.0 - tint);
    float sun = max(uLight.y, 0.0);
    vec3 glow = tint * tint * (ambientOn(vec3(0.0, 1.0, 0.0)) + uLightColour.rgb * sun * 0.6) * 0.075 * (1.0 - uExposure.z);
    return mix(glow, colour, exp(-sigma * away));
}
vec3 throughAir(vec3 colour, vec3 dir, float away, vec2 uv) {
    if (uMedium.w > 1.5) return mix(vec3(2.2, 0.55, 0.06), colour, exp(-away * 2.4));
    if (uMedium.w > 0.5) return throughWater(colour, away);
#ifdef VOLUME
    float distant = max(away - 190.0, 0.0);
#else
    float distant = away;
#endif
    float open = 1.0 - uExposure.z, haze = (1.0 - exp(-distant * uFog.x)) * open;
    colour = mix(colour, hazeAt(dir), haze);
    colour = mix(colour, skyAt(dir), smoothstep(0.78, 0.99, away / uFog.w) * open);
    vec4 v = volumeAt(uv);
    return colour * v.a + v.rgb;
}
