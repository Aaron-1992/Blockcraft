#include "worldgen/atlas.h"

#include <algorithm>
#include <array>
#include <cstring>

#include "core/codec.h"
#include "core/files.h"
#include "core/jobs.h"
#include "core/noise.h"

namespace bc {

using noise::fbm2Periodic;
using noise::perlin2Periodic;

namespace {
constexpr float kDiagonal = 1.41421356f;

// A square map that wraps around.
struct Field {
    int n = 0;
    std::vector<float> v;

    Field() = default;
    explicit Field(int size, float fill = 0) : n(size), v(size_t(size) * size_t(size), fill) {}
    float& operator[](size_t i) { return v[i]; }
    float operator[](size_t i) const { return v[i]; }
    float at(int x, int y) const { return v[size_t(y & (n - 1)) * size_t(n) + size_t(x & (n - 1))]; }
    float sample(float x, float y) const {   // bilinear, in cells of this field
        const int xi = ifloor(x), yi = ifloor(y);
        const float fx = x - float(xi), fy = y - float(yi);
        return lerp(lerp(at(xi, yi), at(xi + 1, yi), fx), lerp(at(xi, yi + 1), at(xi + 1, yi + 1), fx), fy);
    }
    Field resized(int size) const {
        Field r(size);
        const float s = float(n) / float(size);
        parallelFor(size, [&](int b, int e) {
            for (int y = b; y < e; ++y)
                for (int x = 0; x < size; ++x)
                    r.v[size_t(y) * size_t(size) + size_t(x)] = sample((float(x) + 0.5f) * s - 0.5f, (float(y) + 0.5f) * s - 0.5f);
        });
        return r;
    }
    template <class F> void fill(F f) {   // f(u, v, index) with u, v in [0, 1)
        parallelFor(n, [&](int b, int e) {
            for (int y = b; y < e; ++y)
                for (int x = 0; x < n; ++x) {
                    const size_t i = size_t(y) * size_t(n) + size_t(x);
                    v[i] = f((float(x) + 0.5f) / float(n), (float(y) + 0.5f) / float(n), i);
                }
        });
    }
    void blur(int radius) {   // three box passes are close to a gaussian
        for (int pass = 0; pass < 3; ++pass) {
            boxRows(radius);
            transpose();
            boxRows(radius);
            transpose();
        }
    }

private:
    void boxRows(int r) {
        parallelFor(n, [&](int b, int e) {
            std::vector<float> row(static_cast<size_t>(n));
            for (int y = b; y < e; ++y) {
                float* p = &v[size_t(y) * size_t(n)];
                float sum = 0;
                for (int k = -r; k <= r; ++k) sum += p[k & (n - 1)];
                for (int x = 0; x < n; ++x) {
                    row[size_t(x)] = sum / float(2 * r + 1);
                    sum += p[(x + r + 1) & (n - 1)] - p[(x - r) & (n - 1)];
                }
                std::copy(row.begin(), row.end(), p);
            }
        });
    }
    void transpose() {
        for (int y = 0; y < n; ++y)
            for (int x = y + 1; x < n; ++x) std::swap(v[size_t(y) * size_t(n) + size_t(x)], v[size_t(x) * size_t(n) + size_t(y)]);
    }
};

float quantile(const Field& f, float q) {
    std::vector<float> s;
    s.reserve(f.v.size() / 7 + 1);
    for (size_t i = 0; i < f.v.size(); i += 7) s.push_back(f.v[i]);
    const auto k = s.begin() + std::ptrdiff_t(q * float(s.size() - 1));
    std::nth_element(s.begin(), k, s.end());
    return *k;
}

struct Plate {
    float x, y;        // seed point, in [0, 1)
    float weight;      // makes some plates larger than others
    float bias;        // continental or oceanic crust
    Vec2 velocity;
};

float wrapDelta(float d) { return d - std::floor(d + 0.5f); }

// Orders all cells from the sea upwards so that every cell comes after the one it drains into, routing water out of
// hollows over their lowest rim (Barnes' priority flood, on buckets instead of a heap: linear time).
class Drainage {
public:
    explicit Drainage(int size) : n(size), next(cells()), filled(cells()), state(cells()), receiver(cells()) { order.reserve(cells()); }

