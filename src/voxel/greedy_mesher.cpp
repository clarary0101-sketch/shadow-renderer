#include "voxel/greedy_mesher.h"

#include <array>
#include <cstdio>
#include <cstdint>

namespace shadow {

namespace {

// Face basis where U x V = normal, and corner order:
//   0=(u0,v0) 1=(u1,v0) 2=(u1,v1) 3=(u0,v1)
struct FaceBasis {
    int ux, uy, uz;
    int vx, vy, vz;
    int wx, wy, wz; // slice axis
};

// For each face, U x V must equal the face normal, and U/V components with
// negative sign are iterated in reverse inside build_chunk_mesh (so the u/v
// grid always maps to a positive axis-aligned region).
constexpr std::array<FaceBasis, 6> kBases = {{
    // +X
    {0, 1, 0, 0, 0, 1, 1, 0, 0},
    // -X
    {0, 1, 0, 0, 0, -1, 1, 0, 0},
    // +Y
    {1, 0, 0, 0, 0, -1, 0, 1, 0},
    // -Y
    {1, 0, 0, 0, 0, 1, 0, 1, 0},
    // +Z
    {1, 0, 0, 0, 1, 0, 0, 0, 1},
    // -Z
    {-1, 0, 0, 0, 1, 0, 0, 0, 1},
}};

constexpr std::int8_t kNx[6] = {1, -1, 0, 0, 0, 0};
constexpr std::int8_t kNy[6] = {0, 0, 1, -1, 0, 0};
constexpr std::int8_t kNz[6] = {0, 0, 0, 0, 1, -1};

// Atlas tile per (block, face).
inline int tile_for(std::uint8_t block, int face) {
    switch (block) {
        case GRASS_TOP:    return face == 2 ? 1 : (face == 3 ? 3 : 2);
        case GRASS_SIDE:   return 2;
        case COARSE_DIRT:  return 6;
        case DIRT:         return 3;
        case STONE:        return 4;
        case BEDROCK:      return 5;
        case SAND:         return 7;
        default:           return 3;
    }
}

inline bool opaque(std::uint8_t b) {
    return b != AIR;
}

} // namespace

void build_chunk_mesh(const World& world, int cx, int cz, ChunkMesh& out) {
    out.clear();

    const int ox = cx * CHUNK_SIZE;
    const int oz = cz * CHUNK_SIZE;

    std::array<std::array<std::uint16_t, CHUNK_SIZE>, CHUNK_SIZE> mask{};

    for (int face = 0; face < 6; ++face) {
        const FaceBasis& b = kBases[face];

        // Slices run along the W axis: full world height for Y-facing
        // slice planes, or chunk width for X/Z.
        const int slices = b.wy != 0 ? WORLD_HEIGHT : CHUNK_SIZE;

        for (int s = 0; s < slices; ++s) {
            const bool rev_u = (b.ux + b.uy + b.uz) < 0;
            const bool rev_v = (b.vx + b.vy + b.vz) < 0;

            // Build the 16x16 visibility/class mask for this slice.
            // Negative axes are mirrored by subtracting 15 from the grid
            // coordinate, keeping positions inside [0, 16).
            for (int v = 0; v < CHUNK_SIZE; ++v) {
                const int vv = rev_v ? (v - (CHUNK_SIZE - 1)) : v;
                for (int u = 0; u < CHUNK_SIZE; ++u) {
                    const int uu = rev_u ? (u - (CHUNK_SIZE - 1)) : u;
                    const int x = ox + uu * b.ux + vv * b.vx + s * b.wx;
                    const int y = uu * b.uy + vv * b.vy + s * b.wy;
                    const int z = oz + uu * b.uz + vv * b.vz + s * b.wz;

                    const std::uint8_t blk = world.block_at(x, y, z);
                    if (!opaque(blk)) {
                        mask[v][u] = 0;
                        continue;
                    }
                    const int nx = x + kNx[face];
                    const int ny = y + kNy[face];
                    const int nz = z + kNz[face];
                    if (opaque(world.block_at(nx, ny, nz))) {
                        mask[v][u] = 0;
                        continue;
                    }
                    // Class = tile | light (merge only identical appearance).
                    const int tile = tile_for(blk, face);
                    const int light = world.sky_light_at(x, y, z);
                    mask[v][u] = (std::uint16_t)((tile << 4) | light);
                }
            }

            // Greedy scan: merge runs into rectangles.
            for (int v = 0; v < CHUNK_SIZE; ++v) {
                for (int u = 0; u < CHUNK_SIZE; ++u) {
                    const std::uint16_t cls = mask[v][u];
                    if (cls == 0) continue;

                    // Width of run starting at (u, v).
                    int width = 1;
                    while (u + width < CHUNK_SIZE && mask[v][u + width] == cls)
                        ++width;

                    // Height: extend while the whole row matches.
                    int height = 1;
                    bool blocked = false;
                    while (v + height < CHUNK_SIZE && !blocked) {
                        for (int k = 0; k < width; ++k) {
                            if (mask[v + height][u + k] != cls) {
                                blocked = true;
                                break;
                            }
                        }
                        if (!blocked) ++height;
                    }

                    // Clear the consumed region.
                    for (int vv = v; vv < v + height; ++vv)
                        for (int uu = u; uu < u + width; ++uu)
                            mask[vv][uu] = 0;

                    const int tile = (cls >> 4) & 0xF;
                    const int light = cls & 0xF;

                    // Quad corner world positions (relative to chunk origin).
                    const int corner_uv[4][2] = {{u, v}, {u + width, v},
                                                 {u + width, v + height}, {u, v + height}};

                    const std::size_t vtx = out.vertex_count();
                    for (int c = 0; c < 4; ++c) {
                        const int du = corner_uv[c][0];
                        const int dv = corner_uv[c][1];
                        const int duu = rev_u ? (du - (CHUNK_SIZE - 1)) : du;
                        const int dvv = rev_v ? (dv - (CHUNK_SIZE - 1)) : dv;
                        out.positions.push_back((std::int16_t)(duu * b.ux + dvv * b.vx + s * b.wx));
                        out.positions.push_back((std::int16_t)(duu * b.uy + dvv * b.vy + s * b.wy));
                        out.positions.push_back((std::int16_t)(duu * b.uz + dvv * b.vz + s * b.wz));
                        out.tiles.push_back((std::uint8_t)((tile << 2) | c));
                        out.normals.push_back((std::uint8_t)((face << 4) | 0));
                        out.lights.push_back((std::uint8_t)((light << 4) | 0));
                    }

                    // Two triangles, CCW in (U, V) plane.
                    out.indices.push_back((std::uint16_t)(vtx + 0));
                    out.indices.push_back((std::uint16_t)(vtx + 1));
                    out.indices.push_back((std::uint16_t)(vtx + 2));
                    out.indices.push_back((std::uint16_t)(vtx + 0));
                    out.indices.push_back((std::uint16_t)(vtx + 2));
                    out.indices.push_back((std::uint16_t)(vtx + 3));

                    u += width - 1;
                }
            }
        }
    }
}

} // namespace shadow
