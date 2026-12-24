#include "worldgen/terrain.h"

#include <algorithm>
#include <cmath>

#include "core/noise.h"

namespace bc {

using noise::cellular2;
using noise::fbm2;
using noise::perlin2;
using noise::perlin3;
using noise::ridged2;

namespace {
constexpr float kInvCell = 1.f / float(Atlas::kCell);
constexpr float kRiverStart = 190.f;       // discharge from which a stream is wide enough to be a river of blocks
constexpr float kNoFluid = -1e9f;
constexpr float kLapse = 0.0052f;          // cooling per block of altitude

float riverWidth(float discharge) { return 1.6f + 2.1f * std::pow(discharge / kRiverStart, 0.42f); }

// Flat treads with steep risers between them.
float terrace(float h, float step, float riser) {
    const float k = std::floor(h / step), f = h / step - k;
    return (k + smoothstep(0.5f - riser, 0.5f + riser, f)) * step;
}
}  // namespace

Terrain::Terrain(std::shared_ptr<const Atlas> atlas) : atlas_(std::move(atlas)), seed_(atlas_->seed() * 0x9E3779B1u + 77u) {}

Terrain::Area::Area(const Terrain& t, int x0, int z0, int x1, int z1) : t_(t) {
    constexpr int reach = 7;   // cells: widest river + its valley + the domain warp
    collectRivers(floorDiv(x0, Atlas::kCell) - reach, floorDiv(z0, Atlas::kCell) - reach, floorDiv(x1, Atlas::kCell) + reach, floorDiv(z1, Atlas::kCell) + reach);
    const float mx = float(x0 + x1) * 0.5f, mz = float(z0 + z1) * 0.5f, half = float(std::max(x1 - x0, z1 - z0)) * 0.5f;
    for (Volcano v : t.atlas_->volcanoes()) {
        v.x += std::round((mx - v.x) / Atlas::kSpan) * Atlas::kSpan;
        v.z += std::round((mz - v.z) / Atlas::kSpan) * Atlas::kSpan;
        const float r = v.radius * 1.8f + half * 1.5f + 64.f;
        if ((v.x - mx) * (v.x - mx) + (v.z - mz) * (v.z - mz) < r * r) volcanoes_.push_back(v);
    }
    collectIslands(x0, z0, x1, z1);
}

// Whole islands held up by nothing, gathered in a few regions of the world.
void Terrain::Area::collectIslands(int x0, int z0, int x1, int z1) {
    constexpr int cell = 210;
    constexpr float reach = 80.f;
    const uint32_t s = t_.seed_ + 90;
    for (int cz = ifloor((float(z0) - reach) / cell); cz <= ifloor((float(z1) + reach) / cell); ++cz)
        for (int cx = ifloor((float(x0) - reach) / cell); cx <= ifloor((float(x1) + reach) / cell); ++cx) {
            Rng rng(s, cx, cz, 1);
            Island i;
            i.x = (float(cx) + rng.range(0.2f, 0.8f)) * cell;
            i.z = (float(cz) + rng.range(0.2f, 0.8f)) * cell;
            const float region = smoothstep(0.24f, 0.36f, fbm2(i.x * (1 / 1700.f), i.z * (1 / 1700.f), 2, s + 1));
            if (!rng.chance(region * 0.75f)) continue;
            const float size = rng.unit();
            i.radius = 15.f + 50.f * size * size;
            const float ground = std::max(0.f, macro(i.x, i.z).height);
            i.y = float(kSeaLevel) + std::max(ground + 60.f, 96.f) + i.radius * 0.8f + rng.range(0.f, 44.f);
            const float angle = rng.range(0.f, kTau);
            i.stream = i.radius > 24.f ? Vec2{std::cos(angle), std::sin(angle)} : Vec2{};
            i.id = rng.next();
            if (i.y >= float(kHeight) - 70.f) continue;
            islands_.push_back(i);
            if (i.radius > 34.f && rng.chance(0.5f))   // shards that broke away and stayed nearby
                for (int k = 0, shards = rng.range(1, 3); k < shards; ++k) {
                    Island s = i;
                    s.id = rng.next();
                    s.radius = rng.range(5.f, 11.f);
                    const float a = rng.range(0.f, kTau), off = i.radius + s.radius + rng.range(6.f, 30.f);
                    s.x += std::cos(a) * off;
                    s.z += std::sin(a) * off;
                    s.y += rng.range(-26.f, 18.f);
                    s.stream = {};
                    if (s.y > 40.f && s.y < float(kHeight) - 70.f) islands_.push_back(s);
                }
        }
}

// Rivers follow the flow directions of the atlas as smooth curves through (slightly displaced) cell centres. Water
// levels come from the same cells, so they fall steadily towards the sea.
void Terrain::Area::collectRivers(int cx0, int cz0, int cx1, int cz1) {
    const Atlas& a = *t_.atlas_;
    auto node = [&](int cx, int cz) {
        const uint32_t h = hash2(cx & (Atlas::kSize - 1), cz & (Atlas::kSize - 1), t_.seed_ + 5);
        return Vec2{(float(cx) + 0.5f + (float(h & 0xFFFF) / 65536.f - 0.5f) * 0.62f) * Atlas::kCell,
                    (float(cz) + 0.5f + (float(h >> 16) / 65536.f - 0.5f) * 0.62f) * Atlas::kCell};
    };
    auto surface = [&](int i) { return a.hasLake(i) ? a.lakeLevel(i) : std::max(a.height(i), 0.f); };
    for (int cz = cz0; cz <= cz1; ++cz)
        for (int cx = cx0; cx <= cx1; ++cx) {
            const int i = Atlas::index(cx, cz);
            const uint8_t d = a.flowDir(i);
            if (d == Atlas::kNoFlow || a.discharge(i) < kRiverStart) continue;
            const int nx = cx + Atlas::kDx[d], nz = cz + Atlas::kDz[d], n = Atlas::index(nx, nz);
            if (a.hasLake(i) && a.hasLake(n)) continue;
            const Vec2 p = node(cx, cz), q = node(nx, nz), out = (p + q) * 0.5f;
            const float hp = surface(i), hq = surface(n), hOut = (hp + hq) * 0.5f, wp = riverWidth(a.discharge(i));
            auto curve = [&](Vec2 from, float hFrom, float wFrom) {
                Vec2 last = from;
                float lastH = hFrom, lastW = wFrom;
                for (int k = 1; k <= 4; ++k) {
                    const float u = float(k) * 0.25f, v = 1 - u;
                    const Vec2 at = from * (v * v) + p * (2 * u * v) + out * (u * u);
                    const float h = hFrom * v * v + hp * 2 * u * v + hOut * u * u, w = lerp(wFrom, wp, u);
                    reaches_.push_back({last, at, lastH, h, lastW, w});
                    last = at; lastH = h; lastW = w;
                }
            };
            bool source = true;
            for (int k = 0; k < 8; ++k) {   // every tributary gets its own bend into this cell
                const int ux = cx - Atlas::kDx[k], uz = cz - Atlas::kDz[k], u = Atlas::index(ux, uz);
                if (a.flowDir(u) != k || a.discharge(u) < kRiverStart) continue;
                source = false;
                curve((node(ux, uz) + p) * 0.5f, (surface(u) + hp) * 0.5f, riverWidth(a.discharge(u)));
            }
            if (source) reaches_.push_back({p, out, hp, hOut, 1.2f, wp});
            if (a.flowDir(n) == Atlas::kNoFlow || a.hasLake(n)) reaches_.push_back({out, q, hOut, hq, wp, wp * 1.35f});   // mouth
        }
}

// Height with a smooth (Catmull-Rom) surface through the cells, everything else bilinear.
Terrain::Area::Macro Terrain::Area::macro(float x, float z) const {
    const Atlas& a = *t_.atlas_;
    const float gx = x * kInvCell - 0.5f, gz = z * kInvCell - 0.5f;
    const int ix = ifloor(gx), iz = ifloor(gz);
    const float u = gx - float(ix), v = gz - float(iz);
    auto weights = [](float t, float* w, float* d) {
        const float t2 = t * t, t3 = t2 * t;
        w[0] = -0.5f * t3 + t2 - 0.5f * t; w[1] = 1.5f * t3 - 2.5f * t2 + 1; w[2] = -1.5f * t3 + 2 * t2 + 0.5f * t; w[3] = 0.5f * t3 - 0.5f * t2;
        d[0] = -1.5f * t2 + 2 * t - 0.5f; d[1] = 4.5f * t2 - 5 * t; d[2] = -4.5f * t2 + 4 * t + 0.5f; d[3] = 1.5f * t2 - t;
    };
    float wx[4], dx[4], wz[4], dz[4];
    weights(u, wx, dx);
    weights(v, wz, dz);
    Macro m{};
    for (int j = 0; j < 4; ++j) {
        float row = 0, slope = 0;
        for (int i = 0; i < 4; ++i) {
            const float h = a.height(Atlas::index(ix + i - 1, iz + j - 1));
            row += h * wx[i];
            slope += h * dx[i];
        }
        m.height += row * wz[j];
        m.gradient.x += slope * wz[j] * kInvCell;
        m.gradient.y += row * dz[j] * kInvCell;
    }
    float carried = 0;
    for (int j = 0; j < 2; ++j)
        for (int i = 0; i < 2; ++i) {
            const int k = Atlas::index(ix + i, iz + j);
            const float w = (i ? u : 1 - u) * (j ? v : 1 - v);
            m.temperature += w * a.temperature(k);
            m.humidity += w * a.humidity(k);
            m.uplift += w * a.uplift(k);
            m.hardness += w * a.hardness(k);
            carried += w * std::log2(1.f + a.discharge(k));
        }
    m.crest = std::clamp(1.3f - carried * 0.34f, -1.f, 1.f);   // little water passes = near a crest, much = valley floor
    return m;
}

// How deep inside a lake a point is (0.5 = shore), and the level of that lake.
float Terrain::Area::lake(float x, float z, float& level) const {
    const Atlas& a = *t_.atlas_;
    const float gx = x * kInvCell - 0.5f, gz = z * kInvCell - 0.5f;
    const int ix = ifloor(gx + 0.5f), iz = ifloor(gz + 0.5f);
    const float u = gx - float(ix), v = gz - float(iz);
    const float wx[3] = {0.5f * (0.5f - u) * (0.5f - u), 0.75f - u * u, 0.5f * (0.5f + u) * (0.5f + u)};
    const float wz[3] = {0.5f * (0.5f - v) * (0.5f - v), 0.75f - v * v, 0.5f * (0.5f + v) * (0.5f + v)};
    float sum = 0, best = 0;
    level = kNoFluid;
    for (int j = 0; j < 3; ++j)
        for (int i = 0; i < 3; ++i) {
            const int k = Atlas::index(ix + i - 1, iz + j - 1);
            if (!a.hasLake(k)) continue;
            const float w = wx[i] * wz[j];
            sum += w;
            if (w > best) { best = w; level = a.lakeLevel(k); }
        }
    return sum;
}

// Erosion below the resolution of the atlas: ridges and gullies run down the slope, and each finer set branches off the
// flanks of the one before. Fades out on flat ground.
float Terrain::gullies(float x, float z, Vec2 gradient, float crest) const {
    const float steep = length(gradient);
    if (steep < 0.05f) return 0;
    const Vec2 dir = gradient / steep;
    Vec2 slope = dir;
    float mask = smoothstep(0.05f, 0.50f, steep), target = crest, sum = 0;
    float wave = 46.f, amp = std::min(steep, 1.2f) * wave * 0.125f * smoothstep(0.05f, 0.2f, steep);
    for (int octave = 0; octave < 3; ++octave) {
        const float packet = wave * 1.5f;
        const Vec2 along = normalize(slope);
        Vec2 w = noise::directionalWaves(x / packet, z / packet, along, packet / wave, seed_ + 900u + uint32_t(octave));
        const float len = length(w);
        w = w * (std::min(len * 2.f, 1.f) / std::max(len, 1e-4f));   // weak interference becomes a clean ridge
        const float shape = lerp(target, w.x, mask);
        sum += shape * amp;
        const float side = w.y > 0 ? -1.f : 1.f;
        slope = along + Vec2{-along.y, along.x} * (side * 0.85f);
        mask *= smoothstep(0.f, 0.55f, std::fabs(w.y));   // keep crests and creases of the larger set intact
        target = shape;
        wave *= 0.48f;
        amp *= 0.50f;
    }
    return sum;
}

Column Terrain::Area::at(int xi, int zi) const {
    const uint32_t s = t_.seed_;
    const float x = float(xi) + 0.5f, z = float(zi) + 0.5f;
    // Bend the grid of the atlas out of sight.
    const float wx = x + 7.f * perlin2(x * (1 / 47.f), z * (1 / 47.f), s + 1) + 17.f * perlin2(x * (1 / 190.f), z * (1 / 190.f), s + 2);
    const float wz = z + 7.f * perlin2(x * (1 / 47.f), z * (1 / 47.f), s + 3) + 17.f * perlin2(x * (1 / 190.f), z * (1 / 190.f), s + 4);
    const Macro m = macro(wx, wz);

    Column c;
    c.uplift = m.uplift;
    c.hardness = m.hardness;
    c.humidity = clamp01(m.humidity + 0.05f * perlin2(x * (1 / 90.f), z * (1 / 90.f), s + 7));
    c.slope = length(m.gradient);
    float h = m.height;
    if (h > -20.f) h += t_.gullies(wx, wz, m.gradient, m.crest);
    shapeLandforms(c, h, x, z, m);
    float lavaLevel = kNoFluid, craterLake = kNoFluid;
    shapeVolcanoes(c, h, x, z, lavaLevel, craterLake);
    c.temperature = m.temperature + 0.05f * perlin2(x * (1 / 120.f), z * (1 / 120.f), s + 8) - std::max(h, 0.f) * kLapse;
    shapeWater(c, h, wx, wz, lavaLevel, craterLake);
    cenotes(c, x, z, m);
    // The highest summits bow to the build limit instead of being cut off by it.
    constexpr float kFree = float(kSeaLevel) + 235.f, kLimit = float(kHeight) - 34.f;
    if (c.height > kFree) c.height = kFree + (kLimit - kFree) * (1.f - std::exp(-(c.height - kFree) / (kLimit - kFree)));
    c.height = std::max(c.height, 6.f);
    c.biome = classify(c, x, z, m);
    floatingIslands(c, x, z);
    return c;
}

// Regional landforms. Each has a weight that fades in and out over a few dozen blocks.
void Terrain::Area::shapeLandforms(Column& c, float& h, float x, float z, const Macro& m) const {
    const uint32_t s = t_.seed_;
    const float t = m.temperature, wet = m.humidity;
    const float flat = 1.f - smoothstep(0.10f, 0.45f, c.slope);
    const float inland = smoothstep(2.f, 9.f, h);

    // rolling ground, so that plains are never a table
    h += flat * inland * (4.5f * fbm2(x * (1 / 130.f), z * (1 / 130.f), 3, s + 20) + 0.4f * perlin2(x * (1 / 29.f), z * (1 / 29.f), s + 21));
    if (h < 0) h += 5.f * fbm2(x * (1 / 80.f), z * (1 / 80.f), 3, s + 22) * smoothstep(-2.f, -14.f, h);

    // beaches: ease the last blocks above and below the waterline
    if (h > -5.f && h < 5.f && c.slope < 0.45f) h = h > 0 ? h * h * (1 / 5.f) + 0.25f : -h * h * (1 / 5.f);

    // dunes: long backs, steep lee sides
    const float dune = smoothstep(0.24f, 0.14f, wet) * smoothstep(0.15f, 0.35f, t) * smoothstep(0.42f, 0.25f, m.uplift) * inland * flat;
    if (dune > 0.01f) {
        const float a = 0.8f + 1.2f * perlin2(x * (1 / 2100.f), z * (1 / 2100.f), s + 30);
        const float bend = 0.75f * perlin2(x * (1 / 150.f), z * (1 / 150.f), s + 31) + 0.25f * perlin2(x * (1 / 47.f), z * (1 / 47.f), s + 32);
        const float u = (x * std::cos(a) + z * std::sin(a)) * (1 / 74.f) + bend, f = u - std::floor(u);
        const float back = f < 0.78f ? smoothstep(0.f, 0.78f, f) : 1.f - smoothstep(0.78f, 1.f, f);
        const float size = 6.f + 17.f * smoothstep(-0.25f, 0.4f, fbm2(x * (1 / 420.f), z * (1 / 420.f), 2, s + 33));
        h += dune * back * size;
    }

    // mesas: caprock country in dry air, cut into steps, with slot canyons through the plateaus
    const float mesa = smoothstep(0.62f, 0.8f, m.hardness) * smoothstep(0.42f, 0.30f, wet) * smoothstep(-0.25f, 0.f, t) * inland;
    if (mesa > 0.01f) {
        const float lift = h + 26.f * smoothstep(-0.05f, 0.20f, fbm2(x * (1 / 260.f), z * (1 / 260.f), 4, s + 40));
        const float edge = 3.5f * perlin2(x * (1 / 18.f), z * (1 / 18.f), s + 41);
        float stepped = terrace(lift + edge, 17.f, 0.20f) + 1.5f;
        const float slot = std::fabs(perlin2(x * (1 / 170.f), z * (1 / 170.f), s + 42) + 0.12f * perlin2(x * (1 / 30.f), z * (1 / 30.f), s + 43));
        stepped = lerp(stepped, std::min(stepped, 7.f + 0.12f * stepped), smoothstep(0.055f, 0.022f, slot));
        h = lerp(h, stepped, mesa);
        c.roughness = std::max(c.roughness, mesa * 2.5f);
    }

    // sediment country elsewhere: ledges and cliff bands on the slopes
    const float ledges = smoothstep(0.05f, 0.25f, fbm2(x * (1 / 900.f), z * (1 / 900.f), 2, s + 45)) * smoothstep(0.35f, 0.7f, c.slope) * (1 - mesa);
    if (ledges > 0.01f) h = lerp(h, terrace(h + 2.5f * perlin2(x * (1 / 25.f), z * (1 / 25.f), s + 46), 13.f, 0.30f), ledges * 0.55f);

    // karst: steep green towers over warm wet lowland
    const float karst = smoothstep(0.52f, 0.66f, wet) * smoothstep(0.20f, 0.32f, t) * smoothstep(0.10f, 0.22f, t_.karstRegion(x, z)) * inland *
                        smoothstep(0.6f, 0.4f, m.uplift);
    if (karst > 0.01f) {
        const float jx = x + 9.f * perlin2(x * (1 / 24.f), z * (1 / 24.f), s + 51), jz = z + 9.f * perlin2(x * (1 / 24.f), z * (1 / 24.f), s + 52);
        const noise::Cell2 k = cellular2(jx * (1 / 58.f), jz * (1 / 58.f), s + 53, 0.8f);
        const float r = hashFloat(mix32(k.id + 1)), radius = 0.20f + 0.16f * hashFloat(mix32(k.id + 2));
        const float stands = smoothstep(0.f, 0.12f, karst - 0.88f * hashFloat(mix32(k.id + 3)));   // fewer towers at the edge, not lower ones
        if (r > 0.22f) h += stands * (34.f + 88.f * r * r) * smoothstep(radius + 0.045f, radius - 0.045f, k.d1) * (1.f - 0.25f * smoothstep(0.f, radius, k.d1));
        c.roughness = std::max(c.roughness, karst * 4.f);
    }

    // stone pillars: slim columns standing in misty temperate valleys
    const float pillars = smoothstep(0.45f, 0.6f, wet) * smoothstep(-0.35f, -0.1f, t) * smoothstep(0.3f, 0.1f, t) *
                          smoothstep(0.16f, 0.26f, fbm2(x * (1 / 1200.f), z * (1 / 1200.f), 2, s + 55)) * inland;
    if (pillars > 0.01f) {
        const float jx = x + 5.f * perlin2(x * (1 / 13.f), z * (1 / 13.f), s + 56), jz = z + 5.f * perlin2(x * (1 / 13.f), z * (1 / 13.f), s + 57);
        const noise::Cell2 k = cellular2(jx * (1 / 31.f), jz * (1 / 31.f), s + 58, 0.75f);
        const float r = hashFloat(mix32(k.id + 1)), radius = 0.16f + 0.15f * hashFloat(mix32(k.id + 2));
        const float gather = smoothstep(0.02f, 0.25f, fbm2(x * (1 / 170.f), z * (1 / 170.f), 2, s + 59));
        const float stands = smoothstep(0.f, 0.12f, pillars * gather - 0.88f * hashFloat(mix32(k.id + 3)));
        if (r > 0.3f) h += stands * (45.f + 105.f * r) * smoothstep(radius + 0.05f, radius - 0.05f, k.d1);
        c.roughness = std::max(c.roughness, pillars * 2.5f);
    }

    // salt flats: the lowest ground of dry basins is dead level
    const float saltPan = smoothstep(0.22f, 0.12f, wet) * smoothstep(0.18f, 0.34f, fbm2(x * (1 / 800.f), z * (1 / 800.f), 2, s + 62)) * smoothstep(0.3f, 0.15f, m.uplift) * inland;
    if (saltPan > 0.01f) h = lerp(h, std::floor(m.height * 0.25f) * 4.f + 3.6f, smoothstep(0.3f, 0.9f, saltPan));

    // crevasses in the polar ice
    const float ice = smoothstep(-0.72f, -0.82f, t) * inland;
    if (ice > 0.01f) {
        h += ice * (9.f + 5.f * fbm2(x * (1 / 200.f), z * (1 / 200.f), 2, s + 64));
        const float crack = std::fabs(perlin2(x * (1 / 95.f) + 0.4f * perlin2(x * (1 / 40.f), z * (1 / 40.f), s + 65), z * (1 / 38.f), s + 66));
        h -= ice * 22.f * smoothstep(0.050f, 0.015f, crack) * smoothstep(0.f, 0.25f, perlin2(x * (1 / 310.f), z * (1 / 310.f), s + 67));
    }

    // sea stacks and skerries off hard-rock coasts, atolls in warm deep water
    if (h < 2.f && h > -22.f && m.hardness > 0.4f) {
        const noise::Cell2 k = cellular2(x * (1 / 27.f), z * (1 / 27.f), s + 70, 0.9f);
        const float zone = smoothstep(0.12f, 0.3f, fbm2(x * (1 / 500.f), z * (1 / 500.f), 2, s + 71)) * smoothstep(0.4f, 0.55f, m.hardness) * smoothstep(-22.f, -10.f, h);
        const float r = hashFloat(mix32(k.id + 3));
        if (r > 0.45f) h += zone * (8.f - h) * (0.6f + 2.4f * (r - 0.45f)) * smoothstep(0.27f, 0.19f, k.d1);
    }
    if (h < -30.f && t > 0.25f) {
        const noise::Cell2 k = cellular2(x * (1 / 900.f), z * (1 / 900.f), s + 72, 0.6f);
        const float radius = 90.f + 90.f * hashFloat(mix32(k.id + 4)), d = k.d1 * 900.f + 14.f * perlin2(x * (1 / 45.f), z * (1 / 45.f), s + 73);
        if (hashFloat(k.id) < 0.35f && d < radius * 1.9f) {
            const float ring = std::exp(-(d - radius) * (d - radius) / 260.f), lagoon = smoothstep(radius + 10.f, radius - 20.f, d);
            h = std::max(h, lerp(lerp(h, -11.f, lagoon), 3.6f, ring));
        }
    }

    // cliffs crumble: loose rock on steep hard slopes, wild overhangs in a few shattered places
    const float cliff = smoothstep(0.55f, 1.0f, c.slope) * smoothstep(6.f, 25.f, h);
    const float shattered = smoothstep(0.30f, 0.42f, fbm2(x * (1 / 700.f), z * (1 / 700.f), 2, s + 75)) * inland * smoothstep(0.18f, 0.4f, m.uplift);
    c.roughness = std::max({c.roughness, cliff * (2.f + 3.5f * m.hardness), shattered * 22.f});
    h += shattered * 14.f;
}

void Terrain::Area::shapeVolcanoes(Column& c, float& h, float x, float z, float& lavaLevel, float& craterLake) const {
    for (const Volcano& v : volcanoes_) {
        const float dx = x - v.x, dz = z - v.z, wobble = 1.f + 0.13f * perlin2(x * (1 / 41.f), z * (1 / 41.f), t_.seed_ + 80);
        const float d = std::sqrt(dx * dx + dz * dz) * wobble;
        c.volcanic = std::max(c.volcanic, smoothstep(v.radius * 1.45f, v.radius * 0.55f, d) * (v.active ? 1.f : 0.75f));
        if (d > v.radius * 1.3f) continue;
        // The atlas cannot resolve the summit: cut the crater into a cone that blends back into the land over the whole
        // flank, so no ring of cliff is left where the shaping stops. The rim the lake must stay under is the real one:
        // the lowest ground on the crater circle, sampled from the atlas, not the cone's nominal height - on low ground
        // the nominal rim stands above the land and the lake ends up a tower of water with nothing holding it.
        float ringLow = 1e9f;
        for (int k = 0; k < 8; ++k) {
            const float a = float(k) * (kTau / 8.f);
            ringLow = std::min(ringLow, macro(v.x + std::cos(a) * v.crater, v.z + std::sin(a) * v.crater).height);
        }
        const float rim = std::min(v.height * std::pow(1.f - v.crater / v.radius, 1.75f) + std::max(0.f, macro(v.x + v.radius * 1.05f, v.z).height) * 0.8f, ringLow + 4.f);
        const float depth = 12.f + v.crater * 0.42f, r = d / v.crater;
        float profile;
        if (r < 1.f) {
            profile = rim - depth * (1.f - r * r);
            profile = lerp(profile, rim, smoothstep(0.72f, 1.02f, r) * 0.55f);   // a rounded lip, never a wall of lava at the rim
            (v.active ? lavaLevel : craterLake) = rim - depth * 0.42f - 2.f;
        } else {
            const float down = (d - v.crater) / std::max(v.radius - v.crater, 1.f);
            profile = rim * std::pow(std::max(1.f - down * 0.92f, 0.f), 1.3f) + 2.5f * perlin2(x * (1 / 19.f), z * (1 / 19.f), t_.seed_ + 81);
        }
        const float w = smoothstep(v.radius * 1.28f, v.radius * 0.9f, d);
        h = lerp(h, std::min(h, profile + std::max(0.f, h - rim) * 0.25f), w * (r < 1.f ? 1.f : 0.85f));
        if (r < 1.f) {
            h = std::min(h, profile);
            h = lerp(h, std::max(h, profile), smoothstep(1.12f, 0.92f, r));   // where the land lies below the bowl, the bowl is built up to it
        }
        c.roughness = 0;
    }
}

// Rivers, lakes and the sea. Ground next to water is always raised to its level, so nothing can leak.
void Terrain::Area::shapeWater(Column& c, float h, float wx, float wz, float lavaLevel, float craterLake) const {
    float level = kNoFluid;
    if (lavaLevel > kNoFluid || craterLake > kNoFluid) {
        level = std::max(lavaLevel, craterLake);
        c.lava = lavaLevel > kNoFluid;
        c.height = float(kSeaLevel) + h;
        c.waterTop = std::max(kSeaLevel + ifloor(level), -1);
        if (c.waterTop <= c.ground()) { c.waterTop = -1; c.lava = false; }
        return;
    }

    float bank = 1e9f, river = 0, width = 0;
    for (const Reach& r : reaches_) {
        const Vec2 ab = r.b - r.a, ap = Vec2{wx, wz} - r.a;
        const float u = clamp01(dot(ap, ab) / std::max(dot(ab, ab), 1e-6f));
        const float w = lerp(r.widthA, r.widthB, u), d = length(ap - ab * u) - w * 0.5f;
        if (d < bank) { bank = d; river = lerp(r.levelA, r.levelB, u); width = w; }
    }
    float lakeLevel;
    float inLake = lake(wx, wz, lakeLevel);
    if (inLake > 0.f && lakeLevel > h + 10.f) inLake = 0.f;   // a lake whose surface stands above this land is somebody else's lake: it does not hang in the air here

    if (bank < 60.f) {
        // steep streams fall in steps: pools with small cascades between them
        const float fall = smoothstep(0.12f, 0.4f, c.slope);
        if (fall > 0) river = lerp(river, terrace(river, 5.f, 0.12f), fall);
        if (inLake > 0.f) river = std::max(river, lakeLevel);   // a river reaching a lake ends at the lake's own level, and flows in
        const float arid = smoothstep(0.15f, -0.25f, c.humidity);   // in dry country the stream is thinner and sits in its channel, not on a causeway of sand
        width *= 1.f - 0.35f * arid;
        const float valley = 5.f + width * 0.9f + 14.f * (1.f - smoothstep(0.08f, 0.5f, c.slope)) * smoothstep(3.f, 12.f, width);
        if (bank > 0) {
            const float k = smoothstep(0.f, valley, bank);
            const float floor = std::max(river, 0.f) + lerp(0.7f, 0.15f, arid) + bank * 0.05f * (1.f - 0.6f * arid);
            h = lerp(floor, h, k);
            if (bank < 3.5f) h = std::max(h, std::floor(river) + 0.05f);
        } else {
            const float across = 1.f + bank / std::max(width * 0.5f, 0.5f);   // 1 at the bank, 0 mid-stream
            const float depth = 1.2f + width * 0.13f;
            const float bed = std::floor(river) - 0.95f - depth * (1.f - across * across);
            h = h > bed ? bed : std::max(h, bed - 1.5f);   // the bed follows the land where the land is lower: no ribbon of water floating over a dip
            level = std::floor(river);
        }
        c.roughness *= smoothstep(6.f, 22.f, bank);
        c.bank = bank;
    }

    if (inLake > 0.f) {
        if (inLake > 0.5f) {
            const float bed = lakeLevel - 0.6f - 7.f * smoothstep(0.5f, 0.95f, inLake);
            h = h > bed ? bed : std::max(h, bed - 2.f);   // as with rivers: the bed may follow the land down a little, never fall away under the surface
            level = std::max(level, std::floor(lakeLevel));
        } else if (bank > width * 0.5f + 1.5f) {
            h = std::max(h, std::floor(lakeLevel) + 0.1f + 2.f * (0.5f - inLake));   // a shore all round - but never across a river's mouth
        } else if (bank >= 0.f) {
            h = std::min(h, std::floor(lakeLevel) - 0.4f);   // the channel cuts through the shore band and meets the lake
        }
        c.roughness = 0;
    }

    c.height = float(kSeaLevel) + h;
    if (h < 0.f && level < 0.f) { level = 0.f; c.sea = true; }
    if (h < 4.f) c.roughness = 0;
    if (level > kNoFluid) {
        const int top = kSeaLevel + ifloor(level);
        if (top > c.ground()) c.waterTop = top;
    }
}

// Flat tops with grass and trees, roots of bare rock, and a stream that falls off the edge of the bigger ones.
void Terrain::Area::floatingIslands(Column& c, float x, float z) const {
    for (const Island& i : islands_) {
        const float dx = x - i.x, dz = z - i.z;
        const float d = std::sqrt(dx * dx + dz * dz) / i.radius;
        if (d > 1.35f) continue;
        const float edge = 1.f + 0.24f * fbm2(x * (1 / 26.f), z * (1 / 26.f), 3, i.id);
        const float in = 1.f - d / edge;
        if (length(i.stream) > 0.f) {
            const float along = dx * i.stream.x + dz * i.stream.y, across = std::fabs(dx * i.stream.y - dz * i.stream.x + 3.f * perlin2(along * 0.06f, 0.5f, i.id + 3));
            const int level = ifloor(i.y) + 1;
            if (along > 0 && across < 1.6f) {
                if (in > 0.f) c.islandWater = level;
                else if (d < edge + 3.2f / i.radius) c.fallTop = level;
            }
        }
        if (in <= 0.f) continue;
        const float kindA = hashFloat(mix32(i.id + 21)), kindB = hashFloat(mix32(i.id + 22)), kindC = hashFloat(mix32(i.id + 23));
        const float body = std::sqrt(std::min(in * 2.2f, 1.f));
        c.islandTop = i.y + 2.f + body * (2.f + 9.f * kindA + 6.f * std::max(0.f, fbm2(x * (1 / 48.f), z * (1 / 48.f), 3, i.id + 1)));
        if (kindB < 0.3f) {   // a pinnacle off to one side: the island grew a tooth
            const float px = i.x + (kindC - 0.5f) * i.radius, pz = i.z + (hashFloat(mix32(i.id + 24)) - 0.5f) * i.radius;
            const float pd = std::sqrt((x - px) * (x - px) + (z - pz) * (z - pz)) / std::max(i.radius * 0.22f, 1.f);
            c.islandTop += (5.f + 10.f * kindA) * std::exp(-pd * pd);
        }
        if (kindB > 0.72f && length(i.stream) <= 0.f && c.islandWater < 0) {   // a crater pond with no stream to feed it
            const float dip = (2.5f + 3.f * kindA) * in * in;
            c.islandTop -= dip;
            c.islandWater = ifloor(c.islandTop + dip * 0.55f);
        }
        const float roots = 0.45f + 1.0f * ridged2(x * (1 / 25.f), z * (1 / 25.f), 2, i.id + 2);
        const float underExp = 0.55f + 1.05f * kindC;                    // blunt bowl here, sharp cone there
        const float underLen = i.radius * (0.38f + 0.55f * kindB) + 8.f;
        c.islandBottom = i.y - 2.f - underLen * std::pow(in, underExp) * roots;
        if (c.islandWater >= 0) c.islandTop = std::min(c.islandTop, float(c.islandWater) - 0.5f);
        else if (length(i.stream) > 0.f) c.islandTop = std::max(c.islandTop, float(ifloor(i.y) + 2) + 0.1f);   // banks above the stream
        return;
    }
}

// Sinkholes with a pool at the bottom, where water has eaten through limestone.
void Terrain::Area::cenotes(Column& c, float x, float z, const Macro& m) const {
    if (c.waterTop >= 0 || c.bank < 50.f || c.slope > 0.3f || m.humidity < 0.35f || m.temperature < -0.2f) return;
    const noise::Cell2 k = cellular2(x * (1 / 230.f), z * (1 / 230.f), t_.seed_ + 120, 0.7f);
    if (hashFloat(mix32(k.id + 5)) > 0.22f * smoothstep(0.0f, 0.15f, t_.karstRegion(x, z))) return;
    const float size = hashFloat(mix32(k.id + 6)), radius = 6.f + 34.f * size * size * size;   // mostly wells, now and then a sunken world
    const float d = k.d1 * 230.f * (1.f + 0.16f * perlin2(x * (1 / 9.f), z * (1 / 9.f), t_.seed_ + 121));
    if (d > radius + 2.f) return;
    const float cx = x + k.toPoint.x * 230.f, cz = z + k.toPoint.y * 230.f;
    const float rim = float(kSeaLevel) + macro(cx, cz).height, depth = 20.f + 0.9f * radius + 12.f * hashFloat(mix32(k.id + 7));
    if (d > radius) { c.roughness = 0; return; }
    const int level = ifloor(rim - depth);
    if (level < 60) return;
    c.height = std::min(c.height, float(level) - 1.f - 9.f * (1.f - d * d / (radius * radius)));
    c.waterTop = level;
    c.roughness = 0;
}
float Terrain::karstRegion(float x, float z) const { return fbm2(x * (1 / 1300.f), z * (1 / 1300.f), 2, seed_ + 50); }

bool Terrain::solidAt(const Column& c, int x, int y, int z) const {
    const float depth = c.height - float(y) - 0.0001f;
    if (c.roughness < 0.5f || depth > c.roughness) return depth >= 0.f;
    if (depth < -c.roughness) return false;
    const float fx = float(x), fy = float(y), fz = float(z);
    const float n = perlin3(fx * (1 / 19.f), fy * (1 / 11.f), fz * (1 / 19.f), seed_ + 130) + 0.45f * perlin3(fx * (1 / 8.f), fy * (1 / 6.f), fz * (1 / 8.f), seed_ + 131);
    return depth + n * 1.25f * c.roughness >= 0.f;
}

int Terrain::groundAt(const Column& c, int x, int z) const {
    if (c.roughness < 0.5f) return c.ground();
    int y = ifloor(c.height + c.roughness) + 1;
    while (y > 4 && !solidAt(c, x, y, z)) --y;
    return y;
}

Biome Terrain::Area::classify(const Column& c, float x, float z, const Macro& m) const {
    const uint32_t s = t_.seed_;
    const float h = c.height - float(kSeaLevel);
    // ragged borders
    const float t = c.temperature + 0.035f * perlin2(x * (1 / 11.f), z * (1 / 11.f), s + 100);
    const float wet = c.humidity + 0.03f * perlin2(x * (1 / 13.f), z * (1 / 13.f), s + 101);
    const float seaT = m.temperature;

    if (c.sea) {
        if (seaT < -0.55f) return Biome::FrozenOcean;
        if (seaT > 0.35f && h > -24.f && h < -2.f && fbm2(x * (1 / 210.f), z * (1 / 210.f), 3, s + 102) > -0.05f) return Biome::CoralReef;
        if (seaT < 0.35f && h > -34.f && h < -7.f && fbm2(x * (1 / 260.f), z * (1 / 260.f), 3, s + 103) > 0.08f) return Biome::KelpForest;
        return h < -48.f ? Biome::DeepOcean : Biome::Ocean;
    }
    if (c.volcanic > 0.45f) return c.volcanic > 0.72f || h > 60.f ? Biome::Volcano : Biome::AshWaste;
    if (h < 3.2f && c.bank > 4.f && c.waterTop < 0 && m.height < 3.f) {   // the shore
        if (seaT > 0.35f && wet > 0.62f && c.slope < 0.15f) return Biome::Mangrove;
        if (c.volcanic > 0.1f) return Biome::BlackBeach;
        if (c.slope > 0.42f || m.hardness > 0.72f) return Biome::StonyShore;
        if (wet > 0.7f && seaT > -0.4f && c.slope < 0.08f) return Biome::SaltMarsh;
        return Biome::Beach;
    }

    const float special = fbm2(x * (1 / 1100.f), z * (1 / 1100.f), 2, s + 110);
    if (t < -0.5f) {
        if (h > 105.f || (c.slope > 0.75f && h > 60.f)) return Biome::FrozenPeaks;
        if (seaT < -0.76f) return Biome::IceSheet;
        return wet > 0.42f ? Biome::SnowyTaiga : Biome::Tundra;
    }
    if (c.slope > 0.8f && h > 95.f) return Biome::RockyPeaks;
    if (h > 85.f && t < 0.0f && m.uplift > 0.3f) return Biome::AlpineMeadow;

    const float pillars = smoothstep(0.16f, 0.26f, fbm2(x * (1 / 1200.f), z * (1 / 1200.f), 2, s + 55));
    if (pillars > 0.5f && wet > 0.52f && seaT > -0.25f && seaT < 0.2f) return Biome::StonePillars;
    if (special > 0.40f && c.slope < 0.6f) return t > 0.2f || wet < 0.4f ? Biome::CrystalFields : Biome::GlowGrove;

    if (t < -0.18f) {   // cool
        if (wet > 0.80f && c.slope < 0.12f) return Biome::Swamp;
        if (wet > 0.40f) return Biome::Taiga;
        return wet > 0.22f ? Biome::Heath : Biome::Steppe;
    }
    if (t < 0.28f) {    // temperate: a patchwork of woods and meadows
        const float px = x + 150.f * perlin2(x * (1 / 260.f), z * (1 / 260.f), s + 111) + 46.f * fbm2(x * (1 / 62.f), z * (1 / 62.f), 3, s + 114);
        const float pz = z + 150.f * perlin2(x * (1 / 260.f), z * (1 / 260.f), s + 112) + 46.f * fbm2(x * (1 / 62.f), z * (1 / 62.f), 3, s + 115);
        const float pick = hashFloat(mix32(cellular2(px * (1 / 330.f), pz * (1 / 330.f), s + 113).id));
        if (wet > 0.74f && c.slope < 0.12f && pick < 0.6f) return Biome::Swamp;
        if (wet > 0.66f) return pick < 0.62f ? Biome::RedwoodForest : pick < 0.76f ? Biome::BirchForest : pick < 0.90f ? Biome::OakForest : Biome::CherryGrove;
        if (wet > 0.42f)
            return pick < 0.32f ? Biome::OakForest : pick < 0.54f ? Biome::MapleForest : pick < 0.72f ? Biome::BirchForest : pick < 0.80f ? Biome::CherryGrove
                 : pick < 0.88f ? Biome::FlowerFields : Biome::Grassland;
        if (wet > 0.24f)
            return pick < 0.42f ? Biome::Grassland : pick < 0.56f ? Biome::FlowerFields : pick < 0.68f ? Biome::LavenderHills : pick < 0.86f ? Biome::OakForest : Biome::BirchForest;
        return Biome::Steppe;
    }
    // hot
    const float karst = smoothstep(0.10f, 0.22f, t_.karstRegion(x, z));
    if (wet > 0.58f) {
        if (karst > 0.4f) return Biome::KarstJungle;
        return fbm2(x * (1 / 400.f), z * (1 / 400.f), 2, s + 112) > 0.18f ? Biome::BambooJungle : Biome::Jungle;
    }
    if (m.hardness > 0.70f && wet < 0.38f) return Biome::Badlands;
    if (wet > 0.38f) return Biome::Savanna;
    if (wet > 0.24f) return Biome::Shrubland;
    if (wet < 0.18f && fbm2(x * (1 / 800.f), z * (1 / 800.f), 2, s + 62) > 0.27f && m.uplift < 0.25f) return Biome::SaltFlat;
    return m.uplift < 0.36f && wet < 0.19f ? Biome::DuneSea : Biome::Desert;
}

IVec3 Terrain::findSpawn() const {
    // Spiral outwards over the atlas for mild, gently rolling land near a river, with mountains in reach.
    const Atlas& a = *atlas_;
    const uint32_t h = mix32(seed_);
    const int startX = int(h & 0x7FF), startZ = int((h >> 11) & 0x7FF);
    int bx = startX, bz = startZ;
    float bestScore = -1e9f;
    for (int k = 0; k < 6000; ++k) {
        const float r = 9.f * std::sqrt(float(k)), ang = float(k) * 2.39996f;
        const int cx = startX + int(r * std::cos(ang)), cz = startZ + int(r * std::sin(ang)), i = Atlas::index(cx, cz);
        const float height = a.height(i);
        if (height < 3 || height > 60 || a.hasLake(i)) continue;
        float mountain = 0, river = 0;
        for (int d = 0; d < 16; ++d) {
            const float w = float(d) * kTau / 16;
            mountain = std::max(mountain, a.height(Atlas::index(cx + int(34 * std::cos(w)), cz + int(34 * std::sin(w)))));
            river = std::max(river, a.discharge(Atlas::index(cx + int(6 * std::cos(w)), cz + int(6 * std::sin(w)))));
        }
        const float score = std::min(mountain, 190.f) * 0.012f + (river > 400 ? 0.7f : 0.f) - std::fabs(a.temperature(i) - 0.08f) * 2.6f -
                            std::fabs(a.humidity(i) - 0.52f) * 2.f - r * 0.0016f;
        if (score > bestScore) { bestScore = score; bx = cx; bz = cz; }
    }
    return dryPlaceNear(bx * Atlas::kCell, bz * Atlas::kCell);
}

IVec3 Terrain::dryPlaceNear(int x0, int z0) const {
    for (int k = 0; k < 400; ++k) {
        const float r = 6.f * std::sqrt(float(k)), ang = float(k) * 2.39996f;
        const int x = x0 + int(r * std::cos(ang)), z = z0 + int(r * std::sin(ang));
        const Column c = column(x, z);
        if (!c.wet() && c.height > float(kSeaLevel) + 2.f && c.slope < 0.35f && c.roughness < 2.f && c.bank > 3.f) return {x, c.ground() + 1, z};
    }
    const Column c = column(x0, z0);
    return {x0, std::max(c.ground(), c.waterTop) + 1, z0};
}

}  // namespace bc