    int n;
    std::vector<int> next;
    std::vector<float> filled;       // height after filling every hollow to its rim
    std::vector<uint8_t> state;
    std::vector<uint8_t> receiver;   // direction of flow
    std::vector<int> order;          // land cells, receivers first

    size_t cells() const { return size_t(n) * size_t(n); }
    int neighbour(int i, int d) const {
        return ((i / n + Atlas::kDz[d]) & (n - 1)) * n + (((i & (n - 1)) + Atlas::kDx[d]) & (n - 1));
    }

    void run(const std::vector<float>& h) {
        constexpr float kSteps = 48.f, kFloor = 2.f;
        std::vector<int> head(size_t(700 * kSteps), -1);
        auto bucket = [&](float v) { return std::clamp(int((v + kFloor) * kSteps), 0, int(head.size()) - 1); };
        auto push = [&](int i, float v) { const int b = bucket(v); next[size_t(i)] = head[size_t(b)]; head[size_t(b)] = i; };
        std::fill(state.begin(), state.end(), uint8_t(0));
        order.clear();
        for (int i = 0; i < int(cells()); ++i) {
            if (h[size_t(i)] >= 0) continue;
            state[size_t(i)] = 2;
            filled[size_t(i)] = 0;
            receiver[size_t(i)] = Atlas::kNoFlow;
        }
        for (int i = 0; i < int(cells()); ++i) {   // the shore starts the flood
            if (state[size_t(i)] != 0) continue;
            for (int d = 0; d < 8; ++d)
                if (h[size_t(neighbour(i, d))] < 0) {
                    state[size_t(i)] = 1;
                    receiver[size_t(i)] = uint8_t(d);
                    filled[size_t(i)] = h[size_t(i)];
                    push(i, h[size_t(i)]);
                    break;
                }
        }
        for (int b = 0; b < int(head.size()); ++b) {
            while (head[size_t(b)] >= 0) {
                const int i = head[size_t(b)];
                head[size_t(b)] = next[size_t(i)];
                state[size_t(i)] = 2;
                order.push_back(i);
                const float hi = filled[size_t(i)];
                float best = 0;
                for (int d = 0; d < 8; ++d) {
                    const int j = neighbour(i, d);
                    if (state[size_t(j)] == 2) {   // already drained, hence downstream: prefer the steepest
                        const float s = (hi - filled[size_t(j)]) / ((d & 1) ? kDiagonal : 1.f);
                        if (s > best) { best = s; receiver[size_t(i)] = uint8_t(d); }
                    } else if (state[size_t(j)] == 0) {
                        state[size_t(j)] = 1;
                        receiver[size_t(j)] = uint8_t(d ^ 4);
                        filled[size_t(j)] = std::max(h[size_t(j)], hi);
                        push(j, filled[size_t(j)]);
                    }
                }
            }
        }
    }

    // Sums `amount` down the rivers.
    void accumulate(std::vector<float>& amount) const {
        for (size_t k = order.size(); k-- > 0;) {
            const int i = order[k];
            if (receiver[size_t(i)] != Atlas::kNoFlow) amount[size_t(neighbour(i, receiver[size_t(i)]))] += amount[size_t(i)];
        }
    }
};

}  // namespace

class PlanetSimulation {
public:
    PlanetSimulation(uint32_t seed, Atlas::Progress* p) : seed_(seed), rng_(seed), progress_(p) {}

    std::shared_ptr<const Atlas> run() {
        report("Drifting tectonic plates", 0.01f);
        makePlates();
        shapeCrust();
        report("Raising mountains and cutting valleys", 0.06f);
        erode(512, 70, 9.f, 0.06f, 0.22f);
        erode(1024, 22, 6.f, 0.22f, 0.45f);
        placeVolcanoes();
        erode(2048, 9, 4.f, 0.45f, 0.78f);
        if (cancelled()) return nullptr;
        report("Filling lakes", 0.80f);
        carveLakes();
        report("Letting it rain", 0.86f);
        makeClimate();
        if (cancelled()) return nullptr;
        report("Gathering rivers", 0.92f);
        return finish();
    }

private:
    bool cancelled() const { return progress_ && progress_->cancel; }
    void report(const char* stage, float f) const {
        if (progress_) { progress_->stage = stage; progress_->fraction = f; }
    }

