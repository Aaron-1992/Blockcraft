// The atlas is the planet at one cell per 16 blocks, made once per world by simulating how land forms:
//   plates drift and collide -> ranges rise -> rivers cut them down -> wind carries rain -> climate.
// Everything finer than a cell is added later, block by block, by Terrain. The map wraps around in both directions, so
// there is no edge: after 32 768 blocks the same continents come round again, with different details on them.
#pragma once
#include <atomic>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <vector>

#include "core/math.h"

namespace bc {

struct Volcano {
    float x, z;          // blocks, inside [0, Atlas::kSpan)
    float radius;        // foot of the cone, blocks
    float height;        // above its surroundings
    float crater;        // crater radius
    bool active;         // lava lake instead of a crater lake
};

class Atlas {
public:
    static constexpr int kSize = 2048;             // cells per side
    static constexpr int kCell = 16;               // blocks per cell
    static constexpr int kSpan = kSize * kCell;    // blocks until the map repeats
    static constexpr uint8_t kNoFlow = 8;
    static constexpr int16_t kNoLake = INT16_MIN;

    struct Progress {
        std::atomic<float> fraction{0};
        std::atomic<const char*> stage{"Waiting"};
        std::atomic<bool> cancel{false};   // set to give up; simulate() then returns nullptr soon
    };

    static std::shared_ptr<const Atlas> simulate(uint32_t seed, Progress* progress = nullptr);
    static std::shared_ptr<const Atlas> load(const std::filesystem::path& file, uint32_t seed);
    bool save(const std::filesystem::path& file) const;

    static int index(int cx, int cz) { return (cz & (kSize - 1)) * kSize + (cx & (kSize - 1)); }

    // Heights are blocks relative to sea level.
    float height(int i) const { return float(height_[size_t(i)]) * (1.f / 32.f); }
    bool hasLake(int i) const { return lake_[size_t(i)] != kNoLake; }
    float lakeLevel(int i) const { return float(lake_[size_t(i)]) * (1.f / 32.f); }
    uint8_t flowDir(int i) const { return flow_[size_t(i)]; }              // 0..7 into kDx/kDz, or kNoFlow
    float discharge(int i) const { return std::exp2(float(discharge_[size_t(i)]) * (1.f / 8.f)) - 1.f; }   // in cells of average rain
    float temperature(int i) const { return float(temperature_[size_t(i)]) * (1.f / 127.f); }   // -1 polar .. 1 equatorial, at sea level
    float humidity(int i) const { return float(humidity_[size_t(i)]) * (1.f / 255.f); }         // 0 desert .. 1 rain forest
    float uplift(int i) const { return float(uplift_[size_t(i)]) * (1.f / 255.f); }             // 0 stable plain .. 1 young mountains
    float hardness(int i) const { return float(hardness_[size_t(i)]) * (1.f / 255.f); }         // 0 soft mudstone .. 1 caprock
    const std::vector<Volcano>& volcanoes() const { return volcanoes_; }
    uint32_t seed() const { return seed_; }

    static constexpr int kDx[8] = {1, 1, 0, -1, -1, -1, 0, 1};
    static constexpr int kDz[8] = {0, 1, 1, 1, 0, -1, -1, -1};

private:
    friend class PlanetSimulation;
    uint32_t seed_ = 0;
    std::vector<int16_t> height_, lake_;
    std::vector<uint8_t> flow_, discharge_, humidity_, uplift_, hardness_;
    std::vector<int8_t> temperature_;
    std::vector<Volcano> volcanoes_;
};

}  // namespace bc
