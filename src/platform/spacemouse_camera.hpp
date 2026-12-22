#pragma once

#include "platform/spacemouse_axes.hpp"
#include "render/camera_smooth.hpp"

#include <algorithm>
#include <cmath>

namespace d2k::platform {

// Per-frame travel. Pan is in seconds at the player's scroll rate along the
// screen axes. Angles are in radians, with the same signs as the camera keys.
struct SpaceMouseStep {
    float right = 0, down = 0, zoomFactor = 1, yaw = 0, tilt = 0;
    bool moving() const { return right != 0 || down != 0 || zoomFactor != 1 || yaw != 0 || tilt != 0; }
};

class SpaceMouseCamera {
public:
    // Drop the velocities too when the window loses focus or a menu opens.
    // They are independent of the keyboard / pointer's CameraSmoother.
    void input(bool active, SpaceMouseAxes axes) {
        if (!active) {
            *this = {};
            return;
        }
        axes_ = axes;
    }

    SpaceMouseStep step(double seconds, int speedPercent, bool invertZoom, bool smooth) {
        // Never replay a long stall as a large camera movement.
        const float dt = std::clamp(float(seconds), 0.f, 0.05f);
        const float speed = float(speedPercent) * 0.01f;
        auto travel = [&](render::EasedRate& rate, float axis) {
            if (!smooth) {
                rate.v = 0;
                return axis * dt * speed;
            }
            if (axis == 0 && rate.v == 0) return 0.f;
            // EasedRate settles at 0.5 units/s. Use milli-units so that
            // small deflections and releases retain sub-percent precision.
            return rate.step(axis * 1000.f, dt, 0.035f) * 0.001f * speed;
        };
        const float extent = std::max(1.f, std::hypot(axes_.panRight, axes_.panDown));
        SpaceMouseStep d;
        d.right = travel(x_, axes_.panRight / extent);
        d.down = travel(y_, axes_.panDown / extent);
        const float zoom = travel(zoom_, axes_.zoomIn);
        if (zoom != 0) d.zoomFactor = std::exp(zoom * (invertZoom ? -1.6f : 1.6f));
        d.yaw = travel(yaw_, axes_.yawRight) * 1.6f;
        d.tilt = travel(tilt_, axes_.tiltUp) * -0.8f;
        return d;
    }

private:
    SpaceMouseAxes axes_;
    render::EasedRate x_, y_, zoom_, yaw_, tilt_;
};

}  // namespace d2k::platform
