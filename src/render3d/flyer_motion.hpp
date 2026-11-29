#pragma once
// Flyers that feel airborne (docs/3d-mode.md "Flyer motion"; ROADMAP 0.0.4): render-only body motion of the 3D
// flyer models (carryall, ornithopter, frigate) in the Reimagined look with "Vehicle animation: Modern". The
// original turns a flyer one of 32 facing slots per tick, flies it at one height and never tilts it; this reads
// only the drawn (interpolated) position, the drawn height and the eased facing, so the simulation never sees it:
//  - bank: roll from the eased yaw rate, scaled in by the flying speed (a carryall turning on the spot over its
//    cargo hardly banks), clamped to kMaxRoll (frigate kMaxRollFrigate), through a critically damped spring;
//  - pitch: nose down while speeding up, nose up while braking (the along-track acceleration) and while coming
//    down to land / pick up (descent rate), clamped to kMaxPitch;
//  - hover: while a flyer holds position (slow: waiting, hanging over a pickup or a drop with its cargo) a slow
//    time-based sway (roll / pitch) and a bob of a pixel or so. Never terrain-based (the owner's report: no bobbing
//    at every hill): the cruising height stays render3d/flight.hpp's one level.
// Everything fades out over the last kGroundFade px above the sim's touch-down height (10 px), so a carryall
// still lands on its cell / on its cargo's roof exactly where the 2D game puts it.
// Pure (no GPU, no world): stepped per drawn frame by ModelRenderer, tested by game_test.

#include <algorithm>
#include <cmath>

namespace d2k::render3d {

struct FlyerMotion {
    static constexpr float kMaxRoll = 0.40f;         // rad (~23 degrees)
    static constexpr float kMaxRollFrigate = 0.21f;  // rad (~12 degrees): the big freighter leans less
    static constexpr float kBankPerYawRate = 0.13f;  // rad of roll per rad/s of turn
    static constexpr float kBankSpeed = 40.0f;       // px/s: the bank is fully in from this speed up
    static constexpr float kRollOmega = 7.0f;        // rad/s: the roll spring (critically damped, ~0.5 s)
    static constexpr float kMaxPitch = 0.12f;        // rad (~7 degrees)
    static constexpr float kPitchPerAccel = 0.00045f;  // rad per px/s^2 (a carryall braking at ~270 px/s^2: ~7 deg)
    static constexpr float kLandPitch = 0.07f;       // rad: nose up while descending at kLandRate or more
    static constexpr float kLandRate = 18.0f;        // px/s of descent
    static constexpr float kPitchOmega = 5.0f;       // rad/s: the pitch spring
    static constexpr float kHoverSlow = 10.0f, kHoverFast = 32.0f;  // px/s: full hover below / none above
    static constexpr float kHoverTau = 0.6f;         // s: the hover weight eases in / out
    static constexpr float kBob = 1.3f;              // px: hover bob amplitude
    static constexpr float kBobHz = 0.38f;           // a bob every ~2.6 s
    static constexpr float kSwayRoll = 0.045f;       // rad (~2.6 degrees)
    static constexpr float kSwayPitch = 0.03f;       // rad (~1.7 degrees)
    static constexpr float kDrift = 1.0f;            // px: hover drift sideways
    static constexpr float kGroundFade = 25.0f;      // px above the touch-down height (10 px)

    struct Input {
        float x = 0, y = 0;   // drawn position (world px)
        float alt = 0;        // drawn sim altitude (px; 10 = touched down)
        float yaw = 0;        // drawn (eased) facing, radians, clockwise from north
        bool frigate = false;
    };
    struct Pose {
        float roll = 0;   // rad, + = right side down (as VehicleMotion::Pose)
        float pitch = 0;  // rad, + = nose up
        float bob = 0;    // px up
        float drift = 0;  // px to the right of the heading
    };

    // State (one per drawn flyer).
    bool primed = false;
    float x = 0, y = 0, alt = 0, yaw = 0;
    float vx = 0, vy = 0, speed = 0, accel = 0, vz = 0, yawRate = 0;
    float roll = 0, rollV = 0, pitch = 0, pitchV = 0, hover = 0;
    float phase = 0;  // per-unit phase (radians) so neighbours do not sway in step

    static float smooth01(float t) {
        t = std::clamp(t, 0.0f, 1.0f);
        return t * t * (3 - 2 * t);
    }
    // How much of the motion shows at sim altitude `alt` (0 on the ground .. 1 from 35 px up).
    static float groundFade(float alt) { return smooth01((alt - 10.0f) / kGroundFade); }

