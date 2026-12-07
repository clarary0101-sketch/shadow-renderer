#pragma once

#include <cstdint>
#include <vector>

#include "core/gl_core.h"

namespace shadow {

// Vertex format (stride = 9 bytes):
//   0: int16 x, 2: int16 y, 4: int16 z   (block-space coordinates)
//   6: uint8  packed tile: (tile << 2) | corner  (corner 0..3)
//   7: uint8  packed normal: (normal_index << 4) | ao  (normal_index 0..5, ao 0..3)
//   8: uint8  packed light: (sky_light << 4) | torch_light
struct ChunkMesh {
    std::vector<std::int16_t> positions; // 3 per vertex
    std::vector<std::uint8_t>  tiles;     // 1 per vertex
    std::vector<std::uint8_t>  normals;   // 1 per vertex
    std::vector<std::uint8_t>  lights;    // 1 per vertex
    std::vector<std::uint16_t> indices;   // triangle indices

    std::size_t vertex_count() const { return positions.size() / 3; }
    void clear();
};

// GPU-side counterpart: owns the VBO/IBO/VAO.
class MeshGPU {
public:
    MeshGPU();
    ~MeshGPU();

    MeshGPU(const MeshGPU&) = delete;
    MeshGPU& operator=(const MeshGPU&) = delete;

    void upload(const ChunkMesh& mesh);
    void destroy();
    void bind() const;
    std::size_t index_count = 0;

private:
    GLuint vao_ = 0, vbo_ = 0, ibo_ = 0;
};

} // namespace shadow
