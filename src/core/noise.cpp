#include "core/noise.h"

namespace bc::noise {
namespace {

inline float fade(float t) { return t * t * t * (t * (t * 6 - 15) + 10); }

inline float grad2(uint32_t h, float x, float y) {
    // Eight directions, all of length sqrt(2) or 2^0.5 scaled, picked without a table.
    static constexpr float gx[8] = {1, -1, 1, -1, 1.41421356f, -1.41421356f, 0, 0};
    static constexpr float gy[8] = {1, 1, -1, -1, 0, 0, 1.41421356f, -1.41421356f};
    const uint32_t i = h >> 29;
    return gx[i] * x + gy[i] * y;
}
inline float grad3(uint32_t h, float x, float y, float z) {
    const uint32_t i = h >> 28;
    const float u = i < 8 ? x : y;
    const float v = i < 4 ? y : (i == 12 || i == 14) ? x : z;
    return ((i & 1) ? -u : u) + ((i & 2) ? -v : v);
}

// fast sine/cosine pair, enough precision for noise (error < 1e-3)
inline float fastSinTurns(float t) {   // argument in turns
    t -= std::floor(t + 0.5f);
    const float a = std::fabs(t);
    const float y = 16.f * t * (0.5f - a);
    return y * (0.775f + 0.225f * std::fabs(y));
}

}  // namespace

float perlin2(float x, float y, uint32_t seed) {
    const int xi = ifloor(x), yi = ifloor(y);
    const float fx = x - float(xi), fy = y - float(yi);
    const float u = fade(fx), v = fade(fy);
    const float a = grad2(hash2(xi, yi, seed), fx, fy), b = grad2(hash2(xi + 1, yi, seed), fx - 1, fy);
    const float c = grad2(hash2(xi, yi + 1, seed), fx, fy - 1), d = grad2(hash2(xi + 1, yi + 1, seed), fx - 1, fy - 1);
    return lerp(lerp(a, b, u), lerp(c, d, u), v);
}

float perlin2Periodic(float x, float y, int px, int py, uint32_t seed) {
    const int xi = ifloor(x), yi = ifloor(y);
    const float fx = x - float(xi), fy = y - float(yi);
    const float u = fade(fx), v = fade(fy);
    const int x0 = floorMod(xi, px), x1 = floorMod(xi + 1, px), y0 = floorMod(yi, py), y1 = floorMod(yi + 1, py);
    const float a = grad2(hash2(x0, y0, seed), fx, fy), b = grad2(hash2(x1, y0, seed), fx - 1, fy);
    const float c = grad2(hash2(x0, y1, seed), fx, fy - 1), d = grad2(hash2(x1, y1, seed), fx - 1, fy - 1);
    return lerp(lerp(a, b, u), lerp(c, d, u), v);
}

float perlin3(float x, float y, float z, uint32_t seed) {
    const int xi = ifloor(x), yi = ifloor(y), zi = ifloor(z);
    const float fx = x - float(xi), fy = y - float(yi), fz = z - float(zi);
    const float u = fade(fx), v = fade(fy), w = fade(fz);
    const float a = lerp(grad3(hash3(xi, yi, zi, seed), fx, fy, fz), grad3(hash3(xi + 1, yi, zi, seed), fx - 1, fy, fz), u);
    const float b = lerp(grad3(hash3(xi, yi + 1, zi, seed), fx, fy - 1, fz), grad3(hash3(xi + 1, yi + 1, zi, seed), fx - 1, fy - 1, fz), u);
    const float c = lerp(grad3(hash3(xi, yi, zi + 1, seed), fx, fy, fz - 1), grad3(hash3(xi + 1, yi, zi + 1, seed), fx - 1, fy, fz - 1), u);
    const float d = lerp(grad3(hash3(xi, yi + 1, zi + 1, seed), fx, fy - 1, fz - 1), grad3(hash3(xi + 1, yi + 1, zi + 1, seed), fx - 1, fy - 1, fz - 1), u);
    return lerp(lerp(a, b, v), lerp(c, d, v), w);
}

float fbm2(float x, float y, int octaves, uint32_t seed, float lacunarity, float gain) {
    float sum = 0, amp = 1, norm = 0;
    for (int o = 0; o < octaves; ++o) {
        sum += amp * perlin2(x, y, seed + uint32_t(o) * 1013u);
        norm += amp;
        amp *= gain;
        x = x * lacunarity + 17.13f;
        y = y * lacunarity - 9.71f;
    }
    return sum / norm;
}

float fbm2Periodic(float x, float y, int px, int py, int octaves, uint32_t seed, float gain) {
    float sum = 0, amp = 1, norm = 0;
    for (int o = 0; o < octaves; ++o) {
        sum += amp * perlin2Periodic(x, y, px, py, seed + uint32_t(o) * 1013u);
        norm += amp;
        amp *= gain;
        x *= 2; y *= 2; px *= 2; py *= 2;
    }
    return sum / norm;
}

float ridged2(float x, float y, int octaves, uint32_t seed, float gain) {
    float sum = 0, amp = 1, norm = 0, weight = 1;
    for (int o = 0; o < octaves; ++o) {
        float n = 1.f - std::fabs(perlin2(x, y, seed + uint32_t(o) * 1013u)) * 1.6f;
        n = std::max(n, 0.f);
        n *= n * weight;
        weight = clamp01(n * 2.f);
        sum += n * amp;
        norm += amp;
        amp *= gain;
        x = x * 2.03f + 5.2f;
        y = y * 2.03f + 1.3f;
    }
    return sum / norm;
}

Cell2 cellular2(float x, float y, uint32_t seed, float jitter) {
    const int xi = ifloor(x), yi = ifloor(y);
    float d1 = 1e9f, d2 = 1e9f;
    Cell2 r{};
    for (int j = -1; j <= 1; ++j)
        for (int i = -1; i <= 1; ++i) {
            const uint32_t h = hash2(xi + i, yi + j, seed);
            const float px = float(xi + i) + 0.5f + (hashFloat(h) - 0.5f) * jitter;
            const float py = float(yi + j) + 0.5f + (hashFloat(mix32(h + 77u)) - 0.5f) * jitter;
            const float dx = px - x, dy = py - y, d = dx * dx + dy * dy;
            if (d < d1) { d2 = d1; d1 = d; r.toPoint = {dx, dy}; r.id = h; }
            else if (d < d2) d2 = d;
        }
    r.d1 = std::sqrt(d1);
    r.d2 = std::sqrt(d2);
    return r;
}

Vec2 directionalWaves(float x, float y, Vec2 dir, float wavesPerCell, uint32_t seed) {
    const int xi = ifloor(x), yi = ifloor(y);
    const float fx = x - float(xi), fy = y - float(yi);
    const float sx = -dir.y * wavesPerCell, sy = dir.x * wavesPerCell;   // phase grows across the slope
    float c = 0, s = 0, norm = 0;
    for (int j = -1; j <= 2; ++j)
        for (int i = -1; i <= 2; ++i) {
            const uint32_t h = hash2(xi + i, yi + j, seed);
            const float vx = fx - float(i) - (float(h & 0xFFFF) / 65536.f - 0.5f) * 0.8f + 0.f;
            const float vy = fy - float(j) - (float(h >> 16) / 65536.f - 0.5f) * 0.8f + 0.f;
            const float d = vx * vx + vy * vy;
            // compact bell curve: smooth, and exactly zero before the packet leaves the 4 x 4 neighbourhood
            const float k = 1.f - d * (1.f / 2.25f);
            if (k <= 0) continue;
            const float w = k * k * k * k;
            const float t = vx * sx + vy * sy;
            c += w * fastSinTurns(t + 0.25f);
            s += w * fastSinTurns(t);
            norm += w;
        }
    return norm > 1e-6f ? Vec2{c / norm, s / norm} : Vec2{1, 0};
}

}  // namespace bc::noise
