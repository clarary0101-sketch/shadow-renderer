#pragma once

#include "core/math.h"

namespace shadow {

// Frustum extracted from a combined view-projection matrix.
// Used for per-chunk culling — one of the biggest FPS wins on weak CPUs.
class Frustum {
public:
    struct Plane {
        float a, b, c, d;
        float distance(const Vec3& p) const {
            return a * p.x + b * p.y + c * p.z + d;
        }
    };

    void extract(const Mat4& vp) {
        // Gribb–Hartmann extraction for column-major matrices.
        const float* m = vp.m;
        for (int i = 0; i < 4; ++i) {
            // left, right, bottom, top
            planes_[i].a = m[3] + m[i];
            planes_[i].b = m[7] + m[4 + i];
            planes_[i].c = m[11] + m[8 + i];
            planes_[i].d = m[15] + m[12 + i];
        }
        // near / far
        planes_[4].a = m[3] + m[2]; planes_[4].b = m[7] + m[6];
        planes_[4].c = m[11] + m[10]; planes_[4].d = m[15] + m[14];
        planes_[5].a = m[3] - m[2]; planes_[5].b = m[7] - m[6];
        planes_[5].c = m[11] - m[10]; planes_[5].d = m[15] - m[14];

        for (Plane& p : planes_) {
            const float len = std::sqrt(p.a * p.a + p.b * p.b + p.c * p.c);
            if (len > 1e-8f) { p.a /= len; p.b /= len; p.c /= len; p.d /= len; }
        }
    }

    bool sphere_visible(const Vec3& center, float radius) const {
        for (const Plane& p : planes_) {
            if (p.distance(center) < -radius) return false;
        }
        return true;
    }

private:
    Plane planes_[6];
};

} // namespace shadow
