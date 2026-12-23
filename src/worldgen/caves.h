// The world below: winding tunnels, halls that grow with depth, ravines, and at the very bottom the Deep, a cavern layer
// that runs on for kilometres with its own lakes, forests and seas of lava.
#pragma once
#include "worldgen/terrain.h"

namespace bc {

class Caves {
public:
    static constexpr int kLiquidLevel = 13;   // y of the surface of the lakes in the Deep

    explicit Caves(uint32_t seed) : seed_(seed) {}

    struct Column {
        float roof = 1e9f;                    // nothing opens above this y (keeps rivers and the sea from draining)
        float ground = 0;
        float entrance = 0;                   // how freely caves may break through the surface here
        float deepFloor = 0, deepRoof = 0;    // the Deep, absent when roof <= floor
        float pillar = 9;                     // distance to the nearest pillar of the Deep, in radii
        float ravine = 0;                     // blocks inside the walls of a ravine at its top, <= 0 outside
        float ravineFloor = 0;
        float border = 0;                     // blocks to the next cave region of the Deep
        CaveBiome upper = CaveBiome::Bare, deep = CaveBiome::Bare;
    };
    Column column(int x, int z, const bc::Column& c, float roof) const;

    struct Field { float a, b, hall; };       // smooth enough to be interpolated over 4 blocks
    Field sample(float x, float y, float z) const;

    bool open(const Column& c, const Field& f, int y) const {
        const float fy = float(y);
        if (y < 4 || fy > c.roof) return false;
        const float depth = c.ground - fy;
        if (c.border < 5.f && y <= kLiquidLevel + 1) return false;   // a rim between lakes of different kinds
        if (fy > c.deepFloor && fy < c.deepRoof) {
            const float t = (fy - c.deepFloor) / (c.deepRoof - c.deepFloor) * 2.f - 1.f;
            return c.pillar > 1.f + 1.5f * t * t * t * t + 0.3f * f.a;
        }
        const float cover = std::max(c.entrance, smoothstep(3.f, 14.f, depth));
        const float width = (0.050f + 0.042f * smoothstep(15.f, 150.f, depth)) * cover;
        if (std::max(std::fabs(f.a), std::fabs(f.b)) < width) return true;
        if (depth > 9.f && f.hall > 0.50f - 0.17f * smoothstep(20.f, 140.f, depth)) return true;
        if (c.ravine > 0.f && fy > c.ravineFloor) {
            const float up = (fy - c.ravineFloor) / std::max(c.ground - c.ravineFloor, 1.f);
            return c.ravine > (1.f - up) * 2.8f + 1.3f * f.b;
        }
        return false;
    }

    // Same question for a single block near the surface, without the roof: tells trees where not to stand.
    bool openNearSurface(int x, int y, int z, const bc::Column& c) const;

private:
    uint32_t seed_;
};

}  // namespace bc
