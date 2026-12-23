#include "core/codec.h"

namespace bc {
namespace {
constexpr int kHashBits = 15;
constexpr size_t kMinMatch = 4, kTail = 12, kMaxOffset = 65535;

uint32_t read32(const uint8_t* p) { uint32_t v; std::memcpy(&v, p, 4); return v; }

void putLength(Bytes& out, size_t n) {
    while (n >= 255) { out.push_back(255); n -= 255; }
    out.push_back(uint8_t(n));
}
}  // namespace

Bytes compress(const uint8_t* in, size_t size) {
    Bytes out;
    out.reserve(size / 3 + 64);
    std::vector<uint32_t> table(size_t(1) << kHashBits, 0);   // position + 1 of the last occurrence
    size_t at = 0, anchor = 0;
    const size_t limit = size > kTail ? size - kTail : 0;
    auto emit = [&](size_t literals, size_t match, size_t offset) {
        out.push_back(uint8_t((literals < 15 ? literals : 15) << 4 | (match ? (match - kMinMatch < 15 ? match - kMinMatch : 15) : 0)));
        if (literals >= 15) putLength(out, literals - 15);
        out.insert(out.end(), in + anchor, in + anchor + literals);
        if (!match) return;
        out.push_back(uint8_t(offset));
        out.push_back(uint8_t(offset >> 8));
        if (match - kMinMatch >= 15) putLength(out, match - kMinMatch - 15);
    };
    while (at < limit) {
        const uint32_t v = read32(in + at), h = (v * 2654435761u) >> (32 - kHashBits);
        const size_t ref = table[h];
        table[h] = uint32_t(at + 1);
        if (!ref || at - (ref - 1) > kMaxOffset || read32(in + ref - 1) != v) { ++at; continue; }
        size_t len = kMinMatch;
        const size_t from = ref - 1;
        while (at + len < size - 5 && in[from + len] == in[at + len]) ++len;
        emit(at - anchor, len, at - from);
        at += len;
        anchor = at;
    }
    emit(size - anchor, 0, 0);
    return out;
}

bool decompress(const uint8_t* in, size_t size, uint8_t* out, size_t outSize) {
    size_t i = 0, o = 0;
    auto length = [&](size_t n) {
        if (n != 15) return n;
        uint8_t b = 255;
        while (b == 255 && i < size) n += b = in[i++];
        return n;
    };
    while (i < size) {
        const uint8_t token = in[i++];
        const size_t literals = length(token >> 4);
        if (literals > size - i || literals > outSize - o) return false;
        std::memcpy(out + o, in + i, literals);
        i += literals; o += literals;
        if (i == size) break;
        if (size - i < 2) return false;
        const size_t offset = in[i] | size_t(in[i + 1]) << 8;
        i += 2;
        const size_t match = length(token & 15) + kMinMatch;
        if (!offset || offset > o || match > outSize - o) return false;
        for (size_t k = 0; k < match; ++k) out[o + k] = out[o + k - offset];
        o += match;
    }
    return o == outSize;
}

}  // namespace bc
