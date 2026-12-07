#pragma once

#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "core/camera.h"
#include "core/frustum.h"
#include "core/math.h"
#include "core/mesh.h"
#include "core/shader.h"
#include "voxel/world.h"

namespace shadow {

struct RenderStats {
    double avg_fps = 0.0, min_fps = 1e9, max_fps = 0.0;
    float last_frame_ms = 0.0f;
    float mesh_build_total_ms = 0.0f;
    std::uint32_t triangles = 0;
    std::uint32_t chunks_visible = 0, chunks_total = 0;
    std::uint64_t frames = 0;
    bool ready = false;
};

// ---------------------------------------------------------------------------
// Shadow Renderer — the core. Goal: maximum FPS on weak hardware (Intel HD
// Graphics 2000 / dual-core CPUs). Techniques:
//
//   * greedy meshing          → ~5-10x fewer triangles than vanilla MC
//   * 9-byte packed vertices  → tiny VBOs, fast vertex fetch on iGPUs
//   * per-chunk frustum culling
//   * one draw call per chunk
//   * async chunk meshing on worker threads (never blocks the render thread)
//   * forward lighting with a single low-res (1024²) PCF shadow map
//   * no MSAA / no heavy post-pass — fill-rate discipline
//
// The class is platform-independent: it only calls GL functions. A future
// Minecraft mod can reuse it directly (Minecraft already owns a GL context).
// ---------------------------------------------------------------------------
class ShadowRenderer {
public:
    ShadowRenderer() = default;
    ~ShadowRenderer() { destroy(); }

    ShadowRenderer(const ShadowRenderer&) = delete;
    ShadowRenderer& operator=(const ShadowRenderer&) = delete;

    // Creates GL resources. Call after a GL context is current.
    bool init(int width, int height);

    // Starts building chunk meshes for a radius around the origin using
    // worker threads. Called once at startup.
    void build_world(int radius);

    // Blocks until all worker meshes are uploaded to the GPU.
    void wait_for_workers();

    // Renders one frame. `dt` in seconds.
    void render(const Camera& cam, float dt);

    // Reads the last rendered frame and writes a PPM (headless verification).
    bool capture_frame_as_ppm(const std::string& path);

    const RenderStats& stats() const { return stats_; }

    void destroy();

private:
    struct ChunkCPU {
        ChunkMesh mesh;
        bool built = false;
        bool uploaded = false;
    };
    struct ChunkGPU {
        MeshGPU mesh;
        Vec3 origin;
        bool ready = false;
    };

    bool create_programs();
    bool create_atlas();
    bool create_targets(int width, int height);
    void upload_pending();
    void render_shadow_map(const Vec3& light_pos, const Vec3& light_target);
    void render_terrain(const Camera& cam);
    void render_sky(const Camera& cam, float aspect);

    Shader block_prog_, block_shadow_prog_, sky_prog_;
    GLuint atlas_tex_ = 0;
    GLuint shadow_tex_ = 0;
    GLuint shadow_fbo_ = 0;
    GLuint target_fbo_ = 0;
    GLuint target_color_ = 0;
    GLuint target_depth_ = 0;
    GLuint fullscreen_vao_ = 0;

    static constexpr int kShadowSize = 1024;

    std::vector<ChunkCPU> cpu_chunks_;
    std::vector<std::unique_ptr<ChunkGPU>> gpu_chunks_;
    std::vector<std::pair<int, int>> job_coords_;
    std::vector<std::thread> workers_;
    std::mutex queue_mutex_;
    std::atomic<int> next_job_{0};
    std::atomic<int> jobs_done_{0};
    int total_jobs_ = 0;

    int width_ = 0, height_ = 0;
    Mat4 shadow_vp_;
    RenderStats stats_;
    bool initialized_ = false;
};

} // namespace shadow
