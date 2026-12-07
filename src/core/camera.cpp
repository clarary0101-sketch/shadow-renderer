#include "core/camera.h"

#include <cmath>

namespace shadow {

Vec3 Camera::forward() const {
    return {std::cos(pitch) * std::sin(yaw),
            std::sin(pitch),
            -std::cos(pitch) * std::cos(yaw)};
}

Mat4 Camera::view() const {
    const Vec3 f = forward();
    const Vec3 center = position + f;
    return Mat4::look_at(position, center, {0, 1, 0});
}

Mat4 Camera::projection(float aspect) const {
    return Mat4::perspective(70.0f * 3.14159265f / 180.0f, aspect, 0.1f, 512.0f);
}

} // namespace shadow
