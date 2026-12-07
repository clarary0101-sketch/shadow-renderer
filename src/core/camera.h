#pragma once

#include "core/math.h"

namespace shadow {

class Camera {
public:
    Vec3 position{0, 40, 0};
    float yaw = 0.f;   // radians around Y
    float pitch = -0.4f; // radians, negative looks down

    Mat4 view() const;
    Mat4 projection(float aspect) const;

    // Forward direction (normalized).
    Vec3 forward() const;
};

} // namespace shadow
