#pragma once

#include "core/mesh.h"
#include "voxel/world.h"

namespace shadow {

// Builds a ChunkMesh for chunk (cx, cz) using greedy meshing.
// Merges coplanar faces with identical tile/light into large quads →
// up to ~10x fewer triangles than naive per-block face meshing.
void build_chunk_mesh(const World& world, int cx, int cz, ChunkMesh& out);

} // namespace shadow