    void makePlates() {
        const int count = rng_.range(17, 23);
        for (int i = 0; i < count; ++i) {
            Plate best{};
            float bestDistance = -1;
            for (int k = 0; k < 24; ++k) {   // best candidate sampling spreads the plates out
                Plate p{};
                p.x = rng_.unit();
                p.y = rng_.unit();
                float d = 9;
                for (const Plate& q : plates_) d = std::min(d, length(Vec2{wrapDelta(p.x - q.x), wrapDelta(p.y - q.y)}));
                if (d > bestDistance) { bestDistance = d; best = p; }
            }
            const float a = rng_.range(0.f, kTau), speed = rng_.range(0.35f, 1.f);
            best.velocity = {std::cos(a) * speed, std::sin(a) * speed};
            best.weight = rng_.range(-0.006f, 0.006f);
            best.bias = rng_.chance(0.55f) ? rng_.range(0.10f, 0.42f) : rng_.range(-0.42f, -0.12f);
            plates_.push_back(best);
        }
    }

    // Continents, sea floor, and how fast every spot is pushed up.
    void shapeCrust() {
        constexpr int n = 512;
        Field crust(n), boundary(n), convergence(n), otherBias(n);
        parallelFor(n, [&](int b, int e) {
            for (int y = b; y < e; ++y)
                for (int x = 0; x < n; ++x) {
                    const size_t i = size_t(y) * n + size_t(x);
                    float u = (float(x) + 0.5f) / n, v = (float(y) + 0.5f) / n;
                    const float wu = u + 0.050f * fbm2Periodic(u * 5, v * 5, 5, 5, 5, seed_ + 11);
                    const float wv = v + 0.050f * fbm2Periodic(u * 5, v * 5, 5, 5, 5, seed_ + 12);
                    std::array<float, 32> d;
                    size_t a = 0;
                    for (size_t k = 0; k < plates_.size(); ++k) {
                        const float dx = wrapDelta(wu - plates_[k].x), dy = wrapDelta(wv - plates_[k].y);
                        d[k] = dx * dx + dy * dy - plates_[k].weight;
                        if (d[k] < d[a]) a = k;
                    }
                    // Every other plate counts by how near its border is, so nothing jumps where a third one comes closer.
                    const Plate& pa = plates_[a];
                    float nearest = 1e9f, weights = 0, bias = pa.bias, all = 1.f, conv = 0, other = 0;
                    for (size_t k = 0; k < plates_.size(); ++k) {
                        if (k == a) continue;
                        const Plate& pk = plates_[k];
                        const Vec2 between{wrapDelta(pk.x - pa.x), wrapDelta(pk.y - pa.y)};
                        const float gap = length(between), border = (d[k] - d[a]) / (2 * gap) * float(Atlas::kSize);   // in atlas cells
                        nearest = std::min(nearest, border);
                        const float near = std::exp(-border * (1.f / 45.f)), sharp = std::exp(-border * (1.f / 14.f));
                        bias += near * pk.bias;
                        all += near;
                        conv += sharp * dot(pa.velocity - pk.velocity, between / gap);
                        other += sharp * pk.bias;
                        weights += sharp;
                    }
                    boundary[i] = nearest;
                    convergence[i] = conv / std::max(weights, 1e-12f);
                    otherBias[i] = other / std::max(weights, 1e-12f);
                    crust[i] = bias / all + 0.95f * fbm2Periodic(u * 4 + 0.3f, v * 4, 4, 4, 6, seed_ + 21, 0.52f);
                }
        });
        const float shore = quantile(crust, 0.54f);   // the sea always covers a little over half of the planet

        uplift_ = Field(n);
        hardness_ = Field(n);
        land_ = Field(n);
        trench_ = Field(n);
        rift_ = Field(n);
        const Field& c = crust;
        uplift_.fill([&](float u, float v, size_t i) {
            const float land = c[i] - shore;
            const float d = boundary[i], conv = convergence[i];
            const bool thisLand = land > 0;
            // strength varies along a range so that it breaks up into massifs and passes
            const float along = 0.72f + 0.75f * fbm2Periodic(u * 14, v * 14, 14, 14, 3, seed_ + 31);
            float up = 0;
            if (conv > 0.05f) {
                const float push = std::min(conv * 1.15f, 1.35f) * along;
                if (thisLand && otherBias[i] > 0) up += push * 1.95f * std::exp(-(d * d) / (62.f * 62.f));               // two continents: a wide, very high range
                else if (thisLand) up += push * 1.80f * std::exp(-((d - 30) * (d - 30)) / (36.f * 36.f));                // subduction: coastal cordillera
                else up += push * 0.9f * std::exp(-(d * d) / (15.f * 15.f)) * std::max(0.f, 2.6f * fbm2Periodic(u * 40, v * 40, 40, 40, 2, seed_ + 33));   // island arc
            } else if (conv < -0.25f && thisLand) {
                rift_[i] = std::min(1.f, -conv) * std::exp(-(d * d) / (8.f * 8.f));   // a sunken valley between raised shoulders
                up += 0.8f * std::exp(-((d - 21) * (d - 21)) / (9.f * 9.f));
            }
            // old worn-down ranges far from any border, and rolling uplands
            const float oldMask = smoothstep(0.08f, 0.42f, fbm2Periodic(u * 6, v * 6, 6, 6, 3, seed_ + 41));
            const float oldRidge = 1.f - std::min(1.f, 3.4f * std::fabs(fbm2Periodic(u * 9, v * 9, 9, 9, 4, seed_ + 42)));
            up += oldMask * oldRidge * oldRidge * 1.15f;
            up += 0.55f * smoothstep(-0.02f, 0.5f, fbm2Periodic(u * 17, v * 17, 17, 17, 3, seed_ + 43));
            return (up + 0.045f) * (1.f - 0.95f * rift_[i]);
        });
        hardness_.fill([&](float u, float v, size_t) {
            const float soft = fbm2Periodic(u * 13, v * 13, 13, 13, 4, seed_ + 51);
            const float cap = smoothstep(0.20f, 0.34f, fbm2Periodic(u * 8, v * 8, 8, 8, 3, seed_ + 52));   // caprock: plateaus with canyons
            return clamp01(0.42f + 0.45f * soft) * (1 - cap) + cap;
        });
        land_.fill([&](float, float, size_t i) { return c[i] - shore; });
        trench_.fill([&](float, float, size_t i) {   // where one plate dives under the other
            return convergence[i] > 0.2f ? std::exp(-(boundary[i] * boundary[i]) / 100.f) : 0.f;
        });
        height_ = groundLevel(n);
    }