    void reset(const Input& in, float unitPhase) {
        *this = FlyerMotion{};
        primed = true;
        x = in.x, y = in.y, alt = in.alt, yaw = in.yaw;
        phase = unitPhase;
    }
    // One drawn frame: dt = seconds since the last one (0 = paused: everything holds).
    void step(const Input& in, float dt) {
        if (!primed) reset(in, phase);
        if (dt <= 0) return;
        dt = std::min(dt, 0.1f);
        const float k = [&](float tau) { return 1.0f - std::exp(-dt / tau); }(0.12f);
        // Velocity / speed / along-track acceleration / climb rate, low-passed (the drawn position can still step
        // per tick without Smooth motion).
        const float rvx = (in.x - x) / dt, rvy = (in.y - y) / dt;
        if (std::abs(in.x - x) > 96 || std::abs(in.y - y) > 96) {  // a jump (a new unit in the slot): start over
            reset(in, phase);
            return;
        }
        vx += (rvx - vx) * k;
        vy += (rvy - vy) * k;
        const float sp = std::hypot(vx, vy);
        const float ka = 1.0f - std::exp(-dt / 0.2f);
        accel += ((sp - speed) / dt - accel) * ka;
        speed = sp;
        vz += ((in.alt - alt) / dt - vz) * ka;
        float dy = std::remainder(in.yaw - yaw, 6.2831853f);
        yawRate += (dy / dt - yawRate) * (1.0f - std::exp(-dt / 0.1f));
        x = in.x, y = in.y, alt = in.alt, yaw = in.yaw;
        // Targets.
        const float maxRoll = in.frigate ? kMaxRollFrigate : kMaxRoll;
        const float bankIn = smooth01(speed / kBankSpeed);
        const float rollT = std::clamp(yawRate * kBankPerYawRate * bankIn, -maxRoll, maxRoll);
        const float land = std::clamp(-vz / kLandRate, 0.0f, 1.0f) * kLandPitch;
        const float pitchT = std::clamp(-accel * kPitchPerAccel + land, -kMaxPitch, kMaxPitch);
        const float hoverT = 1.0f - smooth01((speed - kHoverSlow) / (kHoverFast - kHoverSlow));
        hover += (hoverT - hover) * (1.0f - std::exp(-dt / kHoverTau));
        // Critically damped springs (semi-implicit Euler, sub-stepped for large dt).
        auto spring = [](float& p, float& v, float target, float w, float h) {
            const int n = std::max(1, int(std::ceil(h / 0.008f)));
            const float s = h / float(n);
            for (int i = 0; i < n; ++i) {
                v += (w * w * (target - p) - 2 * w * v) * s;
                p += v * s;
            }
        };
        spring(roll, rollV, rollT, kRollOmega, dt);
        spring(pitch, pitchV, pitchT, kPitchOmega, dt);
    }
    // The drawn pose at clock `t` (seconds, the same clock step() runs on).
    Pose pose(float t) const {
        Pose p;
        const float g = groundFade(alt);
        const float h = hover * g;
        constexpr float kTau = 6.2831853f;
        p.roll = std::clamp(roll * g, -kMaxRoll, kMaxRoll) + h * kSwayRoll * std::sin(kTau * 0.27f * t + 1.7f * phase);
        p.pitch = std::clamp(pitch * g, -kMaxPitch, kMaxPitch) + h * kSwayPitch * std::sin(kTau * 0.33f * t + 0.6f * phase + 1.0f);
        p.bob = h * kBob * std::sin(kTau * kBobHz * t + phase);
        p.drift = h * kDrift * std::sin(kTau * 0.21f * t + 2.3f * phase);
        return p;
    }
};

// Ornithopter wing beat (docs/3d-models.md "Wing beat"): a continuous dragonfly beat at kWingHz (per unit a
// little faster / slower), render time; the phase 0..1 of unit `index` at clock t.
struct WingBeat {
    static constexpr float kWingHz = 13.0f;   // beats per second
    static constexpr int kPhases = 16;        // blended wing poses per beat (built at load)
    static constexpr float kGhostAlpha = 0.22f;  // the faint wings at the stroke extremes
    static float phase(float t, int index) {
        const float hz = kWingHz * (1.0f + 0.05f * (float((index * 37) % 11) / 5.0f - 1.0f));  // +-5 %
        const float p0 = std::fmod(float(index) * 0.618034f, 1.0f);
        const float v = t * hz + p0;
        return v - std::floor(v);
    }
    // Wing position of phase k of kPhases: -1 = row 0's stroke end, 0 = level (row 1), +1 = row 2's.
    static float position(int k) { return std::sin(6.2831853f * float(k) / float(kPhases)); }
};

}  // namespace d2k::render3d
