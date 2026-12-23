// Light scattered by the air, after Hillaire, "A Scalable and Production Ready Sky and Atmosphere" (2020). Kilometres.
const float GROUND = 6360.0, TOP = 6460.0;
const vec3 RAYLEIGH = vec3(5.802, 13.558, 33.1) * 1e-3, OZONE = vec3(0.650, 1.881, 0.085) * 1e-3;
const float MIE_SCATTER = 3.996e-3, MIE_ABSORB = 4.4e-3;

struct Air { vec3 rayleigh; float mie; vec3 extinction; };
Air airAt(float height) {
    Air a;
    a.rayleigh = RAYLEIGH * exp(-height / 8.0);
    a.mie = MIE_SCATTER * exp(-height / 1.2);
    a.extinction = a.rayleigh + a.mie * (1.0 + MIE_ABSORB / MIE_SCATTER) + OZONE * max(0.0, 1.0 - abs(height - 25.0) / 15.0);
    return a;
}
// Distance along the ray to a sphere around the planet's centre, or -1.
float toSphere(vec3 from, vec3 dir, float radius) {
    float b = dot(from, dir), c = dot(from, from) - radius * radius, d = b * b - c;
    if (d < 0.0) return -1.0;
    d = sqrt(d);
    return -b - d > 0.0 ? -b - d : -b + d > 0.0 ? -b + d : -1.0;
}
vec2 lutUv(float height, float cosZenith) { return vec2(0.5 + 0.5 * cosZenith, clamp(height / (TOP - GROUND), 0.0, 1.0)); }
