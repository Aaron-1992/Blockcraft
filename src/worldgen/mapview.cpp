#include "worldgen/mapview.h"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "core/jobs.h"
#include "core/random.h"

namespace bc {

std::vector<uint8_t> drawMap(const Terrain& t, int x0, int z0, int width, int height, int step) {
    std::vector<uint8_t> img(size_t(width) * size_t(height) * 3);
    const auto stride = size_t(width + 1);
    std::vector<Column> cols(stride * size_t(height + 1));
    constexpr int tile = 32;
    parallelFor((height + tile) / tile, [&](int b, int e) {
        for (int tz = b; tz < e; ++tz)
            for (int tx = 0; tx <= width / tile; ++tx) {
                const int px = tx * tile, pz = tz * tile, qx = std::min(px + tile, width + 1), qz = std::min(pz + tile, height + 1);
                if (px >= qx || pz >= qz) continue;
                const Terrain::Area area(t, x0 + px * step, z0 + pz * step, x0 + qx * step, z0 + qz * step);
                for (int z = pz; z < qz; ++z)
                    for (int x = px; x < qx; ++x) cols[size_t(z) * stride + size_t(x)] = area.at(x0 + x * step, z0 + z * step);
            }
    });
    for (int z = 0; z < height; ++z)
        for (int x = 0; x < width; ++x) {
            const Column& c = cols[size_t(z) * stride + size_t(x)];
            const Column &r = cols[size_t(z) * stride + size_t(x + 1)], &d = cols[size_t(z + 1) * stride + size_t(x)];
            Vec3 col = biomeInfo(c.biome).mapColour;
            if (c.temperature < -0.5f && !c.sea) col = lerp(col, {0.95f, 0.97f, 1.f}, 0.7f);
            float shade = 1.f - ((r.height - c.height) + (d.height - c.height)) * 0.30f / float(step);   // light from the upper left
            if (c.islandTop > c.islandBottom) {
                col = {0.55f, 0.80f, 0.55f};
                shade = 1.f - ((r.islandTop - c.islandTop) + (d.islandTop - c.islandTop)) * 0.05f;
            } else if (c.wet()) {
                const float depth = clamp01((float(c.waterTop) - c.height) / 60.f);
                if (c.lava) col = {1.f, 0.45f, 0.05f};
                else col = lerp(Vec3{0.25f, 0.55f, 0.70f}, Vec3{0.04f, 0.13f, 0.34f}, std::sqrt(depth));
                shade = 1.f - 0.06f * float(r.waterTop != c.waterTop || d.waterTop != c.waterTop);
            }
            col = col * std::clamp(shade, 0.35f, 1.45f);
            for (int k = 0; k < 3; ++k) img[(size_t(z) * size_t(width) + size_t(x)) * 3 + size_t(k)] = uint8_t(clamp01(col[k]) * 255.f);
        }
    return img;
}

// The flat map, sampled on sphere directions and shaded like a globe in space: night on one side, a bright
// terminator, a thin limb of atmosphere. The picture tiles around the planet, so the round world reads as one piece.
void drawPlanet(const Terrain& t, std::vector<uint8_t>& rgb, int width, int height) {
    const std::vector<uint8_t> flat = drawMap(t, 0, 0, 512, 512, Atlas::kSpan / 512);
    auto sample = [&](float u, float v) {
        const int x = int(std::floor(u * 512.f)) & 511, y = int(std::floor(v * 512.f)) & 511;
        const uint8_t* p = &flat[(size_t(y) * 512 + size_t(x)) * 3];
        return Vec3{p[0] / 255.f, p[1] / 255.f, p[2] / 255.f};
    };
    const float cx = width * 0.5f, cy = height * 0.5f, R = std::min(width, height) * 0.46f;
    const Vec3 sun = normalize(Vec3{0.55f, 0.35f, 0.76f});
    parallelFor(height, [&](int b, int e) {
        for (int y = b; y < e; ++y)
            for (int x = 0; x < width; ++x) {
                const float dx = (x + 0.5f - cx) / R, dy = (y + 0.5f - cy) / R, d2 = dx * dx + dy * dy;
                uint8_t* out = &rgb[(size_t(y) * size_t(width) + size_t(x)) * 4];
                if (d2 > 1.f) {   // space, with a few stars
                    const uint32_t h = hash3(x, y, 77, 3);
                    const float star = h % 997 == 0 ? 0.35f + 0.5f * float(h >> 10 & 1) : 0.f;
                    out[0] = out[1] = out[2] = uint8_t(star * 255.f);
                    out[3] = 255;
                    continue;
                }
                const Vec3 n{dx, -dy, std::sqrt(1.f - d2)};   // planet space: +y north, sun from the upper right
                const float lon = std::atan2(n.z, n.x), lat = std::asin(std::clamp(n.y, -1.f, 1.f));
                const float u = lon / (2.f * std::numbers::pi_v<float>) + 0.5f, v = 0.5f - lat / std::numbers::pi_v<float>;
                const float day = std::clamp(dot(n, sun) * 1.6f + 0.25f, 0.f, 1.15f);
                const float terminator = std::exp(-std::pow(dot(n, sun) * 4.f, 2.f)) * 0.35f;
                const float atmosphere = std::pow(std::clamp(1.f - n.z, 0.f, 1.f), 3.f) * 0.55f;
                Vec3 col = sample(u, v) * (0.06f + day);
                col += Vec3{0.9f, 0.45f, 0.2f} * terminator + Vec3{0.35f, 0.55f, 1.1f} * atmosphere;
                for (int k = 0; k < 3; ++k) out[k] = uint8_t(clamp01(col[k]) * 255.f);
                out[3] = 255;
            }
    });
}

}  // namespace bc
