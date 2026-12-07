#include "core/shadow_renderer.h"

#include <cstdio>
#include <cmath>
#include <cstring>
#include <algorithm>

#include "core/gl_core.h"
#include "voxel/greedy_mesher.h"

namespace shadow {

namespace {

const char* kBlockVS = R"(#version 330 core
layout(location=0) in ivec3 aPos;
layout(location=1) in uint aTile;
layout(location=2) in uint aNormalAO;
layout(location=3) in uint aLight;

uniform mat4 uProj;
uniform mat4 uView;
uniform mat4 uModel;
uniform vec3 uCamPos;

out vec2 vUv;
out vec3 vNormal;
out vec3 vWorldPos;
out vec2 vLight;
out float vFog;

const vec3 NORMALS[6] = vec3[6](
    vec3(1,0,0), vec3(-1,0,0), vec3(0,1,0),
    vec3(0,-1,0), vec3(0,0,1), vec3(0,0,-1));

void main() {
    vec3 worldPos = (uModel * vec4(aPos, 1.0)).xyz;
    gl_Position = uProj * uView * vec4(worldPos, 1.0);
    vWorldPos = worldPos;

    int corner = int(aTile & 3u);
    int tile = int(aTile >> 2u);
    float u = (float(tile % 16) + float(corner == 1 || corner == 2 ? 1 : 0)) / 16.0;
    float v = (float(tile / 16) + float(corner >= 2 ? 1 : 0)) / 16.0;
    vUv = vec2(u, v);

    int nidx = int(aNormalAO >> 4u);
    vNormal = NORMALS[nidx];

    vLight = vec2(float(aLight >> 4u) / 15.0, float(aLight & 15u) / 15.0);

    float dist = distance(worldPos, uCamPos);
    vFog = clamp((dist - 60.0) / (160.0 - 60.0), 0.0, 1.0);
}
)";

const char* kBlockFS = R"(#version 330 core
in vec2 vUv;
in vec3 vNormal;
in vec3 vWorldPos;
in vec2 vLight;
in float vFog;

uniform sampler2D uAtlas;
uniform sampler2D uShadowMap;
uniform mat4 uShadowVP;
uniform vec3 uSunDir;
uniform vec3 uSunColor;
uniform vec3 uAmbient;
uniform vec3 uFogColor;
uniform float uShadowEnabled;

out vec4 fragColor;

float sample_shadow(vec3 worldPos) {
    vec4 sp = uShadowVP * vec4(worldPos, 1.0);
    vec3 ndc = sp.xyz / sp.w;
    vec2 uv = ndc.xy * 0.5 + 0.5;
    if (uv.x < 0.0 || uv.x > 1.0 || uv.y < 0.0 || uv.y > 1.0) return 1.0;
    float depth = ndc.z;
    vec2 texel = 1.0 / vec2(textureSize(uShadowMap, 0));
    float shadow = 0.0;
    for (int dx = -1; dx <= 1; ++dx) {
        for (int dy = -1; dy <= 1; ++dy) {
            float s = texture(uShadowMap, uv + vec2(dx, dy) * texel).r;
            shadow += (s + 0.002 >= depth) ? 1.0 : 0.0;
        }
    }
    return shadow / 9.0;
}

void main() {
    vec4 albedo = texture(uAtlas, vUv);
    vec3 n = normalize(vNormal);
    float ndl = max(dot(n, uSunDir), 0.0);
    float shadow = mix(1.0, sample_shadow(vWorldPos), uShadowEnabled);
    vec3 sky = mix(uAmbient, uSunColor, vLight.x) * (0.35 + 0.65 * ndl * shadow);
    vec3 col = albedo.rgb * sky;
    col = mix(col, uFogColor, vFog);
    fragColor = vec4(col, 1.0);
}
)";

const char* kShadowVS = R"(#version 330 core
layout(location=0) in ivec3 aPos;
uniform mat4 uShadowVP;
uniform mat4 uModel;
void main() {
    gl_Position = uShadowVP * uModel * vec4(aPos, 1.0);
}
)";

