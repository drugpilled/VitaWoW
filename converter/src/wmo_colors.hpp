#pragma once
#include <array>
#include <cstdint>
#include <cstring>
#include <vector>

namespace w3d {
// Classic group chunks use reversed FourCCs. Read the first complete MOCV
// independently of chunk ordering and the upstream loader's white fallback.
// Keep authored alpha intact; its rendering semantics are resolved separately.
inline std::vector<std::array<uint8_t, 4>> groupVertexColors(const std::vector<uint8_t>& b, size_t count) {
    for (size_t p = 0; p + 8 <= b.size();) {
        uint32_t len;
        std::memcpy(&len, &b[p + 4], 4);
        if (len > b.size() - p - 8) return {};
        if (!std::memcmp(&b[p], "PGOM", 4) && len >= 68) {
            const size_t end = p + 8 + len;
            for (size_t q = p + 8 + 68; q + 8 <= end;) {
                uint32_t n;
                std::memcpy(&n, &b[q + 4], 4);
                if (n > end - q - 8) return {};
                if (!std::memcmp(&b[q], "VCOM", 4)) {
                    if (!count || n % 4 || n / 4 != count) return {};
                    std::vector<std::array<uint8_t, 4>> colors(count);
                    for (size_t i = 0; i < count; ++i) {
                        const uint8_t* v = &b[q + 8 + i * 4];
                        colors[i] = {v[2], v[1], v[0], v[3]};
                    }
                    return colors;
                }
                q += 8 + n;
            }
            return {};
        }
        p += 8 + len;
    }
    return {};
}

}
