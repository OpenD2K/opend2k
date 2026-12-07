#include "platform/gamepad_logic.hpp"

#include <algorithm>
#include <cmath>

namespace d2k::platform::pad {

void shapeStick(float rawX, float rawY, float& x, float& y) {
    const float m = std::sqrt(rawX * rawX + rawY * rawY);
    if (m <= kDeadZone) {
        x = y = 0;
        return;
    }
    const float k = std::min(1.0f, (m - kDeadZone) / (1.0f - kDeadZone)) / m;
    x = rawX * k;
    y = rawY * k;
}

float cursorSpeed(float deflection, double heldSecs, float viewW) {
    const float d = std::clamp(deflection, 0.0f, 1.0f);
    if (d <= 0) return 0;
    const float base = 0.6f * std::max(320.0f, viewW);  // px / s at full tilt
    const float response = 0.25f * d + 0.75f * d * d * d;  // fine aiming near the centre
    const float ramp = 1.0f + 0.6f * float(std::clamp((heldSecs - 0.25) / 0.75, 0.0, 1.0));
    return base * response * ramp;
}

int pickNeighbour(std::span<const Rect> rects, int from, int dir) {
    if (from < 0 || from >= int(rects.size())) return rects.empty() ? -1 : 0;
    const Rect& a = rects[std::size_t(from)];
    const float ax = a.x + a.w / 2, ay = a.y + a.h / 2;
    const float tol = 2.0f;
    int best = -1;
    float bestCost = 1e30f;
    for (int i = 0; i < int(rects.size()); ++i) {
        if (i == from) continue;
        const Rect& b = rects[std::size_t(i)];
        const float dx = b.x + b.w / 2 - ax, dy = b.y + b.h / 2 - ay;
        float along = 0, side = 0;
        switch (dir) {
        case 0: along = -dy; side = dx; break;
        case 1: along = dx; side = dy; break;
        case 2: along = dy; side = dx; break;
        default: along = -dx; side = dy; break;
        }
        if (along <= tol) continue;
        const float cost = along + 2.0f * std::abs(side);
        if (cost < bestCost) {
            bestCost = cost;
            best = i;
        }
    }
    return best;
}

int ringSlice(float x, float y, int slices) {
    if (slices <= 0 || x * x + y * y < 0.25f) return -1;
    // 0 = up (y negative), clockwise.
    float a = std::atan2(x, -y);  // -pi..pi, 0 up, positive to the right
    if (a < 0) a += 6.2831853f;
    const float step = 6.2831853f / float(slices);
    return int(std::floor((a + step / 2) / step)) % slices;
}

void ButtonTimer::press(double t) {
    down_ = true;
    held_ = false;
    downAt_ = t;
}

ButtonTimer::Event ButtonTimer::release(double t) {
    if (!down_) return None;
    down_ = false;
    if (held_) return None;
    if (t - lastTapAt_ <= kDoubleTapSecs) {
        lastTapAt_ = -1e9;
        return DoubleTap;
    }
    lastTapAt_ = t;
    return Tap;
}

ButtonTimer::Event ButtonTimer::poll(double t, double holdSecs) {
    if (down_ && !held_ && t - downAt_ >= holdSecs) {
        held_ = true;
        lastTapAt_ = -1e9;
        return Hold;
    }
    return None;
}

int DirRepeat::update(float x, float y, double t) {
    int d = -1;
    if (std::max(std::abs(x), std::abs(y)) >= 0.5f) d = std::abs(x) > std::abs(y) ? (x > 0 ? 1 : 3) : (y > 0 ? 2 : 0);
    if (d < 0) {
        dir_ = -1;
        return -1;
    }
    if (d != dir_) {
        dir_ = d;
        next_ = t + 0.35;
        return d;
    }
    if (t >= next_) {
        next_ = t + 0.12;
        return d;
    }
    return -1;
}

}  // namespace d2k::platform::pad