const char* kShadowFS = R"(#version 330 core
void main() {}
)";

const char* kSkyVS = R"(#version 330 core
out vec2 vNdc;
void main() {
    vec2 p = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2));
    vNdc = p * 2.0 - 1.0;
    gl_Position = vec4(vNdc, 0.999, 1.0);
}
)";

const char* kSkyFS = R"(#version 330 core
in vec2 vNdc;
uniform vec3 uCamRight;
uniform vec3 uCamUp;
uniform vec3 uCamForward;
uniform float uAspect;
uniform vec3 uZenith;
uniform vec3 uHorizon;
out vec4 fragColor;
void main() {
    vec3 dir = normalize(uCamForward + vNdc.x * uAspect * uCamRight + vNdc.y * uCamUp);
    float h = clamp(dir.y * 0.5 + 0.5, 0.0, 1.0);
    vec3 col = mix(uHorizon, uZenith, pow(h, 0.8));
    fragColor = vec4(col, 1.0);
}
)";

std::uint32_t hash_pixel(unsigned x, unsigned y) {
    std::uint32_t h = x * 374761393u + y * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}

} // namespace

bool ShadowRenderer::init(int width, int height) {
    width_ = width;
    height_ = height;

    const char* version = (const char*)glGetString(GL_VERSION);
    const char* renderer = (const char*)glGetString(GL_RENDERER);
    std::printf("[shadow] GL %s | %s\n",
                version ? version : "?", renderer ? renderer : "?");
    std::printf("[shadow] intel HD2000 profile: OpenGL 3.3 core requested\n");

    if (!create_programs()) return false;
    if (!create_atlas()) return false;
    if (!create_targets(width, height)) return false;

    // VAO for fullscreen passes (core profile requires a bound VAO for
    // every draw call).
    glGenVertexArrays(1, &fullscreen_vao_);

    // Tight row packing for glReadPixels (no 4-byte row padding).
    glPixelStorei(GL_PACK_ALIGNMENT, 1);

    initialized_ = true;
    return true;
}

bool ShadowRenderer::create_programs() {
    block_prog_ = Shader(kBlockVS, kBlockFS);
    block_shadow_prog_ = Shader(kShadowVS, kShadowFS);
    sky_prog_ = Shader(kSkyVS, kSkyFS);
    return block_prog_.valid() && block_shadow_prog_.valid() && sky_prog_.valid();
}

bool ShadowRenderer::create_atlas() {
    constexpr int kTiles = 16;
    constexpr int kTile = 16;
    constexpr int kSize = kTiles * kTile; // 256
    constexpr int kPalette[8][3] = {
        {0, 0, 0},        // 0: air (unused)
        {102, 158, 66},   // 1: grass top
        {124, 146, 82},   // 2: grass side
        {126, 88, 54},    // 3: dirt
        {126, 126, 126},  // 4: stone
        {62, 62, 62},     // 5: bedrock
        {110, 82, 58},    // 6: coarse dirt
        {222, 210, 160},  // 7: sand
    };

    std::vector<std::uint8_t> pixels(kSize * kSize * 3);
    for (int ty = 0; ty < kTiles; ++ty) {
        for (int tx = 0; tx < kTiles; ++tx) {
            const int tile = ty * kTiles + tx;
            const int* c = kPalette[tile < 8 ? tile : 0];
            for (int py = 0; py < kTile; ++py) {
                for (int px = 0; px < kTile; ++px) {
                    const std::uint32_t rnd = hash_pixel(px, py) & 31u;
                    const int n = (int)rnd - 15;
                    const int idx = ((ty * kTile + py) * kSize) + (tx * kTile + px);
                    pixels[idx * 3 + 0] = (std::uint8_t)std::clamp((int)c[0] + n, 0, 255);
                    pixels[idx * 3 + 1] = (std::uint8_t)std::clamp((int)c[1] + n, 0, 255);
                    pixels[idx * 3 + 2] = (std::uint8_t)std::clamp((int)c[2] + n, 0, 255);
                }
            }
        }
    }

    glGenTextures(1, &atlas_tex_);
    glBindTexture(GL_TEXTURE_2D, atlas_tex_);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB8, kSize, kSize, 0,
                 GL_RGB, GL_UNSIGNED_BYTE, pixels.data());
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindTexture(GL_TEXTURE_2D, 0);
    return true;
}

