#include "worldgen/mapview.h"

#include <algorithm>
#include <cmath>

#include "core/jobs.h"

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

}  // namespace bc