    // The land before any mountains: gentle interiors, shelf, continental slope, abyssal plain, trenches. Coastlines
    // gain finer bays and headlands with every doubling of the resolution.
    Field groundLevel(int n) const {
        const Field land = land_.resized(n), trench = trench_.resized(n), up = uplift_.resized(n);
        Field out(n);
        out.fill([&](float u, float v, size_t i) {
            const float ragged = 0.035f + 0.05f * smoothstep(0.4f, 1.1f, up[i]);   // mountains drown into fjords and skerries
            const float l = land[i] + ragged * fbm2Periodic(u * 32, v * 32, 32, 32, n >= 2048 ? 6 : n >= 1024 ? 5 : 4, seed_ + 22, 0.62f);
            if (l >= 0) return 1.5f + 14.f * l;
            const float depth = 2.f + 70.f * -l + 62.f * smoothstep(0.10f, 0.26f, -l) + 26.f * trench[i] * smoothstep(0.05f, 0.2f, -l);
            return -std::min(depth, 128.f);
        });
        return out;
    }

    static void raiseAboveSea(Field& f, int x, int y) { float& b = f[size_t(y) * size_t(f.n) + size_t(x)]; b = std::max(b, 1.f); }

    // Stream power erosion: dh/dt = uplift - K * area^m * slope, solved implicitly from the sea upwards, which is
    // stable for any time step (Braun & Willett 2013).
    void erode(int n, int steps, float dt, float from, float to) {
        height_ = height_.resized(n);
        const Field up = uplift_.resized(n), hard = hardness_.resized(n);
        Field base = groundLevel(n);
        const float dx = float(Atlas::kSize / n) * Atlas::kCell, cellArea = float((Atlas::kSize / n) * (Atlas::kSize / n));
        for (const int i : emerged_) {   // volcanic islands stay land although the crust below them is sea floor
            const int s = n / 1024, x = (i & 1023) * s, y = (i >> 10) * s;
            for (int k = 0; k < s * s; ++k) raiseAboveSea(base, x + k % s, y + k / s);
        }
        Field rough(n);
        rough.fill([&](float u, float v, size_t) { const int p = n / 6; return fbm2Periodic(u * float(p), v * float(p), p, p, 3, seed_ + uint32_t(n)); });
        for (size_t i = 0; i < height_.v.size(); ++i) {
            if (base[i] < 0) height_[i] = std::min(base[i] + rough[i] * 2.5f, -0.6f);
            else height_[i] = std::max(height_[i] + rough[i] * (n == 512 ? 6.f : 2.2f), 0.4f);
        }
        std::vector<float> k(height_.v.size()), area(height_.v.size()), limit(height_.v.size());
        parallelFor(n, [&](int b, int e) {
            for (int i = b * n; i < e * n; ++i) {
                const size_t s = size_t(i);
                const float resist = hard[s] * hard[s] * (1.f - 0.75f * smoothstep(0.45f, 1.1f, up[s]));   // young ranges are shattered
                k[s] = 1.9f * std::pow(0.045f, resist);
                limit[s] = (0.85f + 0.75f * hard[s]) * dx;   // steepest slope the rock can hold
            }
        });
        Drainage drain(n);
        for (int step = 0; step < steps; ++step) {
            if (progress_) progress_->fraction = lerp(from, to, float(step) / float(steps));
            if (cancelled()) break;
            drain.run(height_.v);
            std::fill(area.begin(), area.end(), cellArea);
            drain.accumulate(area);
            for (const int i : drain.order) {
                const size_t s = size_t(i);
                const uint8_t d = drain.receiver[s];
                const float below = std::max(height_[size_t(drain.neighbour(i, d))], 0.f);
                const float len = (d & 1) ? kDiagonal : 1.f;
                const float f = k[s] * dt * std::pow(area[s], 0.45f) / (dx * len);
                float h = (height_[s] + dt * up[s] + f * below) / (1.f + f);
                height_[s] = std::max(std::min(h, below + limit[s] * len), 0.3f);
            }
        }
    }

