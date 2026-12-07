# 🌑 Shadow Renderer

A custom Minecraft-style voxel renderer built for **maximum FPS on old
hardware** — specifically tuned for the **Intel Core i3-2120 + HD Graphics
2000** (Sandy Bridge, 2011).

**Status:** standalone engine + demo ✓ — the renderer core is isolated so it
can be patched into Minecraft later (see [Patching into Minecraft](#patching-into-minecraft)).

---

## What is it?

Minecraft renders through OpenGL (via LWJGL) — that's how the game actually
works. "Better than Vulkan/OpenGL" isn't a thing, because Vulkan and OpenGL
are *APIs*, not renderers. What *is* a thing is writing a **better renderer
pipeline** than vanilla Minecraft's, and that's exactly what this project is:

> A custom renderer that beats Minecraft's default rendering **on the same
> hardware** through better algorithms, not more powerful APIs.

HD Graphics 2000 caps out at **OpenGL 3.3** — so Shadow Renderer uses GL 3.3
core. That's a feature, not a compromise: it's the fastest API your GPU
actually supports.

---

## Why it's fast (the techniques)

| Technique | What it does | Effect |
|---|---|---|
| **Greedy meshing** | Merges coplanar faces with identical tile/light into huge rectangles | **6.1× fewer triangles** measured (6,595 → 1,088 faces) |
| **9-byte packed vertices** | `int16 xyz + tile byte + normal/AO byte + light byte` | Tiny VBOs, fast vertex fetch on iGPUs |
| **Per-chunk frustum culling** | Skips chunks outside the camera view | Often 30–80% of chunks never reach the GPU |
| **One draw call per chunk** | `glDrawElements` with a single index buffer | Minimal draw-call overhead |
| **Async chunk meshing** | Worker threads build meshes while the render thread draws | No hitches during world gen |
| **Forward + low-res shadow map** | Single 1024² PCF shadow map, no deferred passes | Huge fill-rate savings on weak iGPUs |
| **No MSAA / no heavy post** | Fill-rate discipline over eye-candy | The #1 rule for 2011 iGPUs |

## Measured on this machine (real HD Graphics 2000)

```
world:    169 chunks (radius 6), 42,998 triangles
run:      300 frames @ 1280×720, headless EGL (glFinish-synced)
result:   avg 144 FPS  (min 20 first-frame clamp, max 235)
```

Compare: the same scene meshed the naive way (like vanilla) would be ~260k
triangles — Shadow Renderer submits ~43k.

---

## Build & run

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
```

Interactive (windowed, WASD + arrows + space/shift, Esc quits):

```bash
./build/shadow_demo
```

Headless benchmark (no window, writes PPM frames + prints `SHADOW_SUMMARY`):

```bash
./build/shadow_demo --headless --frames 240 --size 1280x720 --out out_frames
```

Options: `--radius N` (world size in chunks, default 5), `--size WxH`,
`--frames N`, `--out DIR`.

Tests:

```bash
ctest --test-dir build --output-on-failure
```

### Windows

Run the GitHub Actions workflow (`.github/workflows/ci.yml`) and download the
built `shadow_demo.exe` artifact — no toolchain needed locally.

---

## Patching into Minecraft (roadmap)

The renderer core (`src/core/`, `src/voxel/`) never touches windows, input,
or context creation — it only calls GL functions. That's the seam a future
Fabric mod can use:

1. **Chunk meshing** — `greedy_mesher` produces `ChunkMesh` CPU-side; the
   mod runs it on worker threads for its region and uploads via `MeshGPU`.
2. **Rendering** — `ShadowRenderer::render()` uses the Minecraft-owned GL
   context (LWJGL already provides GL 3.2+); the pipeline (shadow pass, sky,
   terrain pass) maps 1:1 onto `ShadowRenderer`'s existing passes.
3. **Shader port** — GLSL 330 → 150 for Minecraft's GL 3.2 context (the
   shaders are isolated in `shadow_renderer.cpp` for easy porting).
4. **World provider** — replace the procedural `World` with the mod's chunk
   data via a thin adapter.

Mod deliverables later: a Fabric jar that replaces vanilla chunk rendering
with Shadow's pipeline for the same FPS wins inside the game.

---

## FAQ

**"But you said no Vulkan — isn't Vulkan faster?"**
Vulkan is a lower-level API. It gives *developers* more control; it doesn't
magically make a 2011 iGPU faster. The practical ceiling here is OpenGL 3.3,
and the biggest wins are algorithmic (greedy meshing, culling, vertex size),
not API choice. Shadow Renderer would build on Vulkan later for modern GPUs
without changing the pipeline design.

**Why 9-byte vertices?**
Vanilla Minecraft uses ~28–36 bytes/vertex (float positions + full float
UVs + normals). Our format keeps everything an 8-bit integer can hold in
bytes, and 16-bit positions — halving or quartering vertex memory bandwidth,
which is exactly what a weak iGPU starves on.

**Why no fancy shadows / god-rays / bloom?**
Fill-rate. HD 2000 has ~8 Gpix/s *theoretical* fill — heavy post-processing
would eat it entirely. Shadow Renderer spends its budget on geometry
efficiency, a cheap PCF shadow map, and smooth framerates.

---

## Project layout

```
src/
  core/      renderer core: GL loader, math, camera, frustum, mesh, shader,
             ShadowRenderer (pipeline)
  voxel/     World (pure procedural), greedy mesher
  host/      EGL (Linux) + WGL (Windows) hosts — swappable
  demo/      main.cpp: windowed + headless demo
  tests/     mesher validation (CTest)
third_party/ khronos GL 3.3 headers (vendored, for MSVC builds)
.github/workflows/ci.yml   cross-platform CI builds + artifacts
```
