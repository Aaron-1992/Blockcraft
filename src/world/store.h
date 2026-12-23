// 32 x 32 x 32 sixteen-bit values, kept as small as their variety allows: a uniform section costs nothing, one with two
// kinds of block 4 KB. Used for blocks and for light.
#pragma once
#include <cstdint>
#include <memory>
#include <vector>

#include "world/constants.h"

namespace bc {

class PaletteStore {
public:
    static constexpr int kVolume = kChunk * kChunk * kChunk;
    static constexpr int index(int x, int y, int z) { return y << 10 | z << 5 | x; }   // each 0..31

    explicit PaletteStore(uint16_t fill = 0) : palette_{fill} {}
    explicit PaletteStore(const uint16_t* raw) { assign(raw); }

    uint16_t get(int i) const {
        if (bits_ == 0) return palette_[0];
        const uint64_t w = words_[size_t(i) >> shift_];
        const auto v = uint32_t(w >> ((uint32_t(i) & ((1u << shift_) - 1u)) * bits_)) & mask_;
        return bits_ == 16 ? uint16_t(v) : palette_[v];
    }
    void set(int i, uint16_t v);
    void assign(const uint16_t* raw);
    void extract(uint16_t* raw) const;

    bool uniform() const { return bits_ == 0; }
    // Every value that occurs (and perhaps some that no longer do); empty when there are too many to list.
    const std::vector<uint16_t>& palette() const { return palette_; }
    // For saving: values are `bits` wide and packed into words, as numbers in the palette (or as they are, with 16 bits).
    int bits() const { return bits_; }
    const std::vector<uint64_t>& words() const { return words_; }
    static bool plausible(int bits, size_t palette, size_t words);
    PaletteStore(int bits, std::vector<uint16_t> palette, std::vector<uint64_t> words);

    size_t bytes() const { return words_.size() * 8 + palette_.size() * 2; }

private:
    void resize(int bits);
    std::vector<uint16_t> palette_;
    std::vector<uint64_t> words_;
    uint32_t mask_ = 0;
    uint8_t bits_ = 0, shift_ = 0;   // bits per value: 0, 1, 2, 4, 8 or 16; 1 << shift_ values per word
};

using StorePtr = std::shared_ptr<PaletteStore>;
using StoreView = std::shared_ptr<const PaletteStore>;

}  // namespace bc