bool ShadowRenderer::create_targets(int width, int height) {
    // Shadow map (depth only).
    glGenTextures(1, &shadow_tex_);
    glBindTexture(GL_TEXTURE_2D, shadow_tex_);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24,
                 kShadowSize, kShadowSize, 0, GL_DEPTH_COMPONENT, GL_FLOAT, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glGenFramebuffers(1, &shadow_fbo_);
    glBindFramebuffer(GL_FRAMEBUFFER, shadow_fbo_);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT,
                           GL_TEXTURE_2D, shadow_tex_, 0);
    glDrawBuffer(GL_NONE);
    glReadBuffer(GL_NONE);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        std::fprintf(stderr, "[shadow] shadow FBO incomplete\n");
        return false;
    }

    // Main render target.
    glGenTextures(1, &target_color_);
    glBindTexture(GL_TEXTURE_2D, target_color_);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB8, width, height, 0,
                 GL_RGB, GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glGenRenderbuffers(1, &target_depth_);
    glBindRenderbuffer(GL_RENDERBUFFER, target_depth_);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, width, height);
    glGenFramebuffers(1, &target_fbo_);
    glBindFramebuffer(GL_FRAMEBUFFER, target_fbo_);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                           GL_TEXTURE_2D, target_color_, 0);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT,
                              GL_RENDERBUFFER, target_depth_);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        std::fprintf(stderr, "[shadow] target FBO incomplete\n");
        return false;
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    return true;
}

void ShadowRenderer::build_world(int radius) {
    cpu_chunks_.clear();
    gpu_chunks_.clear();

    job_coords_.clear();
    for (int cz = -radius; cz <= radius; ++cz) {
        for (int cx = -radius; cx <= radius; ++cx) {
            job_coords_.emplace_back(cx, cz);
            ChunkCPU c;
            cpu_chunks_.push_back(std::move(c));
            auto g = std::make_unique<ChunkGPU>();
            g->origin = Vec3((float)(cx * CHUNK_SIZE), 0.0f,
                             (float)(cz * CHUNK_SIZE));
            gpu_chunks_.push_back(std::move(g));
        }
    }
    total_jobs_ = (int)cpu_chunks_.size();
    next_job_.store(0);
    jobs_done_.store(0);

    const World world;
    const int hw = (int)std::thread::hardware_concurrency();
    const int n_workers = std::max(1, hw > 1 ? hw - 1 : hw);

    workers_.clear();
    for (int w = 0; w < n_workers; ++w) {
        workers_.emplace_back([this, world] {
            for (;;) {
                int job = next_job_.fetch_add(1);
                if (job >= total_jobs_) break;
                const auto [cx, cz] = job_coords_[(std::size_t)job];
                build_chunk_mesh(world, cx, cz, cpu_chunks_[job].mesh);
                cpu_chunks_[job].built = true;
                jobs_done_.fetch_add(1);
            }
        });
    }
    std::printf("[shadow] built %d chunks across %d worker threads\n",
                total_jobs_, n_workers);
}

void ShadowRenderer::wait_for_workers() {
    for (std::thread& t : workers_) {
        if (t.joinable()) t.join();
    }
    workers_.clear();
    upload_pending();
    stats_.ready = true;
}

void ShadowRenderer::upload_pending() {
    for (std::size_t i = 0; i < cpu_chunks_.size(); ++i) {
        ChunkCPU& cpu = cpu_chunks_[i];
        if (cpu.built && !cpu.uploaded) {
            ChunkGPU& gpu = *gpu_chunks_[i];
            gpu.mesh.upload(cpu.mesh);
            gpu.ready = true;
            cpu.uploaded = true;
            stats_.triangles += (std::uint32_t)(gpu.mesh.index_count / 3);
        }
    }
}

