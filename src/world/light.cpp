#include "world/light.h"

#include <algorithm>
#include <cstring>

namespace bc {
namespace {

constexpr int kMargin = 16;                // light travels 15 blocks at most
constexpr int kSide = kChunk + 2 * kMargin;
constexpr int kLayer = kSide * kSide;

struct Scratch {
    std::vector<uint8_t> absorb;           // light lost on entering a block, 15 = opaque
    std::vector<uint16_t> light;
    std::vector<uint16_t> raw = std::vector<uint16_t>(PaletteStore::kVolume);
    std::array<std::vector<int>, 16> sky;  // cells waiting to spread, by level
    std::vector<int> lamps, next;
};

}  // namespace

ChunkLight lightChunk(const std::array<const ChunkBlocks*, 9>& around) {
    static thread_local Scratch s;
    static const StorePtr day = std::make_shared<PaletteStore>(uint16_t(0xF000)), night = std::make_shared<PaletteStore>(uint16_t(0));

    int top = 0;   // sections in use; everything above is open sky
    for (const ChunkBlocks* c : around)
        for (int i = kSections - 1; i >= top; --i)
            if (!((*c)[size_t(i)]->uniform() && (*c)[size_t(i)]->get(0) == 0)) { top = i + 1; break; }
    const int height = top * kChunk;
    s.absorb.assign(size_t(height) * kLayer, 0);
    s.light.assign(size_t(height) * kLayer, 0);
    s.lamps.clear();

    // --- Read what stops light and what gives it --------------------------------------------------------------------
    for (int n = 0; n < 9; ++n) {
        const int ox = (n % 3 - 1) * kChunk + kMargin, oz = (n / 3 - 1) * kChunk + kMargin;
        const int x0 = std::max(0, -ox), x1 = std::min(kChunk, kSide - ox), z0 = std::max(0, -oz), z1 = std::min(kChunk, kSide - oz);
        for (int sec = 0; sec < top; ++sec) {
            const PaletteStore& p = *(*around[size_t(n)])[size_t(sec)];
            if (p.uniform()) {
                const uint8_t a = info(p.get(0)).absorption;
                if (a) for (int y = 0; y < kChunk; ++y) for (int z = z0; z < z1; ++z) std::memset(&s.absorb[size_t((sec * kChunk + y) * kLayer + (z + oz) * kSide + x0 + ox)], a, size_t(x1 - x0));
                if (!info(p.get(0)).emission) continue;
            }
            const bool lamps = p.palette().empty() || std::any_of(p.palette().begin(), p.palette().end(), [](uint16_t b) { return info(b).emission != 0; });
            p.extract(s.raw.data());
            for (int y = 0; y < kChunk; ++y)
                for (int z = z0; z < z1; ++z) {
                    const uint16_t* row = &s.raw[size_t(PaletteStore::index(0, y, z))];
                    const int at = (sec * kChunk + y) * kLayer + (z + oz) * kSide + ox;
                    uint8_t* out = &s.absorb[size_t(at + x0)] - x0;
                    for (int x = x0; x < x1; ++x) out[x] = kStates[row[x]].absorption;
                    if (lamps)
                        for (int x = x0; x < x1; ++x)
                            if (const uint16_t e = kStates[row[x]].emission) { s.light[size_t(at + x)] = e; s.lamps.push_back(at + x); }
                }
        }
    }

    // --- Daylight falls straight down ... ---------------------------------------------------------------------------
    std::array<int, kLayer> floor;   // lowest y reached with full strength
    for (int i = 0; i < kLayer; ++i) {
        int y = height - 1, level = 15;
        while (y >= 0 && s.absorb[size_t(y * kLayer + i)] == 0) { s.light[size_t(y * kLayer + i)] |= 0xF000; --y; }
        floor[size_t(i)] = y + 1;
        for (; y >= 0; --y) {   // ... and fades in leaves and water
            level -= s.absorb[size_t(y * kLayer + i)];
            if (level <= 0) break;
            s.light[size_t(y * kLayer + i)] |= uint16_t(level << 12);
            s.sky[size_t(level)].push_back(y * kLayer + i);
        }
    }
    // Cells in full light next to a column that is not: only these can spread sideways.
    for (int z = 0; z < kSide; ++z)
        for (int x = 0; x < kSide; ++x) {
            const int i = z * kSide + x, mine = floor[size_t(i)];
            int until = mine;
            if (x > 0) until = std::max(until, floor[size_t(i - 1)]);
            if (x < kSide - 1) until = std::max(until, floor[size_t(i + 1)]);
            if (z > 0) until = std::max(until, floor[size_t(i - kSide)]);
            if (z < kSide - 1) until = std::max(until, floor[size_t(i + kSide)]);
            for (int y = mine; y < until; ++y) s.sky[15].push_back(y * kLayer + i);
        }

    // --- Spreading, brightest first, so every cell is settled the first time ----------------------------------------
    auto neighbours = [&](int i, auto&& visit) {
        const int x = i % kSide, z = i / kSide % kSide;
        if (x > 0) visit(i - 1);
        if (x < kSide - 1) visit(i + 1);
        if (z > 0) visit(i - kSide);
        if (z < kSide - 1) visit(i + kSide);
        if (i >= kLayer) visit(i - kLayer);
        if (i + kLayer < height * kLayer) visit(i + kLayer);
    };
    for (int level = 15; level > 1; --level) {
        auto& queue = s.sky[size_t(level)];
        for (size_t q = 0; q < queue.size(); ++q) {
            const int i = queue[q];
            if (s.light[size_t(i)] >> 12 != level) continue;
            neighbours(i, [&](int n) {
                const int l = level - std::max(1, int(s.absorb[size_t(n)]));
                uint16_t& at = s.light[size_t(n)];
                if (l <= at >> 12) return;
                at = uint16_t((at & 0x0FFF) | l << 12);
                if (l > 1) s.sky[size_t(l)].push_back(n);
            });
        }
        queue.clear();
    }
    s.sky[1].clear();
    while (!s.lamps.empty()) {
        s.next.clear();
        for (const int i : s.lamps) {
            const uint16_t here = s.light[size_t(i)];
            neighbours(i, [&](int n) {
                const int loss = std::max(1, int(s.absorb[size_t(n)]));
                if (loss >= 15) return;
                uint16_t& at = s.light[size_t(n)];
                uint16_t v = at;
                bool brighter = false;
                for (int c = 0; c < 12; c += 4) {
                    const int l = (here >> c & 15) - loss;
                    if (l > (v >> c & 15)) { v = uint16_t((v & ~(15 << c)) | l << c); brighter = true; }
                }
                if (brighter) { at = v; s.next.push_back(n); }
            });
        }
        s.lamps.swap(s.next);
    }

    // --- Cut out the middle -----------------------------------------------------------------------------------------
    ChunkLight out;
    for (int sec = 0; sec < kSections; ++sec) {
        if (sec >= top) { out[size_t(sec)] = day; continue; }
        for (int y = 0; y < kChunk; ++y)
            for (int z = 0; z < kChunk; ++z)
                std::memcpy(&s.raw[size_t(PaletteStore::index(0, y, z))], &s.light[size_t((sec * kChunk + y) * kLayer + (z + kMargin) * kSide + kMargin)], kChunk * 2);
        const uint16_t first = s.raw[0];
        const bool same = std::all_of(s.raw.begin(), s.raw.end(), [first](uint16_t v) { return v == first; });
        out[size_t(sec)] = same && first == 0xF000 ? day : same && first == 0 ? night : std::make_shared<PaletteStore>(s.raw.data());
    }
    return out;
}

}  // namespace bc
