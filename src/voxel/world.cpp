#include "voxel/world.h"

#include <cmath>

#include "voxel/noise.h"

namespace shadow {

int World::height_at(int x, int z) const {
    float h = 26.0f
            + 6.0f * std::sin(x * 0.03f + 0.7f) * std::cos(z * 0.027f)
            + 3.0f * std::sin((x + z) * 0.05f)
            + (hash01(x >> 2, z >> 2) * 4.0f - 2.0f);
    return (int)std::lround(h);
}

std::uint8_t World::block_at(int x, int y, int z) const {
    if (y < 0 || y >= WORLD_HEIGHT) return AIR;
    const int h = height_at(x, z);
    if (y > h) return AIR;

    if (y == h) {
        // Surface layer. Grass on top, sand near "water level" dips.
        const float r = hash01(x, z);
        if (h < 22) return r < 0.8f ? SAND : GRASS_TOP;
        return r < 0.75f ? GRASS_TOP : COARSE_DIRT;
    }
    if (y >= h - 3) return DIRT;
    if (y < 2) return BEDROCK;
    return STONE;
}

int World::sky_light_at(int x, int y, int z) const {
    const int h = height_at(x, z);
    const int depth = h - y;
    if (depth <= 0) return 15;
    int light = 15 - depth / 2;
    if (light < 4) light = 4;
    return light;
}

} // namespace shadow