    // Arcs behind subduction zones, plus hot spots anywhere, many of them building islands.
    void placeVolcanoes() {
        const int n = height_.n;
        for (int tries = 0; tries < 9000 && volcanoes_.size() < 64; ++tries) {
            const int x = rng_.range(0, n - 1), y = rng_.range(0, n - 1);
            const float up = uplift_.sample(float(x) * float(uplift_.n) / float(n), float(y) * float(uplift_.n) / float(n));
            const float h = height_.at(x, y);
            const bool arc = up > 0.7f && h > 20 && h < 170;
            const bool hotspot = rng_.chance(0.012f) && h < 60;
            if (!arc && !hotspot) continue;
            const float scale = float(Atlas::kSpan) / float(n);
            Volcano v{};
            v.x = (float(x) + 0.5f) * scale;
            v.z = (float(y) + 0.5f) * scale;
            bool tooClose = false;
            for (const Volcano& o : volcanoes_) {
                const float ox = wrapDelta((o.x - v.x) / Atlas::kSpan) * Atlas::kSpan, oz = wrapDelta((o.z - v.z) / Atlas::kSpan) * Atlas::kSpan;
                tooClose |= ox * ox + oz * oz < 1500.f * 1500.f;
            }
            if (tooClose) continue;
            v.radius = rng_.range(240.f, 520.f);
            v.height = v.radius * rng_.range(0.34f, 0.46f) + (h < 0 ? -h * 0.9f : 0.f);
            v.height = std::min(v.height, 290.f - std::max(h, 0.f));
            v.crater = v.radius * rng_.range(0.10f, 0.17f);
            v.active = rng_.chance(0.55f);
            volcanoes_.push_back(v);
        }
        for (const Volcano& v : volcanoes_) {
            const float scale = float(n) / float(Atlas::kSpan);
            const int r = int(v.radius * scale) + 1, cx = int(v.x * scale), cy = int(v.z * scale);
            for (int y = -r; y <= r; ++y)
                for (int x = -r; x <= r; ++x) {
                    const size_t i = size_t((cy + y) & (n - 1)) * size_t(n) + size_t((cx + x) & (n - 1));
                    const float px = (float(cx + x) + 0.5f) / scale - v.x, pz = (float(cy + y) + 0.5f) / scale - v.z;
                    const float t = std::sqrt(px * px + pz * pz) / v.radius;
                    if (t >= 1) continue;
                    height_[i] += v.height * std::pow(1.f - t, 1.75f);   // concave flanks, steep towards the top
                    if (height_[i] > 0) emerged_.push_back(int(i));
                }
        }
    }

