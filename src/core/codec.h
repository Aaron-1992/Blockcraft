// Byte-level LZ compression (LZ4 block format) and a little binary reader / writer for save files.
#pragma once
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace bc {

using Bytes = std::vector<uint8_t>;

Bytes compress(const uint8_t* data, size_t size);
// False when the input is damaged; never reads or writes out of bounds.
bool decompress(const uint8_t* data, size_t size, uint8_t* out, size_t outSize);

class ByteWriter {
public:
    template <class T> void put(const T& v) {
        static_assert(std::is_trivially_copyable_v<T>);
        const size_t at = bytes.size();
        bytes.resize(at + sizeof(T));
        std::memcpy(&bytes[at], &v, sizeof(T));
    }
    void putString(const std::string& s) { put(uint32_t(s.size())); bytes.insert(bytes.end(), s.begin(), s.end()); }
    void putBytes(const uint8_t* p, size_t n) { bytes.insert(bytes.end(), p, p + n); }
    Bytes bytes;
};

class ByteReader {
public:
    ByteReader(const uint8_t* p, size_t n) : p_(p), n_(n) {}
    explicit ByteReader(const Bytes& b) : ByteReader(b.data(), b.size()) {}
    template <class T> T get() {
        T v{};
        if (n_ - at_ < sizeof(T)) { ok_ = false; at_ = n_; return v; }
        std::memcpy(&v, p_ + at_, sizeof(T));
        at_ += sizeof(T);
        return v;
    }
    std::string getString() {
        const auto n = get<uint32_t>();
        if (n_ - at_ < n) { ok_ = false; at_ = n_; return {}; }
        std::string s(reinterpret_cast<const char*>(p_ + at_), n);
        at_ += n;
        return s;
    }
    const uint8_t* getBytes(size_t n) {
        if (n_ - at_ < n) { ok_ = false; at_ = n_; return nullptr; }
        const uint8_t* p = p_ + at_;
        at_ += n;
        return p;
    }
    bool ok() const { return ok_; }
    size_t remaining() const { return n_ - at_; }

private:
    const uint8_t* p_;
    size_t n_, at_ = 0;
    bool ok_ = true;
};

}  // namespace bc
