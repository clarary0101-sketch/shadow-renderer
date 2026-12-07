#pragma once

#include <cstdint>

namespace shadow {

// Fast deterministic integer hash → [0,1)
inline float hash01(std::int32_t x, std::int32_t y, std::int32_t z) {
    std::uint32_t h = (std::uint32_t)x * 374761393u;
    h ^= (std::uint32_t)y * 668265263u;
    h ^= (std::uint32_t)z * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    h ^= h >> 16;
    return (h & 0xFFFFFFu) * (1.0f / 16777216.0f);
}

inline float hash01(std::int32_t x, std::int32_t z) {
    return hash01(x, z, 0);
}

// Smooth interpolation between two values.
inline float smoothstep01(float t) {
    return t * t * (3.0f - 2.0f * t);
}

} // namespace shadow