void ShadowRenderer::render_shadow_map(const Vec3& light_pos,
                                       const Vec3& light_target) {
    glBindFramebuffer(GL_FRAMEBUFFER, shadow_fbo_);
    glViewport(0, 0, kShadowSize, kShadowSize);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LESS);
    glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
    glEnable(GL_CULL_FACE);
    glCullFace(GL_FRONT); // back-face trick: less acne on terrain
    glClear(GL_DEPTH_BUFFER_BIT);

    const Mat4 proj = Mat4::ortho(-48, 48, -48, 48, 0.5f, 256.0f);
    const Mat4 view = Mat4::look_at(light_pos, light_target, {0, 1, 0});
    shadow_vp_ = proj * view;

    block_shadow_prog_.use();
    block_shadow_prog_.set_mat4("uShadowVP", shadow_vp_.m);
    for (const auto& gp : gpu_chunks_) {
        const ChunkGPU& g = *gp;
        if (!g.ready) continue;
        block_shadow_prog_.set_mat4("uModel", Mat4::translate(g.origin).m);
        g.mesh.bind();
        glDrawElements(GL_TRIANGLES, (GLsizei)g.mesh.index_count,
                       GL_UNSIGNED_SHORT, nullptr);
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glCullFace(GL_BACK);
}

void ShadowRenderer::render_sky(const Camera& cam, float aspect) {
    glDepthMask(GL_FALSE);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);

    const Vec3 fwd = cam.forward();
    const Vec3 right = fwd.cross({0, 1, 0}).normalized();
    const Vec3 up = right.cross(fwd);

    glBindVertexArray(fullscreen_vao_);
    sky_prog_.use();
    sky_prog_.set_vec3("uCamRight", right.x, right.y, right.z);
    sky_prog_.set_vec3("uCamUp", up.x, up.y, up.z);
    sky_prog_.set_vec3("uCamForward", fwd.x, fwd.y, fwd.z);
    sky_prog_.set_float("uAspect", aspect);
    sky_prog_.set_vec3("uZenith", 0.10f, 0.16f, 0.30f);
    sky_prog_.set_vec3("uHorizon", 0.28f, 0.34f, 0.44f);

    glDrawArrays(GL_TRIANGLES, 0, 3);

    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
}

void ShadowRenderer::render_terrain(const Camera& cam) {
    const Mat4 view = cam.view();
    const Mat4 proj = cam.projection((float)width_ / (float)height_);
    const Mat4 vp = proj * view;

    Frustum frustum;
    frustum.extract(vp);

    block_prog_.use();
    block_prog_.set_mat4("uProj", proj.m);
    block_prog_.set_mat4("uView", view.m);
    block_prog_.set_mat4("uShadowVP", shadow_vp_.m);
    block_prog_.set_vec3("uCamPos", cam.position.x, cam.position.y, cam.position.z);
    block_prog_.set_vec3("uSunDir", 0.45f, 0.80f, -0.35f);
    block_prog_.set_vec3("uSunColor", 1.0f, 0.96f, 0.86f);
    block_prog_.set_vec3("uAmbient", 0.30f, 0.36f, 0.44f);
    block_prog_.set_vec3("uFogColor", 0.22f, 0.28f, 0.38f);
    block_prog_.set_float("uShadowEnabled", 1.0f);

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, atlas_tex_);
    block_prog_.set_int("uAtlas", 0);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, shadow_tex_);
    block_prog_.set_int("uShadowMap", 1);

    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LESS);
    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);
    glDisable(GL_BLEND);

    std::uint32_t visible = 0;
    for (const auto& gp : gpu_chunks_) {
        const ChunkGPU& g = *gp;
        if (!g.ready) continue;
        const Vec3 center = g.origin + Vec3(8, 30, 8);
        if (!frustum.sphere_visible(center, 42.0f)) continue;
        ++visible;
        block_prog_.set_mat4("uModel", Mat4::translate(g.origin).m);
        g.mesh.bind();
        glDrawElements(GL_TRIANGLES, (GLsizei)g.mesh.index_count,
                       GL_UNSIGNED_SHORT, nullptr);
    }
    stats_.chunks_visible = visible;
    stats_.chunks_total = (std::uint32_t)gpu_chunks_.size();
}

