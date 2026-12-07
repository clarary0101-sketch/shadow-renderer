#pragma once

#include <cstdint>

namespace shadow {

// Block type ids (tiles in the generated 16x16 atlas).
enum Block : std::uint8_t {
    AIR = 0,
    GRASS_TOP = 1,
    GRASS_SIDE = 2,
    DIRT = 3,
    STONE = 4,
    BEDROCK = 5,
    COARSE_DIRT = 6,
    SAND = 7,
};

constexpr int CHUNK_SIZE = 16;
constexpr int WORLD_HEIGHT = 64;

// Deterministic procedural world. Pure functions — safe to call from
// worker threads. `block_at` / `height_at` take ABSOLUTE coordinates.
class World {
public:
    int height_at(int x, int z) const;
    std::uint8_t block_at(int x, int y, int z) const;

    // 0..15, fades with depth below the local surface.
    int sky_light_at(int x, int y, int z) const;
};

} // namespace shadow
