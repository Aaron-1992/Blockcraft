#include "world/store.h"

#include <algorithm>
#include <bit>

namespace bc {

void PaletteStore::resize(int bits) {
    bits_ = uint8_t(bits);
    shift_ = uint8_t(bits ? 6 - std::countr_zero(unsigned(bits)) : 0);
    mask_ = bits ? (1u << bits) - 1u : 0u;
    words_.assign(bits ? size_t(kVolume) >> shift_ : 0, 0);
}

bool PaletteStore::plausible(int bits, size_t palette, size_t words) {
    if (bits == 0) return palette == 1 && words == 0;
    if (bits != 1 && bits != 2 && bits != 4 && bits != 8 && bits != 16) return false;
    return words == size_t(kVolume) * size_t(bits) / 64 && (bits == 16 ? palette == 0 : palette > 0 && palette <= size_t(1) << bits);
}

PaletteStore::PaletteStore(int bits, std::vector<uint16_t> palette, std::vector<uint64_t> words) : palette_(std::move(palette)) {
    resize(bits);
    words_ = std::move(words);
    if (bits && bits < 16) palette_.reserve(size_t(1) << bits);
    if (bits_ && bits_ < 16 && palette_.size() < size_t(1) << bits_) {   // damaged data must not point past the palette
        const auto n = uint32_t(palette_.size());
        for (uint64_t& w : words_)
            for (int at = 0; at < 64; at += bits_) if ((w >> at & mask_) >= n) w &= ~(uint64_t(mask_) << at);
    }
}

void PaletteStore::assign(const uint16_t* raw) {
    static thread_local std::vector<int32_t> slot(65536, -1);
    palette_.clear();
    uint16_t last = raw[0];
    slot[last] = 0;
    palette_.push_back(last);
    for (int i = 1; i < kVolume; ++i) {
        if (raw[i] == last) continue;
        last = raw[i];
        if (slot[last] < 0) {
            slot[last] = int32_t(palette_.size());
            palette_.push_back(last);
        }
    }
    const size_t n = palette_.size();
    resize(n == 1 ? 0 : n <= 2 ? 1 : n <= 4 ? 2 : n <= 16 ? 4 : n <= 256 ? 8 : 16);
    if (bits_) {
        const int per = 1 << shift_;
        for (int w = 0, i = 0; i < kVolume; ++w) {
            uint64_t bits = 0;
            for (int k = 0; k < per; ++k, ++i) bits |= uint64_t(bits_ == 16 ? raw[i] : uint32_t(slot[raw[i]])) << (k * bits_);
            words_[size_t(w)] = bits;
        }
    }
    for (const uint16_t v : palette_) slot[v] = -1;
    if (bits_ == 16) palette_.clear();
}

void PaletteStore::extract(uint16_t* raw) const {
    if (bits_ == 0) { std::fill_n(raw, kVolume, palette_[0]); return; }
    const int per = 1 << shift_;
    for (const uint64_t word : words_) {
        uint64_t w = word;
        if (bits_ == 16) for (int k = 0; k < per; ++k, w >>= 16) *raw++ = uint16_t(w);
        else for (int k = 0; k < per; ++k, w >>= bits_) *raw++ = palette_[w & mask_];
    }
}

void PaletteStore::set(int i, uint16_t v) {
    uint32_t code = v;
    if (bits_ != 16) {
        const auto it = std::find(palette_.begin(), palette_.end(), v);
        code = uint32_t(it - palette_.begin());
        if (it == palette_.end()) {
            if (palette_.size() == (size_t(1) << bits_)) {   // full: start over with room for this value
                static thread_local std::vector<uint16_t> raw(kVolume);
                extract(raw.data());
                raw[size_t(i)] = v;
                assign(raw.data());
                return;
            }
            palette_.push_back(v);
        } else if (bits_ == 0) return;
    }
    const uint32_t at = (uint32_t(i) & ((1u << shift_) - 1u)) * bits_;
    uint64_t& w = words_[size_t(i) >> shift_];
    w = (w & ~(uint64_t(mask_) << at)) | uint64_t(code) << at;
}

}  // namespace bc
