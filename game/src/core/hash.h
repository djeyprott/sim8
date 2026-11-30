#pragma once
// FNV-1a hashing for state hashes, and CRC32 (zlib polynomial) for file sections.
#include <cstddef>
#include <cstdint>
#include <vector>

namespace sim8 {

struct Hasher {
    uint64_t h = 0xCBF29CE484222325ull;
    void bytes(const void* p, size_t n) {
        auto* b = static_cast<const unsigned char*>(p);
        for (size_t i = 0; i < n; ++i) { h ^= b[i]; h *= 0x100000001B3ull; }
    }
    template <class T> void value(const T& v) { bytes(&v, sizeof(T)); }
    template <class T> void vec(const std::vector<T>& v) {
        uint64_t n = v.size();
        value(n);
        if (n) bytes(v.data(), n * sizeof(T));
    }
};

inline uint32_t crc32(const void* data, size_t n, uint32_t crc = 0) {
    static uint32_t table[256] = {};
    static bool init = false;
    if (!init) {
        for (uint32_t i = 0; i < 256; ++i) {
            uint32_t c = i;
            for (int k = 0; k < 8; ++k) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
            table[i] = c;
        }
        init = true;
    }
    crc = ~crc;
    auto* b = static_cast<const unsigned char*>(data);
    for (size_t i = 0; i < n; ++i) crc = table[(crc ^ b[i]) & 0xFF] ^ (crc >> 8);
    return ~crc;
}

}  // namespace sim8
