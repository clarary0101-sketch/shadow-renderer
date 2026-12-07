// Sanity tests for the greedy mesher. Run by CTest in CI too.

#include <cstdio>
#include <cstdint>
#include <vector>

#include "voxel/greedy_mesher.h"
#include "voxel/world.h"

using namespace shadow;

static int naive_face_count(const World& w, int cx, int cz) {
    int faces = 0;
    static const int DX[6] = {1, -1, 0, 0, 0, 0};
    static const int DY[6] = {0, 0, 1, -1, 0, 0};
    static const int DZ[6] = {0, 0, 0, 0, 1, -1};
    for (int y = 0; y < WORLD_HEIGHT; ++y) {
        for (int z = 0; z < CHUNK_SIZE; ++z) {
            for (int x = 0; x < CHUNK_SIZE; ++x) {
                const int gx = cx * CHUNK_SIZE + x;
                const int gy = y;
                const int gz = cz * CHUNK_SIZE + z;
                if (w.block_at(gx, gy, gz) == AIR) continue;
                for (int d = 0; d < 6; ++d) {
                    if (w.block_at(gx + DX[d], gy + DY[d], gz + DZ[d]) == AIR)
                        ++faces;
                }
            }
        }
    }
    return faces;
}

int main() {
    const World world;
    int failures = 0;

    std::uint64_t naive_total = 0, greedy_total = 0;
    for (int cz = -1; cz <= 1; ++cz) {
        for (int cx = -1; cx <= 1; ++cx) {
            ChunkMesh m;
            build_chunk_mesh(world, cx, cz, m);

            if (m.indices.empty()) {
                std::fprintf(stderr, "FAIL: chunk (%d,%d) produced no geometry\n", cx, cz);
                ++failures;
                continue;
            }
            if (m.indices.size() % 3 != 0) {
                std::fprintf(stderr, "FAIL: index count not divisible by 3\n");
                ++failures;
            }
            for (std::uint16_t idx : m.indices) {
                if (idx >= m.vertex_count()) {
                    std::fprintf(stderr, "FAIL: index %u out of range (%zu vertices)\n",
                                 (unsigned)idx, m.vertex_count());
                    ++failures;
                    break;
                }
            }
            if (m.tiles.size() != m.vertex_count() ||
                m.normals.size() != m.vertex_count() ||
                m.lights.size() != m.vertex_count()) {
                std::fprintf(stderr, "FAIL: per-channel vertex data size mismatch\n");
                ++failures;
            }
            if (m.positions.size() != m.vertex_count() * 3) {
                std::fprintf(stderr, "FAIL: position count mismatch\n");
                ++failures;
            }

            const int naive = naive_face_count(world, cx, cz);
            const std::uint64_t greedy = m.indices.size() / 6; // quads
            naive_total += naive;
            greedy_total += greedy;
            if (greedy > (std::uint64_t)naive) {
                std::fprintf(stderr, "FAIL: greedy quads > naive faces (%llu vs %d)\n",
                             (unsigned long long)greedy, naive);
                ++failures;
            }
            std::printf("chunk (%d,%d): naive faces=%d greedy quads=%llu "
                        "(%.1fx fewer)\n",
                        cx, cz, naive, (unsigned long long)greedy,
                        naive > 0 ? (double)naive / (double)greedy : 1.0);
        }
    }

    std::printf("TOTAL: naive=%llu greedy=%llu (%.1fx fewer)\n",
                (unsigned long long)naive_total, (unsigned long long)greedy_total,
                greedy_total > 0 ? (double)naive_total / (double)greedy_total : 1.0);

    if (failures == 0) {
        std::printf("ALL MESHER TESTS PASSED\n");
        return 0;
    }
    std::fprintf(stderr, "%d FAILURES\n", failures);
    return 1;
}