    // Ice and faults dig hollows into valley floors; the flood then fills them to the brim, so every lake is level and
    // has an outlet.
    void carveLakes() {
        const int n = height_.n;
        drain_ = std::make_unique<Drainage>(n);
        drain_->run(height_.v);
        std::vector<float> area(height_.v.size(), 1.f);
        drain_->accumulate(area);
        Field glacial(n), kettle(n);
        glacial.fill([&](float u, float v, size_t) { return fbm2Periodic(u * 90, v * 90, 90, 90, 3, seed_ + 61); });
        kettle.fill([&](float u, float v, size_t) { return fbm2Periodic(u * 60, v * 60, 60, 60, 5, seed_ + 62, 0.6f); });
        const Field up = uplift_.resized(n), rift = rift_.resized(n);
        for (float& h : height_.v)   // the world is 512 blocks tall: ease the very highest peaks in below the top
            if (h > 220.f) h = 220.f + 112.f * (1.f - std::exp(-(h - 220.f) / 112.f));
        Field dig(n);
        for (const int i : drain_->order) {
            const size_t s = size_t(i);
            const float slope = height_[s] - std::max(height_[size_t(drain_->neighbour(i, drain_->receiver[s]))], 0.f);
            if (slope > 5.f || height_[s] < 2.f) continue;
            const float valley = smoothstep(25.f, 160.f, area[s]) * smoothstep(0.35f, 0.8f, up[s]) * smoothstep(0.06f, 0.30f, glacial[s]);
            const float plain = smoothstep(0.30f, 0.44f, kettle[s]) * (1.f - smoothstep(0.3f, 0.6f, up[s]));
            const float graben = smoothstep(0.45f, 0.8f, rift[s]) * smoothstep(-0.25f, 0.05f, glacial[s]);
            dig[s] = std::max({valley * 26.f, plain * 15.f, graben * 45.f});
        }
        dig.blur(1);
        for (size_t i = 0; i < dig.v.size(); ++i)
            if (dig[i] > 0.05f && height_[i] >= 0) height_[i] = std::max(height_[i] - dig[i], 0.5f);
        drain_->run(height_.v);
    }

