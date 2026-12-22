#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>

namespace d2k::platform {

// Signed velocities in [-1, 1] after the controller's neutral zone.
struct SpaceMouseAxes {
    float panRight = 0.f;
    float panDown = 0.f;
    float zoomIn = 0.f;
    float yawRight = 0.f;
    float tiltUp = 0.f;
};

namespace spacemouse {

// 3Dconnexion HID: X right, Y towards the player, Z down. Rz is twist,
// Rx is pitch. The RTS camera keeps the horizon level and ignores Ry.
class Motion {
public:
    void report(std::span<const std::uint8_t> bytes, std::uint32_t ms) {
        if (bytes.size() < 7) return;
        if (bytes[0] == 1) {
            axes_.panRight = axis(bytes, 1);
            axes_.panDown = axis(bytes, 3);
            axes_.zoomIn = axis(bytes, 5);
            translationMs_ = ms;
            // Wireless receivers and newer wired models combine both triples.
            if (bytes.size() >= 13) rotation(bytes.subspan(7), ms);
        } else if (bytes[0] == 2) {
            rotation(bytes.subspan(1), ms);
        }
    }

    SpaceMouseAxes sample(std::uint32_t ms) {
        // A sleeping receiver may never send the final zero. Expire the two
        // triples independently for devices that use split reports.
        constexpr unsigned timeoutMs = 100;
        if (ms - translationMs_ >= timeoutMs) axes_.panRight = axes_.panDown = axes_.zoomIn = 0.f;
        if (ms - rotationMs_ >= timeoutMs) axes_.yawRight = axes_.tiltUp = 0.f;
        return axes_;
    }

private:
    static float axis(std::span<const std::uint8_t> bytes, std::size_t offset) {
        // Little-endian signed 16-bit, potentially unaligned after the report ID.
        const auto raw = static_cast<std::int16_t>(bytes[offset] | (bytes[offset + 1] << 8));
        constexpr float dead = 20.f, full = 350.f;
        const float u = std::clamp((std::abs(static_cast<float>(raw)) - dead) / (full - dead), 0.f, 1.f);
        // Light movements give fine control. Smoothing runs in the camera once per frame.
        return std::copysign(u * (0.45f + 0.55f * u), static_cast<float>(raw));
    }

    void rotation(std::span<const std::uint8_t> bytes, std::uint32_t ms) {
        // The cap's positive Rx is opposite to the game's TiltUp action.
        axes_.tiltUp = -axis(bytes, 0);
        axes_.yawRight = axis(bytes, 4);
        rotationMs_ = ms;
    }

    SpaceMouseAxes axes_;
    std::uint32_t translationMs_ = 0, rotationMs_ = 0;
};

}  // namespace spacemouse

}  // namespace d2k::platform
