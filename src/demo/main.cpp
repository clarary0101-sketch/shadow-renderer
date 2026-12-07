// Shadow Renderer — demo application.
//
// Usage:
//   shadow_demo                      # windowed (X11 / Windows)
//   shadow_demo --headless --frames 240 --size 1280x720 --out out_frames
//   shadow_demo --radius 6           # world size (chunks)

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "core/camera.h"
#include "core/gl_core.h"
#include "core/shadow_renderer.h"
#include "host/host.h"

using namespace shadow;

namespace {

Host* g_proc_host = nullptr;

void* proc_helper(const char* name) {
    return g_proc_host ? g_proc_host->get_proc(name) : nullptr;
}

struct InputState {
    bool keys[KEY_COUNT] = {};
    double last_frame = 0.0;
};

bool on_key(void* userdata, Key key, bool down) {
    InputState* in = (InputState*)userdata;
    if (key >= 0 && key < KEY_COUNT) in->keys[key] = down;
    return true;
}

float clampf(float v, float lo, float hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

} // namespace

int main(int argc, char** argv) {
    bool headless = false;
    int frames = 240;
    int width = 1280, height = 720;
    int radius = 5;
    std::string out_dir = "out_frames";

    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--headless") headless = true;
        else if (a == "--frames" && i + 1 < argc) frames = std::atoi(argv[++i]);
        else if (a == "--radius" && i + 1 < argc) radius = std::atoi(argv[++i]);
        else if (a == "--out" && i + 1 < argc) out_dir = argv[++i];
        else if (a == "--size" && i + 1 < argc) {
            int w = 0, h = 0;
            if (std::sscanf(argv[++i], "%dx%d", &w, &h) == 2 && w > 0 && h > 0) {
                width = w; height = h;
            }
        }
    }

    InputState input;
    HostCallbacks cb;
    cb.userdata = &input;
    cb.key = on_key;

    Host* host = create_host();
    if (!host || !host->init(width, height, headless, &input, cb)) {
        std::fprintf(stderr, "[shadow] failed to create host/context\n");
        return 1;
    }
    g_proc_host = host;
    if (!gl_load_all(proc_helper)) {
        std::fprintf(stderr, "[shadow] failed to load GL functions\n");
        return 1;
    }

    ShadowRenderer renderer;
    if (!renderer.init(width, height)) {
        std::fprintf(stderr, "[shadow] renderer init failed\n");
        return 1;
    }

    const auto t0 = std::chrono::steady_clock::now();
    renderer.build_world(radius);
    renderer.wait_for_workers();
    const auto t1 = std::chrono::steady_clock::now();
    const double build_ms = std::chrono::duration<double, std::milli>(t1 - t0).count();
    std::printf("[shadow] world build took %.1f ms (%d chunks, %u triangles)\n",
                build_ms, (int)(renderer.stats().chunks_total),
                renderer.stats().triangles);

    Camera cam;
    cam.position = {0, 55, 110};

    std::vector<std::string> captures;
    bool running = true;
    std::uint64_t frame = 0;
    auto last = std::chrono::steady_clock::now();

    auto save_frame = [&](const char* name) {
        char path[512];
        std::snprintf(path, sizeof(path), "%s/%s", out_dir.c_str(), name);
        if (renderer.capture_frame_as_ppm(path)) {
            std::printf("[shadow] captured %s\n", path);
        }
    };

    while (running) {
        const auto now = std::chrono::steady_clock::now();
        float dt = std::chrono::duration<float>(now - last).count();
        last = now;
        if (dt > 0.05f) dt = 0.05f;

        if (headless) {
            // Auto-orbit around the world for a deterministic benchmark.
            const float t = (float)frame * 0.02f;
            cam.yaw = t;
            cam.pitch = -0.30f;
            cam.position = {std::sin(t) * 95.0f, 60.0f,
                            std::cos(t) * 95.0f};
        } else {
            if (!host->poll()) break;
            const float speed = 30.0f * dt;
            const Vec3 fwd = cam.forward();
            const Vec3 right = fwd.cross({0, 1, 0}).normalized();
            if (input.keys[KEY_W]) cam.position = cam.position + fwd * speed;
            if (input.keys[KEY_S]) cam.position = cam.position - fwd * speed;
            if (input.keys[KEY_D]) cam.position = cam.position + right * speed;
            if (input.keys[KEY_A]) cam.position = cam.position - right * speed;
            if (input.keys[KEY_SPACE]) cam.position.y += speed;
            if (input.keys[KEY_SHIFT]) cam.position.y -= speed;
            if (input.keys[KEY_LEFT]) cam.yaw += 1.8f * dt;
            if (input.keys[KEY_RIGHT]) cam.yaw -= 1.8f * dt;
            if (input.keys[KEY_UP]) cam.pitch = clampf(cam.pitch + 1.2f * dt, -1.5f, 1.5f);
            if (input.keys[KEY_DOWN]) cam.pitch = clampf(cam.pitch - 1.2f * dt, -1.5f, 1.5f);
            if (input.keys[KEY_ESC]) break;
        }

        renderer.render(cam, dt);
        ++frame;

        if (headless && frame == 1) save_frame("frame_000001.ppm");
        if (headless && frame == frames / 2) save_frame("frame_mid.ppm");
        if (headless && frame == frames) save_frame("frame_last.ppm");

        if (!headless && !host->swap()) break;

        if (frame % 60 == 0) {
            const RenderStats& s = renderer.stats();
            std::printf("[shadow] frame %llu | fps avg %.1f min %.1f max %.1f | "
                        "%.2f ms | tris %u | chunks %u/%u\n",
                        (unsigned long long)frame, s.avg_fps, s.min_fps, s.max_fps,
                        s.last_frame_ms, s.triangles, s.chunks_visible,
                        s.chunks_total);
        }
        if (headless && frame >= (std::uint64_t)frames) running = false;
    }

    const RenderStats& s = renderer.stats();
    std::printf("SHADOW_SUMMARY avg_fps=%.1f min_fps=%.1f max_fps=%.1f "
                "triangles=%u chunks=%u/%u frames=%llu build_ms=%.1f\n",
                s.avg_fps, s.min_fps, s.max_fps, s.triangles,
                s.chunks_visible, s.chunks_total,
                (unsigned long long)s.frames, build_ms);

    renderer.destroy();
    host->shutdown();
    delete host;
    return 0;
}
