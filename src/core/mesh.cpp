#include "core/mesh.h"

namespace shadow {

void ChunkMesh::clear() {
    positions.clear();
    tiles.clear();
    normals.clear();
    lights.clear();
    indices.clear();
}

MeshGPU::MeshGPU() {
    glGenVertexArrays(1, &vao_);
    glGenBuffers(1, &vbo_);
    glGenBuffers(1, &ibo_);
}

MeshGPU::~MeshGPU() {
    destroy();
}

void MeshGPU::destroy() {
    if (vbo_) glDeleteBuffers(1, &vbo_);
    if (ibo_) glDeleteBuffers(1, &ibo_);
    if (vao_) glDeleteVertexArrays(1, &vao_);
    vbo_ = ibo_ = vao_ = 0;
}

void MeshGPU::upload(const ChunkMesh& mesh) {
    const std::size_t stride = 9;
    std::vector<std::uint8_t> interleaved;
    interleaved.reserve(mesh.vertex_count() * stride);
    for (std::size_t i = 0; i < mesh.vertex_count(); ++i) {
        const std::int16_t* p = &mesh.positions[i * 3];
        const std::uint8_t* b = reinterpret_cast<const std::uint8_t*>(p);
        interleaved.insert(interleaved.end(), b, b + 6);
        interleaved.push_back(mesh.tiles[i]);
        interleaved.push_back(mesh.normals[i]);
        interleaved.push_back(mesh.lights[i]);
    }

    glBindVertexArray(vao_);

    glBindBuffer(GL_ARRAY_BUFFER, vbo_);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)interleaved.size(), interleaved.data(), GL_STATIC_DRAW);

    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ibo_);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER,
                 (GLsizeiptr)(mesh.indices.size() * sizeof(std::uint16_t)),
                 mesh.indices.data(), GL_STATIC_DRAW);

    // Location 0: position (int16 xyz) — integer attribute, read by
    // `in ivec3 aPos` in the shaders. MUST use IPointer (the float
    // variant silently corrupts integer reads on some drivers).
    glEnableVertexAttribArray(0);
    glVertexAttribIPointer(0, 3, GL_SHORT, (GLsizei)stride, (void*)0);
    // Location 1: tile byte (integer attribute)
    glEnableVertexAttribArray(1);
    glVertexAttribIPointer(1, 1, GL_UNSIGNED_BYTE, (GLsizei)stride, (void*)6);
    // Location 2: normal/ao byte (integer attribute)
    glEnableVertexAttribArray(2);
    glVertexAttribIPointer(2, 1, GL_UNSIGNED_BYTE, (GLsizei)stride, (void*)7);
    // Location 3: light byte (integer attribute)
    glEnableVertexAttribArray(3);
    glVertexAttribIPointer(3, 1, GL_UNSIGNED_BYTE, (GLsizei)stride, (void*)8);

    glBindVertexArray(0);
    index_count = mesh.indices.size();
}

void MeshGPU::bind() const {
    glBindVertexArray(vao_);
}

} // namespace shadow
