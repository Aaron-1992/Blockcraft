// labPBR: smoothness, reflectance (230 and above: metals), porosity or subsurface light, glow.
struct Material { vec3 albedo, f0; float rough, porous, through, glow; bool metal; };

Material materialOf(vec3 albedo, vec4 s) {
    Material m;
    m.albedo = albedo;
    m.rough = max(sq(1.0 - s.r), 0.02);
    float g = s.g * 255.0;
    m.metal = g > 229.5;
    m.f0 = m.metal ? albedo : vec3(max(s.g, 0.02));
    if (m.metal) {
        const vec3 known[8] = vec3[8](vec3(0.53, 0.51, 0.49), vec3(1.00, 0.77, 0.34), vec3(0.91, 0.92, 0.92), vec3(0.56, 0.55, 0.55), vec3(0.95, 0.64, 0.54), vec3(0.63, 0.63, 0.64), vec3(0.67, 0.64, 0.59), vec3(0.97, 0.96, 0.92));
        int k = int(g + 0.5) - 230;
        if (k < 8) m.f0 = known[k] * mix(vec3(1.0), albedo / max(max(albedo.r, max(albedo.g, albedo.b)), 0.01), 0.35);
        m.albedo = vec3(0.0);
    }
    float b = s.b * 255.0;
    m.porous = b < 64.5 ? b / 64.0 : 0.0;
    m.through = b < 64.5 ? 0.0 : (b - 64.0) / 191.0;
    m.glow = s.a > 0.998 ? 0.0 : s.a;
    return m;
}
vec3 fresnel(vec3 f0, float c) { return f0 + (1.0 - f0) * pow(1.0 - c, 5.0); }
vec3 specular(Material m, vec3 n, vec3 v, vec3 l) {
    vec3 h = normalize(v + l);
    float nl = max(dot(n, l), 0.0), nv = max(dot(n, v), 1e-3), nh = max(dot(n, h), 0.0), a2 = sq(max(m.rough, 0.004));
    float d = a2 / (PI * sq(nh * nh * (a2 - 1.0) + 1.0)), g = 0.5 / max(nl * sqrt(nv * nv * (1.0 - a2) + a2) + nv * sqrt(nl * nl * (1.0 - a2) + a2), 1e-4);
    return min(d * g, 0.25) * nl * fresnel(m.f0, max(dot(v, h), 0.0));   // sun power is 21 and Fresnel reaches 1 at grazing on ANY surface: the old cap of 60 turned sunlit ground into a white sheet
}
// How much a rough surface mirrors of its surroundings (Karis' fit).
vec3 mirrored(vec3 f0, float rough, float nv) {
    vec4 r = sqrt(rough) * vec4(-1.0, -0.0275, -0.572, 0.022) + vec4(1.0, 0.0425, 1.04, -0.04);
    float a = min(r.x * r.x, exp2(-9.28 * nv)) * r.x + r.y;
    return f0 * (-1.04 * a + r.z) + (1.04 * a + r.w);
}

// Light of the lamps around, as the mesh holds it, and of what the player has in the hand.
vec3 lampLight(vec3 l, float away, float facing) {
    vec3 light = l * l * (0.38 + 1.1 * l * l);
    if (uHand.w > 0.0) light += uHand.rgb * sq(max(0.0, 1.0 - sq(away / uHand.w))) * (0.35 + 0.65 * facing) * 0.6;
    return light;
}