    void makeClimate() {
        constexpr int n = 256;
        const Field h = height_.resized(n);
        temperature_ = Field(n);
        temperature_.fill([&](float u, float v, size_t) {
            const float latitude = std::cos(kTau * v);   // one hot belt and one polar belt around the planet
            return latitude + 0.80f * fbm2Periodic(u * 5, v * 5, 5, 5, 3, seed_ + 71);
        });
        std::vector<float> landTemp;
        for (size_t i = 0; i < h.v.size(); ++i) if (h[i] >= 0) landTemp.push_back(temperature_[i]);
        std::sort(landTemp.begin(), landTemp.end());
        for (float& t : temperature_.v) {   // by rank over land: about a sixth is polar, a third hot, whatever the seed
            const float r = float(std::lower_bound(landTemp.begin(), landTemp.end(), t) - landTemp.begin()) / float(landTemp.size());
            t = 2.f * std::pow(r, 0.72f) - 1.f;
        }
        // Moisture rides on the wind: it is taken up over warm sea, dropped over land and, above all, where the air has to climb.
        Field wind(n), cross(n), moisture(n, 0.6f), rain(n);
        wind.fill([&](float u, float v, size_t) { return 1.3f * std::cos(2 * kTau * v + 0.6f) + 1.1f * fbm2Periodic(u * 3, v * 3, 3, 3, 2, seed_ + 72); });
        cross.fill([&](float u, float v, size_t) { return 1.2f * fbm2Periodic(u * 3, v * 3, 3, 3, 2, seed_ + 73); });
        for (int step = 0; step < 260; ++step) {
            Field next(n);
            next.fill([&](float, float, size_t i) {
                const int x = int(i) % n, y = int(i) / n;
                const float wx = wind[i], wz = cross[i];
                float m = moisture.sample(float(x) - wx, float(y) - wz);
                if (h[i] < 0) return m + (1.f - m) * (0.10f + 0.10f * (temperature_[i] * 0.5f + 0.5f));
                const float climb = std::max(0.f, h[i] - std::max(h.sample(float(x) - wx, float(y) - wz), 0.f));
                const float fall = m * std::min(0.9f, 0.022f + climb * 0.0055f);
                if (step >= 200) rain[i] += fall;
                return m - fall + 0.004f;   // plants give some of it back
            });
            moisture = std::move(next);
        }
        rain.blur(1);
        std::vector<float> landRain;
        for (size_t i = 0; i < rain.v.size(); ++i) if (h[i] >= 0) landRain.push_back(rain[i]);
        std::sort(landRain.begin(), landRain.end());
        humidity_ = Field(n);
        humidity_.fill([&](float u, float v, size_t i) {   // rank instead of amount: every planet gets deserts and rain forests
            const float wobble = 0.16f * fbm2Periodic(u * 21, v * 21, 21, 21, 3, seed_ + 74);
            if (h[i] < 0) return clamp01(0.62f + wobble);
            const auto it = std::lower_bound(landRain.begin(), landRain.end(), rain[i]);
            return clamp01(float(it - landRain.begin()) / float(landRain.size()) + wobble);
        });
    }

    std::shared_ptr<const Atlas> finish() {
        const int n = Atlas::kSize;
        auto atlas = std::make_shared<Atlas>();
        const size_t cells = size_t(n) * size_t(n);
        atlas->seed_ = seed_;
        atlas->volcanoes_ = volcanoes_;
        const Field up = uplift_.resized(n), hard = hardness_.resized(n), hum = humidity_.resized(n), temp = temperature_.resized(n);
        std::vector<float> water(cells);
        for (size_t i = 0; i < cells; ++i) water[i] = 0.25f + 1.5f * hum[i] * hum[i];
        drain_->accumulate(water);
        atlas->height_.resize(cells);
        atlas->lake_.assign(cells, Atlas::kNoLake);
        for (auto* v : {&atlas->flow_, &atlas->discharge_, &atlas->humidity_, &atlas->uplift_, &atlas->hardness_}) v->resize(cells);
        atlas->temperature_.resize(cells);
        for (size_t i = 0; i < cells; ++i) {
            const float h = height_[i], filled = drain_->filled[i];
            if (h >= 0 && filled - h > 1.2f) atlas->lake_[i] = int16_t(std::lround(filled * 32.f));
            // rivers run at the filled level, lakes keep their bed
            atlas->height_[i] = int16_t(std::lround(std::clamp(h >= 0 && filled - h <= 1.2f ? filled : h, -1000.f, 1000.f) * 32.f));
            atlas->flow_[i] = drain_->receiver[i];
            atlas->discharge_[i] = uint8_t(std::clamp(std::log2(1.f + water[i]) * 8.f, 0.f, 255.f));
            atlas->temperature_[i] = int8_t(std::lround(temp[i] * 127.f));
            atlas->humidity_[i] = uint8_t(std::lround(hum[i] * 255.f));
            atlas->uplift_[i] = uint8_t(std::lround(clamp01(up[i] / 2.f) * 255.f));
            atlas->hardness_[i] = uint8_t(std::lround(clamp01(hard[i]) * 255.f));
        }
        report("Done", 1.f);
        return atlas;
    }

