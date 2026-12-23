// Gradient noise in 2D and 3D, roughly in [-1, 1]. Pure functions of position and seed.
#pragma once
#include "core/math.h"
#include "core/random.h"

namespace bc::noise {

float perlin2(float x, float y, uint32_t seed);
float perlin3(float x, float y, float z, uint32_t seed);
// Tiles with the given integer periods; the planet-scale maps wrap around with it.
float perlin2Periodic(float x, float y, int px, int py, uint32_t seed);

float fbm2(float x, float y, int octaves, uint32_t seed, float lacunarity = 2.f, float gain = 0.5f);
float fbm2Periodic(float x, float y, int px, int py, int octaves, uint32_t seed, float gain = 0.5f);
// 1 on the ridge lines, falling off to 0.
float ridged2(float x, float y, int octaves, uint32_t seed, float gain = 0.5f);

struct Cell2 {
    float d1, d2;       // distance to the nearest and second nearest point, in cells
    Vec2 toPoint;       // from the sample to the nearest point
    uint32_t id;        // hash of the nearest cell
};
Cell2 cellular2(float x, float y, uint32_t seed, float jitter = 1.f);

// Stripes that run along a direction which may change from place to place, as (cos, sin) of their phase. Sixteen
// overlapping wave packets, one per lattice cell, are blended, so a point needs no knowledge of its surroundings.
// This is what lets gullies follow the slope of the land (after Clay John's and Rune Skovbo Johansen's erosion noise).
Vec2 directionalWaves(float x, float y, Vec2 dir, float wavesPerCell, uint32_t seed);

}  // namespace bc::noise