void ShadowRenderer::render(const Camera& cam, float dt) {
    if (!initialized_) return;

    upload_pending();

    // Sun position for the shadow map.
    const Vec3 sun_dir(0.45f, 0.80f, -0.35f);
    const Vec3 light_pos = cam.position + sun_dir * 120.0f;
    const Vec3 light_target = cam.position;

    render_shadow_map(light_pos, light_target);

    glBindFramebuffer(GL_FRAMEBUFFER, target_fbo_);
    glViewport(0, 0, width_, height_);
    glClearColor(0.22f, 0.28f, 0.38f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    render_sky(cam, (float)width_ / (float)height_);
    render_terrain(cam);

    glBindFramebuffer(GL_FRAMEBUFFER, 0);

    // Ensure GPU work is actually done before the frame is timed (important
    // for truthful headless benchmarking).
    glFinish();

    // Stats (skip the very first frame — its dt includes startup time).
    stats_.frames++;
    if (stats_.frames < 2) return;
    const float ms = dt * 1000.0f;
    stats_.last_frame_ms = ms;
    const double fps = 1.0 / std::max(dt, 1e-4f);
    stats_.min_fps = std::min(stats_.min_fps, fps);
    stats_.max_fps = std::max(stats_.max_fps, fps);
    const double n = (double)(stats_.frames - 1);
    stats_.avg_fps = stats_.avg_fps * (n - 1.0) / n + fps / n;
}

bool ShadowRenderer::capture_frame_as_ppm(const std::string& path) {
    if (!initialized_) return false;
    glFinish();
    glBindFramebuffer(GL_FRAMEBUFFER, target_fbo_);
    std::vector<std::uint8_t> pixels((std::size_t)width_ * height_ * 3);
    glReadPixels(0, 0, width_, height_, GL_RGB, GL_UNSIGNED_BYTE, pixels.data());
    glBindFramebuffer(GL_FRAMEBUFFER, 0);



    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return false;
    std::fprintf(f, "P6\n%d %d\n255\n", width_, height_);
    // OpenGL rows are bottom-up; flip them.
    for (int y = height_ - 1; y >= 0; --y) {
        std::fwrite(&pixels[(std::size_t)y * width_ * 3], 1,
                    (std::size_t)width_ * 3, f);
    }
    std::fclose(f);
    return true;
}

void ShadowRenderer::destroy() {
    if (!initialized_) return;
    initialized_ = false;

    for (std::thread& t : workers_) {
        if (t.joinable()) t.join();
    }
    workers_.clear();

    block_prog_.destroy();
    block_shadow_prog_.destroy();
    sky_prog_.destroy();

    if (atlas_tex_) glDeleteTextures(1, &atlas_tex_);
    if (shadow_tex_) glDeleteTextures(1, &shadow_tex_);
    if (shadow_fbo_) glDeleteFramebuffers(1, &shadow_fbo_);
    if (target_fbo_) glDeleteFramebuffers(1, &target_fbo_);
    if (target_color_) glDeleteTextures(1, &target_color_);
    if (target_depth_) glDeleteRenderbuffers(1, &target_depth_);
    if (fullscreen_vao_) glDeleteVertexArrays(1, &fullscreen_vao_);
    atlas_tex_ = shadow_tex_ = 0;
    shadow_fbo_ = target_fbo_ = 0;
    target_color_ = target_depth_ = 0;
    fullscreen_vao_ = 0;

    for (auto& gp : gpu_chunks_) gp->mesh.destroy();
    gpu_chunks_.clear();
    cpu_chunks_.clear();
}

} // namespace shadow