    uint32_t seed_;
    Rng rng_;
    Atlas::Progress* progress_;
    std::vector<Plate> plates_;
    std::vector<Volcano> volcanoes_;
    Field height_, land_, trench_, rift_, uplift_, hardness_, temperature_, humidity_;
    std::vector<int> emerged_;   // cells of the 1024 map that volcanoes lifted out of the sea
    std::unique_ptr<Drainage> drain_;
};

std::shared_ptr<const Atlas> Atlas::simulate(uint32_t seed, Progress* progress) { return PlanetSimulation(seed, progress).run(); }

// ---- file ----------------------------------------------------------------------------------------------------------
namespace {
constexpr uint32_t kMagic = 0x31415442;   // "BTA1"

template <class T> void putLayer(ByteWriter& w, const std::vector<T>& v) {
    // neighbouring cells are alike: store differences, low and high bytes apart, which compresses far better
    std::vector<uint8_t> planes(v.size() * sizeof(T));
    T last{};
    for (size_t i = 0; i < v.size(); ++i) {
        const T d = T(v[i] - last);
        last = v[i];
        for (size_t b = 0; b < sizeof(T); ++b) planes[b * v.size() + i] = uint8_t(std::make_unsigned_t<T>(d) >> (8 * b));
    }
    const Bytes packed = compress(planes.data(), planes.size());
    w.put(uint32_t(packed.size()));
    w.putBytes(packed.data(), packed.size());
}
template <class T> bool getLayer(ByteReader& r, std::vector<T>& v, size_t cells) {
    const auto size = r.get<uint32_t>();
    const uint8_t* p = r.getBytes(size);
    std::vector<uint8_t> planes(cells * sizeof(T));
    if (!p || !decompress(p, size, planes.data(), planes.size())) return false;
    v.resize(cells);
    T last{};
    for (size_t i = 0; i < cells; ++i) {
        std::make_unsigned_t<T> d = 0;
        for (size_t b = 0; b < sizeof(T); ++b) d = std::make_unsigned_t<T>(d | std::make_unsigned_t<T>(planes[b * cells + i]) << (8 * b));
        v[i] = last = T(last + T(d));
    }
    return true;
}
}  // namespace

bool Atlas::save(const std::filesystem::path& file) const {
    ByteWriter w;
    w.put(kMagic);
    w.put(seed_);
    w.put(uint32_t(volcanoes_.size()));
    for (const Volcano& v : volcanoes_) w.put(v);
    putLayer(w, height_); putLayer(w, lake_); putLayer(w, flow_); putLayer(w, discharge_);
    putLayer(w, temperature_); putLayer(w, humidity_); putLayer(w, uplift_); putLayer(w, hardness_);
    return writeFile(file, w.bytes);
}

std::shared_ptr<const Atlas> Atlas::load(const std::filesystem::path& file, uint32_t seed) {
    const auto data = readFile(file);
    if (!data) return nullptr;
    ByteReader r(*data);
    if (r.get<uint32_t>() != kMagic || r.get<uint32_t>() != seed) return nullptr;
    auto a = std::make_shared<Atlas>();
    a->seed_ = seed;
    const auto count = r.get<uint32_t>();
    for (uint32_t i = 0; i < count && r.ok(); ++i) a->volcanoes_.push_back(r.get<Volcano>());
    constexpr size_t cells = size_t(kSize) * size_t(kSize);
    const bool ok = getLayer(r, a->height_, cells) && getLayer(r, a->lake_, cells) && getLayer(r, a->flow_, cells) &&
                    getLayer(r, a->discharge_, cells) && getLayer(r, a->temperature_, cells) && getLayer(r, a->humidity_, cells) &&
                    getLayer(r, a->uplift_, cells) && getLayer(r, a->hardness_, cells);
    return ok && r.ok() ? a : nullptr;
}

}  // namespace bc
