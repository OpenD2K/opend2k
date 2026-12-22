#include "render3d/infantry_motion.hpp"

#include "render3d/model_anim.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace d2k::render3d {
namespace {

float smooth(float a, float b, float v) {
    const float t = std::clamp((v - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3 - 2 * t);
}

float cycle(float t) { return t - std::floor(t); }

float glanceAt(float rest) {
    return 0.26f * (smooth(0.16f, 0.19f, rest) - smooth(0.28f, 0.33f, rest)) -
           0.20f * (smooth(0.77f, 0.81f, rest) - smooth(0.85f, 0.89f, rest));
}

Vec3 turn(Vec3 p, float yaw) {
    const float c = std::cos(yaw), s = std::sin(yaw);
    return {p.x * c - p.z * s, p.y, p.x * s + p.z * c};
}

Vec3 point(const Mat4& m, Vec3 p) {
    const Vec4 v = m * Vec4{p.x, p.y, p.z, 1};
    return {v.x, v.y, v.z};
}

Mat4 rigid(Vec3 from, Vec3 to, const float q[4]) {
    const float zero[3]{}, one[3]{1, 1, 1};
    Mat4 m;
    mat4FromTrs(zero, q, one, m.m);
    const Vec3 delta = to - point(m, from);
    m.m[12] = delta.x;
    m.m[13] = delta.y;
    m.m[14] = delta.z;
    return m;
}

// Move the joint from 'from' to 'to' and rotate its frame (yaw, pitch and roll in radians).
Mat4 joint(Vec3 from, Vec3 to, float yaw, float pitch, float roll = 0) {
    const float x = pitch * 0.5f, y = -yaw * 0.5f, z = roll * 0.5f;
    const float cx = std::cos(x), cy = std::cos(y), cz = std::cos(z);
    const float sx = std::sin(x), sy = std::sin(y), sz = std::sin(z);
    const float q[4] = {cy * sx * cz + sy * cx * sz, sy * cx * cz - cy * sx * sz,
                        cy * cx * sz - sy * sx * cz, cy * cx * cz + sy * sx * sz};
    return rigid(from, to, q);
}

// A resting boot rolls onto its inner edge. Untwist it as the leg
// gathers under the body. The last rotation about vertical preserves height.
Mat4 lowBoot(Vec3 from, Vec3 to, float side, float yaw, float rest) {
    return joint(from, to, yaw, -0.5f * kPi) * joint(from, from, side * .74f * rest, -.36f * rest);
}

// The shortest rotation taking the bind segment a..b onto the solved segment c..d. The knee
// bends forwards, so neither segment ever has to turn through 180 degrees.
Mat4 segment(Vec3 a, Vec3 b, Vec3 c, Vec3 d) {
    const Vec3 u = normalize(b - a), v = normalize(d - c);
    const float w = std::sqrt(std::max(0.0001f, 0.5f + 0.5f * dot(u, v)));
    const Vec3 axis = cross(u, v) * (0.5f / w);
    const float q[4]{axis.x, axis.y, axis.z, w};
    return rigid(a, c, q);
}

// The knee lies on a circle about the hip-to-ankle axis. Bend towards the pole.
// Near the ground use the outward intersection with the knee's clearance plane.
Vec3 solveKnee(Vec3 hip, Vec3 ankle, float upper, float lower, Vec3 pole, float side, float floor = -1) {
    const Vec3 d = ankle - hip;
    const float r = length(d);
    const Vec3 dir = normalize(d);
    const float along = (upper * upper - lower * lower + r * r) / std::max(0.001f, 2 * r);
    const Vec3 centre = hip + dir * along;
    const float radius = std::sqrt(std::max(0.0f, upper * upper - along * along));
    const Vec3 bent = centre + normalize(pole - dir * dot(dir, pole)) * radius;
    if (floor < 0 || bent.y >= floor || std::abs(dir.y) > 0.9999f) return bent;
    const Vec3 out = normalize(Vec3{dir.z, 0, -dir.x});
    const Vec3 up = cross(dir, out);
    const float dy = std::clamp((floor - centre.y) / up.y, -radius, radius);
    return centre + up * dy + out * (side * std::sqrt(std::max(0.0f, radius * radius - dy * dy)));
}

// In a deep crouch the hip and ankle can be nearly level. Projecting
// a fixed forward vector then flips the knee around as the ankle
// passes the hip. Carry forward and outward around with the leg.
Vec3 kneeGuide(Vec3 d, float side, float leg, float tuck) {
    const Vec3 front{side * .11f, 0, -1};
    if (tuck <= 0) return front;
    // Swing from down to d by the shortest rotation.
    const Vec3 dir = normalize(d);
    const Vec3 v = (dir - Vec3{0, 1, 0}) * (1.f / std::max(.001f, 1 - dir.y));
    const Vec3 forward = Vec3{0, 0, -1} + v * dir.z;
    const Vec3 out = (Vec3{1, 0, 0} - v * dir.x) * side;
    const float spread = .11f + .2f * tuck;
    const float fold = smooth(.025f, .52f, tuck);
    const float angle = spread + (1.41f - spread) * fold * smooth(-.11f, .36f, d.z / leg);
    const float w = smooth(0, .28f, tuck);
    return front * (1 - w) + (forward * std::cos(angle) + out * std::sin(angle)) * w;
}

// A blend can put a shared prop just out of reach, particularly between a
// kneel and a crawl on a slope. Each wrist permits translations inside a
// sphere centred on shoulder - wrist. Find the smallest correction that
// works for both, preserving the prop's rotation and the distance between hands.
Vec3 fitReach(const Vec3 offset[2], const float reach[2]) {
    const float d[] = {length(offset[0]), length(offset[1])};
    if (d[0] <= reach[0] && d[1] <= reach[1]) return {};
    for (int i = 0; i < 2; ++i) {
        if (d[i] <= reach[i]) continue;
        const Vec3 v = offset[i] * (1 - reach[i] / d[i]);
        if (length(v - offset[1 - i]) <= reach[1 - i]) return v;
    }
    // Both arms are at full reach. Choose the point on the intersection
    // circle nearest zero, using the same two-length solve as the limbs.
    return solveKnee(offset[0], offset[1], reach[0], reach[1], Vec3{} - offset[0], 1);
}

// A straight step covers a little over one leg length in contact with the ground. At a run
// the stride lengthens while contact stays about the same distance (a short flight phase).
constexpr float kTrack = 0.115f;
float lead(float run) { return 0.46f - 0.10f * run; }
float ease(float x) { return x * x * x * (10 + x * (6 * x - 15)); }
float sideOf(int i) { return i == 0 ? -1.0f : 1.0f; }

}  // namespace

float InfantryRig::underLintel(float height, float scale) const {
    if (height <= 0 || scale <= 0 || leg_ <= 0) return 0;
    return std::max(0.f, (crown_ - height / scale) / leg_ + .03f);
}

float InfantryMotion::lowering() const {
    return duck_ * (1 - smooth(0, 1, release_));
}

void InfantryMotion::step(const Input& in, float leg) {
    const float L = leg * in.scale;
    const Vec3 at{in.x, 0, in.z};
    const float priorYaw = yaw_;
    const Vec3 delta = at - Vec3{last_.x, 0, last_.z};
    const float dist = length(delta);
    const float dt = float(in.time - last_.time);
    const bool reset = !valid_ || in.key != last_.key || in.scale != last_.scale || dt < 0 || dt > 0.5f || dist > 2 * L;
    if (!reset && dt == 0) {
        blend_ = remaining_ > 0 ? 0.0f : 1.0f;
        return;
    }
    if (reset) {
        valid_ = true;
        previous_.clear();
        rotorTime_ = in.time;
        rotorPhase_ = rotorSpeed_ = 0;
        remaining_ = plantTransition_ = 0;
        blend_ = 1;
        const std::uint32_t h = (in.key ^ (in.key >> 16)) * 2654435761u;
        seed_ = float(h >> 16) / 65536.0f;
        breath_ = crawl_ = seed_;
        gather_ = in.action == 5 && in.crawlScale > 0 ? 1.f : 0.f;
        rest_ = cycle(7.13f * seed_);
        blinks_ = cycle(3.21f * seed_);
        phase_ = in.walking ? seed_ : (seed_ < 0.5f ? 0.2f : 0.7f);
        yaw_ = in.yaw;
        turn_ = run_ = pace_ = yawRate_ = 0;
        weight_ = in.walking ? 1.0f : 0.0f;
    } else {
        // Use the display rate as well as game time: GameSpeed 100 runs three times as
        // many ticks per second. A brief transition should still span several draws.
        const float seconds = in.frameDt > 0 ? in.frameDt : dt;
        // Turning during a crawl uses the prone map row for several ticks. Both
        // now share one pose and registration, so the turn needs no second blend.
        const bool stayLow = in.crawlScale > 0 && last_.crawlScale > 0;
        if (in.action != last_.action && stayLow && (in.action == 6 || last_.action == 6)) {
            // Let the shoulders settle while the hips stay on the ground.
            // A drop already in progress needs to finish planting the boots.
            if (remaining_ <= 0 || !plantTransition_) {
                plantTransition_ = 0;
                remaining_ = in.action == 6 ? .14f : .2f;
            }
        } else if (in.action != last_.action && !stayLow) {
            const bool falling = in.action >= 9 && in.action <= 13;
            plantTransition_ = 0;
            if (in.crawlScale > 0 && last_.action <= 2) plantTransition_ = 0.36f;
            if (last_.crawlScale > 0 && in.action <= 2) plantTransition_ = 0.4f;
            if (!falling && !plantTransition_ && (in.actionFrame >= 0 || last_.actionFrame >= 0)) {
                if (in.action == 8 || last_.action == 8) plantTransition_ = .35f;
                else plantTransition_ = in.actionFrame >= 0 ? .208f : .308f;
            }
            remaining_ = plantTransition_ > 0 ? plantTransition_ : (falling ? 0.125f : 0.18f);
            // A directionless clip can face straight back along the old path. Align the frames
            // in transition() instead of spinning a prone figure about its centre.
            if (falling) yaw_ = in.yaw;
            // Collapsed geometry and the flattening under a passing vehicle must be immediate.
            if (in.action == 11 || in.action == 13) remaining_ = 0;
        }
        const float elapsed = std::min(dt, 1.5f * seconds);
        blend_ = remaining_ <= elapsed ? 1 : elapsed / remaining_;
        if (plantTransition_ > 0 && remaining_ > elapsed) {
            // Incremental weight for a smooth step over the whole transition.
            blend_ = 1 - smooth(0, plantTransition_, remaining_ - elapsed) / smooth(0, plantTransition_, remaining_);
        }
        remaining_ = std::max(0.0f, remaining_ - elapsed);
        // Smooth camera easing still has a little travel in the old direction
        // on the first frame after a stop. Follow the new facing until it clears.
        const float pace = dist / (seconds * L);
        const bool travelling = in.walking || (in.crawlScale > 0 && in.action == 5);
        const bool continuing = in.action == last_.action && in.walking == last_.walking;
        float target = travelling && continuing && pace > 0.2f ? std::atan2(delta.x, -delta.z) : in.yaw;
        if (in.moveTurn && travelling) {
            // In a reversal the first movement is already along the new route.
            // Look a little way into the bend, following the game's turn direction.
            const float lead = std::remainder(target - in.yaw, 2 * kPi);
            target = in.yaw + std::clamp(lead, -0.41f, 0.41f);
        }
        const float angle = std::remainder(target - yaw_, 2 * kPi);
        // At Speed 100 the game clock advances three times as fast as the
        // display clock. Ease into and out of a running turn in display time.
        // Keep the same response when interrupted by a stop. Aiming and
        // special actions still follow their authored clip headings.
        const bool steering = in.moveTurn && (in.action == 0 || in.crawlScale > 0);
        const float turnDt = steering ? std::min(dt, seconds) : in.crawlScale > 0 ? elapsed : dt;
        float rotation;
        if (steering) {
            // Critically damped heading. Limit the rate on an abrupt reversal
            // so the inside foot has time to open before the hips follow.
            constexpr float omega = 22, maxRate = 12;
            const float falloff = std::exp(-omega * turnDt);
            const float c = (yawRate_ - omega * angle) * turnDt;
            rotation = std::clamp(angle + (c - angle) * falloff, -maxRate * turnDt, maxRate * turnDt);
            yawRate_ = std::clamp((yawRate_ - omega * c) * falloff, -maxRate, maxRate);
        } else {
            yawRate_ = 0;
            rotation = angle * (1 - std::exp(-turnDt / 0.065f));
        }
        yaw_ = std::remainder(yaw_ + rotation, 2 * kPi);
        turn_ += (std::clamp(angle, -0.75f, 0.75f) - turn_) * (1 - std::exp(-(steering ? turnDt : dt) / 0.08f));
        const float moving = smooth(0.01f, 0.35f, pace);
        // Catch an accelerating unit promptly, but do not shorten a stride mid-flight
        // because of a single slow frame or the end of a path segment.
        const float speed = std::min(pace, 24.0f);
        pace_ = std::max(0.9f * speed, pace_ + (speed - pace_) * (1 - std::exp(-seconds / 0.1f)));
        run_ += (smooth(2.4f, 5.3f, pace) - run_) * (1 - std::exp(-seconds / 0.14f));
        weight_ += (moving - weight_) * (1 - std::exp(-elapsed / (moving > weight_ ? 0.066f : 0.075f)));
        if (weight_ > 0.998f) weight_ = 1;
        if (weight_ < 0.002f) {
            weight_ = 0;
            phase_ = seed_ < 0.5f ? 0.2f : 0.7f;
        }
        if (in.crawlScale <= 0) gather_ = 0;
        if (in.crawlScale > 0 && in.action == 5) {
            gather_ = std::min(1.0f, gather_ + dist / (L * std::max(.25f, in.crawlScale) * .75f));
            const float stride = std::max(in.crawlScale * 1.03f, 0.52f * pace_);
            crawl_ = cycle(crawl_ + dist / (L * stride * (0.965f + 0.07f * seed_)));
        }
        rest_ = cycle(rest_ + seconds * (0.092f + 0.023f * seed_));
        breath_ = cycle(breath_ + seconds * (0.22f + 0.045f * seed_));
        blinks_ = cycle(blinks_ + seconds / (16.7f + 2.8f * seed_));
    }
    // The arch is a property of the drawn building. Ease the spine back
    // to full height after the last covered step, even if a unit stops
    // just outside. The early return above holds this on pause.
    if (reset || in.duck > 0 || in.halfWidth > 0) {
        duck_ = in.duck;
        halfWidth_ = in.halfWidth;
        release_ = 0;
    } else if (duck_ > 0 || halfWidth_ > 0) {
        const float elapsed = in.frameDt > 0 ? std::min(dt, 1.65f * in.frameDt) : dt;
        release_ += elapsed / 0.38f;
        if (release_ >= 1) duck_ = halfWidth_ = 0;
    }
    const float arc = in.moveTurn && !reset ? std::remainder(yaw_ - priorYaw, 2 * kPi) : 0;
    feet(in, L, delta, arc, in.frameDt > 0 ? std::min(dt, 1.8f * in.frameDt) : dt, reset);
    last_ = in;
    // blend_ is the fraction of the remaining transition consumed on this
    // draw. Keep the cumulative amount so a paused redraw is identical.
    expression_ += ((locomotion() ? 1.0f : 0.0f) - expression_) * blend_;
}

// Track both contact points in world space. A stopped soldier can finish a step or turn
// on the spot without dragging the supporting foot round with the body.
void InfantryMotion::feet(const Input& in, float L, Vec3 delta, float turnAngle, float dt, bool reset) {
    const Vec3 at{in.x, 0, in.z};
    if (reset || !in.walking || !in.moveTurn) plantLead_ = 0;
    else {
        // Put the next foot down on the new line of travel. If it lands in
        // front of the old facing, the hips will rotate over it and drag it sideways.
        const float towards = length(delta) > 0 ? std::atan2(delta.x, -delta.z) : in.yaw;
        const float lead = std::clamp(std::remainder(towards - yaw_, 2 * kPi), -1.66f, 1.66f);
        plantLead_ += (lead - plantLead_) * (1 - std::exp(-dt / 0.042f));
    }
    // A low ceiling brings the feet under the chest. Shorten both
    // phases of the next step so its supporting foot can still stay
    // planted, and the rear knee can fold forwards inside the arch.
    const float low = smooth(.04f, .52f, lowering());
    const float track = kTrack + .034f * low;
    const float strideScale = 1 - .5f * low;
    const float under = .211f * low;
    const float reachZ = lead(run_) * strideScale + under;
    const float trailZ = .645f * strideScale - under;
    const float stagger = (seed_ < 0.5f ? 1 : -1) * (0.05f + 0.034f * seed_);
    auto stance = [&](int i) {
        return at + turn({sideOf(i) * .16f * L, 0, (sideOf(i) * stagger - under) * L}, yaw_);
    };
    if (reset || in.action != 0) {
        pivot_ = -1;
        for (int i = 0; i < 2; ++i) {
            auto& f = feet_[i];
            f = {};
            f.sole = f.plant = stance(i);
            f.yaw = f.plantYaw = yaw_ + 0.12f * sideOf(i);
        }
        if (!in.walking) return;
    }
    // At small display sizes the unit can cover nearly twenty leg lengths per second.
    // Lengthen the flight phase to hold the sprint around five footfalls a second.
    stride_ = std::max((1.92f + 1.1f * run_) * strideScale, 0.42f * pace_) * (0.955f + 0.09f * seed_);
    const float stride = stride_;
    if (!in.walking) {
        if (last_.walking) pivot_ = -1;
        if (pivot_ < 0) {
            float worst = 0.067f * L;
            for (int i = 0; i < 2; ++i) {
                auto& f = feet_[i];
                const float error = length(f.sole - stance(i)) + 2 * f.sole.y;
                if (error > worst) pivot_ = i, worst = error;
            }
            if (pivot_ >= 0) {
                auto& f = feet_[pivot_];
                f.plant = f.sole;
                f.plantYaw = f.yaw;
                pivotTime_ = 0;
            }
        }
        for (int i = 0; i < 2; ++i) {
            auto& f = feet_[i];
            if (i != pivot_) {
                f.sole.y = std::max(0.0f, f.sole.y - 2 * L * dt);
                continue;
            }
            pivotTime_ = std::min(1.0f, pivotTime_ + dt / 0.16f);
            const float k = smooth(0, 1, pivotTime_);
            f.transfer = k;
            f.landing = stance(i);
            f.sole = f.plant + (f.landing - f.plant) * k;
            f.sole.y += 0.24f * k * (1 - k) * L;
            f.yaw = f.plantYaw + std::remainder(yaw_ + 0.12f * sideOf(i) - f.plantYaw, 2 * kPi) * k;
            if (k == 1) pivot_ = -1;
        }
        // Keep the rear heel up until that foot can step in. Dropping it immediately
        // after a run forces the hips down and back up again as the knee locks.
        for (auto& f : feet_) {
            const float behind = turn(f.sole - at, -yaw_).z / L;
            const float roll = -0.74f * smooth(0.26f, 0.64f, behind);
            f.roll += (roll - f.roll) * (1 - std::exp(-dt / 0.04f));
        }
        return;
    }
    if (!reset && !last_.walking) {
        // Start on whichever foot is already forward. The first swing leaves its actual
        // standing position, so it travels less than a complete stride.
        // Open a moving turn with the inside foot. The outside foot bears the weight.
        const int support = pivot_ >= 0 ? 1 - pivot_ : std::abs(turnAngle) > 0.002f ? int(turnAngle < 0) : int(stagger < 0);
        const float z = turn(feet_[support].sole - (at - delta), -yaw_).z;
        const float t = std::clamp((reachZ + z / L) / stride, 0.1f, 0.32f);
        phase_ = t + 0.5f * float(support);
        for (int i = 0; i < 2; ++i) {
            auto& f = feet_[i];
            f.plant = f.sole;
            f.plantYaw = f.yaw;
            // The first push keeps its contact long enough for the other foot to
            // come through, even as the stride rapidly lengthens into a sprint.
            f.first = i == support ? -1 : t + 0.5f;
        }
        pivot_ = -1;
    }
    // Each foot also travels around the body. Include this arc in the stride
    // so the trailing foot lifts before a sharp turn carries the hips past it.
    const float advance = reset ? 0 : (length(delta) + 0.16f * L * std::abs(turnAngle)) / (stride * L);
    phase_ = cycle(phase_ + advance);
    const float contact = (reachZ + trailZ) / stride;
    for (int i = 0; i < 2; ++i) {
        auto& f = feet_[i];
        const float t = cycle(phase_ + 0.5f * float(i));
        const float heading = yaw_ + plantLead_ + 0.045f * sideOf(i);
        const float width = track + 0.045f * std::abs(plantLead_);
        const Vec3 reach{sideOf(i) * width * L, 0, -reachZ * L};
        const Vec3 landing = at + turn(reach, yaw_ + plantLead_);
        if (reset || t < advance) {
            // Recover contact within the frame rather than pinning the first sample after it.
            f.plant = landing - (reset ? turn({0, 0, -t * stride * L}, yaw_) : delta * (t / advance));
            f.plantYaw = heading;
            f.first = 0;
        }
        const float stanceTime = f.first < 0 ? std::max(0.39f, contact) : contact;
        const float start = std::max(f.first, stanceTime);
        const float swing = std::max(0.0f, (t - start) / (1 - start));
        // Express the toe-off to landing arc under the body. The next step can be
        // several leg lengths away at speed, while the leg itself has fixed reach.
        const float k = 0.6f * smooth(0, 1, swing) + 0.4f * ease(swing);
        f.transfer = k;
        const float rear = f.first > 0 ? 0.08f - under : trailZ;
        const float span = f.first > 0 ? 1.35f * strideScale : std::min(stride, 3.0f * strideScale);
        const float z = rear - (rear + reachZ) * swing + span * (swing - k);
        f.sole = f.plant;
        if (swing > 0) {
            // Ease out any difference from an ideal straight-line stride after
            // lifting the foot (e.g. at a bend), rather than dragging the planted foot.
            f.landing = landing + turn({0, 0, (t - 1) * stride * L}, yaw_ + plantLead_);
            const float trail = rear + stride * (t - start);
            const Vec3 path{sideOf(i) * track, 0, z};
            const Vec3 expected{path.x, 0, trail};
            const Vec3 offset = f.plant - (at + turn(expected * L, yaw_));
            const float transfer = in.moveTurn ? 0.42f + 0.16f * smooth(0.08f, 0.5f, std::abs(turn_)) : 0.42f;
            f.sole = at + turn(path * L, yaw_) + offset * (1 - smooth(0, transfer, swing));
            if (plantLead_ != 0) f.sole += (landing - (at + turn({path.x * L, 0, reach.z}, yaw_))) * k;
        }
        f.yaw = f.plantYaw + std::remainder(heading - f.plantYaw, 2 * kPi) * k;
        // Heel strike, full sole, peel off the toe. In recovery the knee folds first,
        // followed by the lower leg swinging through and opening out for the next contact.
        const float heel = 0.19f - 0.13f * run_;
        const float push = 0.71f + 0.29f * run_;
        const float land = ease(std::min(1.0f, t / (0.235f * stanceTime)));
        const float peel = f.first > 0 ? smooth(0, 0.46f, swing)
                                       : ease(std::clamp((t / stanceTime - 0.60f) / 0.55f, 0.0f, 1.0f));
        f.roll = weight_ * (heel * (1 - land + smooth(0.35f, 0.88f, swing)) -
                            push * (peel - smooth(0.17f, 0.78f, swing)));
        const float lift = f.first > 0 ? 0.75f * smooth(0, 0.42f, swing) : smooth(0, 0.29f, swing);
        f.sole.y += L * weight_ * (0.115f + 0.2f * run_) * lift * (1 - smooth(0.41f, 1, swing));
    }
}

bool InfantryRig::effectPoint(const InfantryMotion& motion, std::uint32_t key, Vec3& out) const {
    if (!hasTip_ || motion.previous_.empty() || motion.last_.key != key) return false;
    out = point(motion.previous_.front(), tip_);
    return true;
}

bool InfantryRig::load(const formats::Model3D& model) {
    low_.clear();
    braced_.clear();
    const auto& sk = model.skeleton;
    const int stand = sk.find("stand.SE"), walk = sk.find("walk.SE");
    if (!sk.skinned || stand < 0 || walk < 0) return false;
    auto find = [&](const std::string& name, int parent) {
        for (std::size_t i = 0; i < sk.nodes.size(); ++i)
            if (sk.nodes[i].name == name && (parent == -1 || sk.nodes[i].parent == parent)) return int(i);
        return -1;
    };
    const int root = find("root", -1);
    pelvis_ = find("pelvis", root);
    chest_ = find("chest", pelvis_);
    head_ = find("head", chest_);
    carry_ = find("rifle", root);
    light_ = find("flash", carry_);
    rotor_ = find("rotor", carry_);
    if (root < 0 || pelvis_ < 0 || chest_ < 0 || head_ < 0 || carry_ < 0) return false;
    std::vector<float> rest;
    restWorld(sk, rest);
    auto origin = [&](int n) {
        float m[16];
        mat4Mul(sk.place, &rest[std::size_t(n) * 16], m);
        return Vec3{m[12], m[13], m[14]};
    };
    links_.clear();
    if (rotor_ >= 0) {
        for (int i = 0; i < 16; ++i) {
            const int n = find("feed" + std::to_string(i / 10) + std::to_string(i % 10), root);
            if (n < 0) {
                links_.clear();
                break;
            }
            links_.push_back({n, origin(n)});
        }
    }
    // Optional child bones of the field heads. Older uniforms keep their exact
    // motion. Measure in the bind pose so each model's fitted head size works.
    face_ = {};
    auto child = [&](const char* name) { return find(name, head_); };
    const int left = child("eye.L"), right = child("eye.R");
    face_.upper = child("lid.upper");
    face_.lower = child("lid.lower");
    face_.brow = child("brow");
    face_.jaw = child("jaw");
    face_.upperLip = child("lip.upper");
    face_.lowerLip = child("lip.lower");
    if (left >= 0 && right >= 0 && face_.upper >= 0 && face_.lower >= 0 && face_.brow >= 0 &&
        face_.jaw >= 0 && face_.upperLip >= 0 && face_.lowerLip >= 0) {
        face_.eye[0] = left;
        face_.eye[1] = right;
        face_.centre[0] = origin(left);
        face_.centre[1] = origin(right);
        face_.hinge = origin(face_.jaw);
        face_.mm = length(face_.centre[1] - face_.centre[0]) / 64.56f;
    }
    if (light_ >= 0) lightPivot_ = origin(light_);
    hips_ = origin(pelvis_);
    waist_ = origin(chest_);
    neck_ = origin(head_);
    crown_ = neck_.y;
    for (const auto& v : model.body.tris)
        if (v.weight[0] && v.joint[0] == head_) crown_ = std::max(crown_, v.pos[1]);
    wrists_ = true;
    if (!(neck_.y > waist_.y && waist_.y > hips_.y)) return false;
    for (int i = 0; i < 2; ++i) {
        Limb& l = limbs_[i];
        const std::string suffix = i == 0 ? ".L" : ".R";
        l.thigh = find("thigh" + suffix, pelvis_);
        l.shin = find("shin" + suffix, l.thigh);
        l.foot = find("foot" + suffix, l.shin);
        l.arm = find("upper_arm" + suffix, chest_);
        l.forearm = find("forearm" + suffix, l.arm);
        if (l.thigh < 0 || l.shin < 0 || l.foot < 0 || l.arm < 0 || l.forearm < 0) return false;
        l.wrist = find("wrist" + suffix, l.forearm);
        if (l.wrist >= 0) {
            l.cuff = origin(l.wrist);
            l.armPivot = origin(l.forearm);
            l.sleeve = length(l.armPivot - origin(l.arm));
            l.fore = length(l.cuff - l.armPivot);
            if (!(l.sleeve > 0 && l.fore > 0)) wrists_ = false;
        } else {
            wrists_ = false;
        }
        l.hip = origin(l.thigh);
        l.knee = origin(l.shin);
        l.ankle = origin(l.foot);
        l.shoulder = origin(l.arm);
        l.upper = length(l.knee - l.hip);
        l.lower = length(l.ankle - l.knee);
        const float leg = l.upper + l.lower;
        if (!(l.hip.x * sideOf(i) > 0 && l.hip.y > l.knee.y && l.knee.y > l.ankle.y && l.ankle.y > 0 &&
              leg > 1 && l.upper > 0.35f * leg && l.lower > 0.35f * leg)) return false;
        if (i == 0) leg_ = leg;
        else if (std::abs(leg - leg_) > 0.01f * leg_) return false;
    }
    // A single, consistent carry as the unit changes direction. Keep the arms and their load
    // together. For free hands, start from the relaxed pose and swing each arm independently.
    freeArms_ = std::none_of(model.body.tris.begin(), model.body.tris.end(), [&](const auto& v) {
        return v.weight[0] && v.joint[0] == carry_;
    });
    // The light scale distinguishes the Trooper's one swell from the
    // alternating three cues. Read it once, without relying on unit IDs.
    pulseKey_ = -1;
    const int fire = sk.find("fire.SE");
    if (light_ >= 0 && fire >= 0) {
        for (const auto& channel : sk.animations[fire].channels) {
            if (channel.node != light_ || channel.path != 2 || channel.times.size() != 5) continue;
            const auto& v = channel.values;
            if (v.size() != 15) break;
            if (pairedHands()) {
                // All eight bearings share this local stance. Keep the flash
                // tucked away until the simulation actually starts the clip.
                posePalette(sk, fire, 0, braced_);
                for (int j = 0; j < 12; ++j) braced_[16 * light_ + j] *= .0001f;
            }
            if (v[0] > v[3] && v[3] > std::max({v[6], v[9], v[12]})) pulseKey_ = 0;
            if (v[0] < v[3] && v[3] < v[6] && v[6] > v[9] && v[9] > v[12]) pulseKey_ = 2;
            break;
        }
    }
    const int low = sk.find("crawl.SE");
    if (low >= 0 && std::abs(sk.animations[low].duration * 24 - 2) < 0.001f)
        posePalette(sk, low, 1.0f / 24, low_);
    ready_.clear();
    // On the open uniforms the first walking key can hide the face behind
    // raised arms. Use the standing key as the common upper-body reference.
    posePalette(sk, freeArms_ || face_.mm > 0 ? stand : walk, 0, ready_);
    float inv[16];
    if (!mat4Inverse(&ready_[16 * chest_], inv)) return false;
    auto relative = [&](int index) {
        float* m = &ready_[16 * index];
        mat4Mul(inv, m, m);
    };
    relative(carry_);
    if (light_ >= 0) relative(light_);
    Mat4 invCarry;
    if (wrists_ && !mat4Inverse(&ready_[16 * carry_], invCarry.m)) wrists_ = false;
    // The independent carry root goes first so fitSleeves can update it on a corrected reach.
    joints_ = {{carry_, -1, origin(carry_)}, {pelvis_, -1, hips_}, {chest_, pelvis_, waist_}, {head_, chest_, neck_}};
    for (Limb& l : limbs_) {
        relative(l.arm);
        relative(l.forearm);
        if (wrists_) {
            relative(l.wrist);
            mat4Mul(invCarry.m, &ready_[16 * l.wrist], l.contact.m);
        }
        Mat4 m;
        std::copy_n(&ready_[16 * l.forearm], 16, m.m);
        l.elbow = point(m, origin(l.forearm));
        if (wrists_) l.hand = point(m, l.cuff);
        if (canCrawl()) {
            std::copy_n(&low_[16 * l.forearm], 16, m.m);
            l.lowElbow = point(m, origin(l.forearm));
        }
        l.first = int(joints_.size());
        joints_.insert(joints_.end(), {{l.thigh, pelvis_, l.hip}, {l.shin, l.thigh, l.knee}, {l.foot, l.shin, l.ankle},
                                      {l.arm, chest_, l.shoulder}, {l.forearm, l.arm, origin(l.forearm)}});
        if (wrists_) joints_.push_back({l.wrist, l.forearm, l.cuff});
    }
    // Project the real load once, before the loader releases its vertices.
    loadHalfSpan_ = 0;
    shoulderLoad_ = hasTip_ = false;
    if (pairedHands()) {
        Mat4 ready;
        std::copy_n(&ready_[16 * carry_], 16, ready.m);
        float front = 1e6f, rear = -1e6f;
        shoulderRest_ = point(ready, origin(carry_));
        shoulderLoad_ = shoulderRest_.y > std::max(limbs_[0].shoulder.y, limbs_[1].shoulder.y);
        Vec3 lo{1e6f, 1e6f, 1e6f}, hi{-1e6f, -1e6f, -1e6f};
        for (const auto& v : model.body.tris) {
            if (!v.weight[0] || v.joint[0] != carry_) continue;
            front = std::min(front, v.pos[2]);
            rear = std::max(rear, v.pos[2]);
            const Vec3 p = point(ready, {v.pos[0], v.pos[1], v.pos[2]});
            lo.x = std::min(lo.x, p.x);
            lo.z = std::min(lo.z, p.z);
            hi.x = std::max(hi.x, p.x);
            hi.z = std::max(hi.z, p.z);
        }
        loadCentre_ = (lo + hi) * .5f;
        loadCentre_.y = (limbs_[0].hand.y + limbs_[1].hand.y) * .5f;
        loadHalfSpan_ = .5f * (hi.x - lo.x);
        // The kit's long props point down -z in bind space. Centre the
        // forward rim independently of triangle density and skin pose.
        if (light_ >= 0 && rear - front > .35f * leg_) {
            Vec3 a{1e6f, 1e6f, front}, b{-1e6f, -1e6f, front};
            for (const auto& v : model.body.tris) {
                if (!v.weight[0] || v.joint[0] != carry_ || v.pos[2] > front + .02f * leg_) continue;
                a.x = std::min(a.x, v.pos[0]);
                a.y = std::min(a.y, v.pos[1]);
                b.x = std::max(b.x, v.pos[0]);
                b.y = std::max(b.y, v.pos[1]);
            }
            tip_ = (a + b) * .5f;
            hasTip_ = true;
        }
    }
    // Keep the sole outline before the loader drops the CPU mesh. This
    // includes the curved toe and the narrower strip under the heel.
    for (auto& l : limbs_) {
        l.tread.clear();
        for (const auto& v : model.body.tris) {
            if (v.weight[0] != 255 || v.joint[0] != l.foot || v.pos[1] > l.ankle.y) continue;
            l.tread.push_back({v.pos[0], v.pos[1], v.pos[2]});
        }
        auto coords = [](Vec3 p) { return std::array{p.x, p.y, p.z}; };
        std::sort(l.tread.begin(), l.tread.end(), [&](Vec3 a, Vec3 b) { return coords(a) < coords(b); });
        auto same = [&](Vec3 a, Vec3 b) { return coords(a) == coords(b); };
        l.tread.erase(std::unique(l.tread.begin(), l.tread.end(), same), l.tread.end());
        // Include the middle of the sole for rigs with long triangles
        // bridging the edge. A toe can be on the ground while the heel
        // is still crossing the upper ledge.
        for (int i = 0; i <= 48; ++i) {
            const float z = std::lerp(.95f, -1.69f, i / 48.f);
            l.tread.push_back({l.ankle.x, 0, l.ankle.z + z * l.ankle.y});
        }
    }
    // The boots, overalls, armour and robes have different depths. Once at load
    // time measure the faces nearest the floor, in the bind pose for the legs
    // (tipped forward by 90 degrees) and the model's low pose for the elbows.
    clearance_ = {};
    if (canCrawl()) {
        const Mat4 boot[2] = {lowBoot(limbs_[0].ankle, {}, sideOf(0), 0, 1),
                              lowBoot(limbs_[1].ankle, {}, sideOf(1), 0, 1)};
        for (const auto& v : model.body.tris) {
            if (!v.weight[0]) continue;
            const int n = v.joint[0];
            if (n == pelvis_) clearance_.hip = std::max(clearance_.hip, hips_.z - v.pos[2]);
            for (int i = 0; i < 2; ++i) {
                const Limb& l = limbs_[i];
                // The outside of a wide hem rolls towards the ground with a bent knee.
                if (n == l.shin)
                    clearance_.knee = std::max({clearance_.knee, l.knee.z - v.pos[2], std::abs(l.knee.x - v.pos[0])});
                if (n == l.foot) {
                    clearance_.toe = std::max(clearance_.toe, l.ankle.z - v.pos[2]);
                    const Vec3 vertex{v.pos[0], v.pos[1], v.pos[2]};
                    clearance_.restToe = std::max(clearance_.restToe, -point(boot[i], vertex).y);
                }
                if (n == l.forearm) {
                    const float* m = &low_[16 * n];
                    const float y = m[1] * v.pos[0] + m[5] * v.pos[1] + m[9] * v.pos[2] + m[13];
                    clearance_.elbow = std::max(clearance_.elbow, l.lowElbow.y - y);
                }
            }
        }
        clearance_.hip = std::clamp(clearance_.hip, 0.19f * leg_, 0.32f * leg_);
        clearance_.knee = std::clamp(clearance_.knee, 0.115f * leg_, 0.26f * leg_);
        if (clearance_.toe == 0) clearance_.toe = 1.69f * limbs_[0].ankle.y;
        clearance_.toe = std::clamp(clearance_.toe, 0.16f * leg_, 0.24f * leg_);
        if (!clearance_.restToe) clearance_.restToe = clearance_.toe;
        clearance_.restToe = std::clamp(clearance_.restToe, .12f * leg_, .26f * leg_);
        clearance_.elbow = std::clamp(clearance_.elbow, 0.09f * leg_, 0.16f * leg_);
    }
    return true;
}

// The middle crawl key supplies the low torso, hands and equipment. Transfer the weight
// between opposite elbow and knee pairs instead of gathering both legs on the same beat.
void InfantryRig::crawl(const InfantryMotion& motion, const Ground& ground, std::vector<float>& palette) const {
    const auto& in = motion.last_;
    const float L = leg_, size = in.scale * in.crawlScale;
    const float phase = motion.crawl_ * (2 * kPi);
    // A stationary drop rests on both knees and toes. Ease into the full
    // stride only as the soldier travels, retaining that phase on a stop.
    const float gather = smooth(0, 1, motion.gather_);
    const float draw = std::cos(phase) * (.27f + .73f * gather);
    const float press = std::sin(phase) * (.18f + .82f * gather);
    auto slope = [&](Vec3 offset) {
        const Vec3 d = turn(offset * (L * size), motion.yaw_);
        const float h = ground(in.x + d.x, in.z + d.z) - ground(in.x - d.x, in.z - d.z);
        return std::clamp(std::atan2(h, 2 * length(d)), -0.38f, 0.38f);
    };
    const Mat4 plane = joint({}, {}, 0, slope({0, 0, -0.73f}), slope({0.36f, 0, 0}));
    const auto start = palette.size();
    palette.insert(palette.end(), low_.begin(), low_.end());
    auto rest = [&](int n) {
        Mat4 m;
        std::copy_n(&low_[16 * n], 16, m.m);
        return m;
    };
    auto put = [&](int n, const Mat4& m) { mat4Mul(plane.m, m.m, &palette[start + 16 * n]); };
    const Vec3 hips{L * 0.046f * press, clearance_.hip + L * (0.018f - 0.012f * draw * draw), L * (0.12f - 0.014f * draw * press)};
    const Mat4 pelvis = joint(point(rest(pelvis_), hips_), hips, 0.15f * draw - 0.18f * motion.turn_,
                              0, 0.035f * press) * rest(pelvis_);
    put(pelvis_, pelvis);

    // Rock the chest about the waist. The two elbows are at different heights in
    // the bind clip. Account for the difference before transferring the load.
    const Vec3 waist = point(pelvis, waist_);
    const Vec3 lowWaist = point(rest(chest_), waist_);
    const Vec3 a = limbs_[0].lowElbow - lowWaist, b = limbs_[1].lowElbow - lowWaist;
    // The top grip is offset from the line of sight. Ease out the shoulder
    // swing on stopping so the last crawl step cannot steer the next burst.
    const float swing = links_.empty() ? 1.f : motion.weight_;
    const float bank = std::clamp(std::atan2(a.y - b.y, b.x - a.x), -0.285f, 0.285f) + 0.125f * press * swing;
    auto support = [&](Vec3 elbow) {
        const float h = elbow.y * std::cos(bank) + elbow.x * std::sin(bank);
        const float r = std::max(0.35f * L, std::hypot(h, elbow.z));
        const float angle = std::asin(std::clamp((clearance_.elbow - waist.y) / r, -1.0f, 1.0f));
        return angle - std::atan2(h, -elbow.z);
    };
    const float pitch = std::clamp(std::max(support(a), support(b)), -0.43f, 0.12f);
    const Mat4 reach = joint(lowWaist, waist, -0.22f * draw * swing + 0.21f * motion.turn_, pitch, bank);
    put(chest_, reach * rest(chest_));
    const Vec3 neck = point(reach, point(rest(chest_), neck_));
    put(head_, joint(neck, neck, 0.16f * draw + 0.19f * motion.turn_, -0.75f * pitch, -0.65f * bank) * reach * rest(head_));
    // Both forearms and the carried object rotate together around the line
    // between the elbows. This keeps both grips closed and clear of the sand.
    // An object resting above the shoulder already clears the sand. Lifting
    // those hands from the elbows would tip the back of it into the pack.
    const float liftHands = shoulderLoad_ ? 0.f : std::max(0.0f, 0.04f - pitch) * 0.5f;
    const Vec3 axis = normalize(b - a) * std::sin(liftHands);
    const float q[] = {axis.x, axis.y, axis.z, std::cos(liftHands)};
    const Mat4 hands = reach * rigid(limbs_[0].lowElbow, limbs_[0].lowElbow, q);
    put(carry_, hands * rest(carry_));
    if (light_ >= 0) put(light_, hands * rest(light_));
    for (int i = 0; i < 2; ++i) {
        const Limb& l = limbs_[i];
        put(l.arm, reach * rest(l.arm));
        put(l.forearm, hands * rest(l.forearm));
        if (wrists_) put(l.wrist, hands * rest(l.wrist));
        const float side = sideOf(i);
        const float bend = 0.5f - 0.5f * side * std::cos(phase);
        const float lift = std::max(0.0f, side * press) * gather;
        const float tuck = side * (motion.seed_ - .5f) > 0 ? 1.f : 0.f;
        const float spread = std::lerp(.265f + .025f * tuck, .06f + .14f * bend, gather);
        const float reachBack = std::lerp(.942f - .118f * tuck, .945f - .48f * bend, gather);
        const float toe = std::lerp(clearance_.restToe, clearance_.toe, gather);
        const Vec3 hip = point(pelvis, l.hip);
        const Vec3 ankle{hip.x + side * L * spread,
                         toe + L * 0.08f * lift * lift,
                         hip.z + L * reachBack};
        const Vec3 knee = solveKnee(hip, ankle, l.upper, l.lower, {0, -1, 0}, side, clearance_.knee);
        put(l.thigh, segment(l.hip, l.knee, hip, knee));
        put(l.shin, segment(l.knee, l.ankle, knee, ankle));
        const float yaw = side * std::lerp(-.16f + .28f * tuck, .31f + .72f * bend, gather);
        put(l.foot, lowBoot(l.ankle, ankle, side, yaw, 1 - gather));
    }
}

// A facial pose rides on the final head transform. These children have soft
// weights, so moving a lid or the lower lip must leave the rest of the skin
// attached to the head, also when the parent is between two actions.
void InfantryRig::expression(const InfantryMotion& motion, float* palette) const {
    if (face_.mm <= 0) return;
    auto matrix = [palette](int index) { return palette + 16 * index; };
    const float* head = matrix(head_);
    auto apply = [&](int node, const Mat4& local) { mat4Mul(head, local.m, matrix(node)); };
    auto shift = [&](int node, Vec3 offset) {
        std::copy_n(head, 16, matrix(node));
        const Vec3 v = offset * face_.mm;
        for (int k = 0; k < 3; ++k)
            matrix(node)[12 + k] += v.x * head[k] + v.y * head[4+k] + v.z * head[8+k];
    };

    // Four uneven intervals per cycle. A blink closes quickly and releases
    // more slowly. Use the same display clock as the breath, held on pause.
    const float seed = motion.seed_;
    const float period = 16.7f + 2.8f * seed;
    const float time = period * motion.blinks_;
    float blink = 0;
    for (float when : {0.037f, 0.294f, 0.445f, 0.785f}) {
        const float t = (time - period * when) * (1.08f - .16f * seed);
        if (t >= 0 && t < .214f) blink = smooth(0, .068f, t) - smooth(.103f, .214f, t);
    }
    const float strength = motion.expression_;
    const float wait = strength * (1 - motion.weight_);
    const float phase = motion.rest_, breath = motion.breath_;
    const float look = cycle(phase * 2 + seed);
    const float lead = glanceAt(cycle(phase + .018f)) - glanceAt(phase);
    const float glance = smooth(.128f, .141f, look) - smooth(.196f, .209f, look);
    const float yaw = wait * (.68f * lead + (.067f - .14f * seed) * glance);
    const float pitch = wait * (.025f * std::sin(phase * 4 * kPi) - .042f * glance);

    blink *= strength;
    const float focus = 1 - blink;
    for (int i = 0; i < 2; ++i) {
        const Vec3 eye = face_.centre[i];
        const Vec3 back{0, 0, 1.38f * blink * face_.mm};
        apply(face_.eye[i], joint(eye, eye + back, focus * yaw, focus * pitch));
    }
    shift(face_.upper, {0, -6.26f * blink + 4 * pitch * focus, 0});
    shift(face_.lower, {0, 1.77f * blink, -1.12f * blink});
    shift(face_.brow, {0, .72f * wait * glance - .73f * blink, 0});

    // An occasional release on the exhale and a short, asymmetrical lip press.
    // These are independent of the blink timing. The jaw pivots under the ears.
    const float part = wait * (smooth(.225f, .374f, breath) - smooth(.432f, .68f, breath)) *
                       (.14f + .86f * smooth(.08f, .64f, phase));
    const float press = wait * (smooth(.535f, .56f, phase) - smooth(.574f, .617f, phase));
    const float side = seed < .5f ? -1.0f : 1.0f;
    apply(face_.jaw, joint(face_.hinge, face_.hinge, 0, -.017f * part + .004f * press));
    shift(face_.upperLip, {side * .14f * press, .17f * part - .18f * press, .27f * press - .42f * part});
    shift(face_.lowerLip, {side * .35f * press, .76f * press - 1.68f * part, .17f * part - .41f * press});
}

void InfantryRig::pose(const InfantryMotion& motion, const Ground& ground, std::vector<float>& palette, int upperBase,
                       const Ground& paving) const {
    if (motion.last_.crawlScale > 0 && canCrawl()) {
        const auto start = palette.size();
        crawl(motion, ground, palette);
        if (upperBase >= 0) {
            // Transfer the action relative to the chest. The authored clip's
            // pelvis, knees and boots would shift each time the action repeats.
            const float* src = palette.data() + 16 * upperBase;
            float* dst = palette.data() + start;
            float inv[16], align[16];
            if (mat4Inverse(src + 16 * chest_, inv)) {
                mat4Mul(dst + 16 * chest_, inv, align);
                auto copy = [&](int n) {
                    if (n >= 0) mat4Mul(align, src + 16 * n, dst + 16 * n);
                };
                copy(carry_);
                copy(light_);
                for (const Limb& l : limbs_) {
                    copy(l.arm);
                    copy(l.forearm);
                    copy(l.wrist);
                }
            }
        }
        expression(motion, palette.data() + start);
        return;
    }
    const auto& in = motion.last_;
    const Vec3 at{in.x, 0, in.z};
    const float L = leg_, size = in.scale, yaw = motion.yaw_;
    const float weight = motion.weight_, run = motion.run_;
    const float phase = motion.phase_, beat = phase * (2 * kPi);
    const float breath = std::sin(motion.breath_ * (2 * kPi));
    float base = ground(in.x, in.z);
    if (paving) base = std::max(base, paving(in.x, in.z));
    // The correction depends on this uniform's helmet and the opening.
    // Lower the swing arc with the body. Roll each boot around the same
    // heel and toe contacts, even when the planted sole is on a slope.
    const float lower = motion.lowering() * L;
    const float tuck = std::min(1.0f, lower / L);
    const float step = 1 - .81f * smooth(0, .87f, tuck);
    float gradeSum = 0, stepHeight = 0;
    struct Foot {
        Vec3 ankle;
        float pitch, yaw, bank;
    } feet[2];
    for (int i = 0; i < 2; ++i) {
        const float side = sideOf(i);
        const auto& contact = motion.feet_[i];
        Vec3 sole = turn(contact.sole - at, -yaw) * (1 / size);
        // Keep enough room between the boots as the second leg comes through.
        const float clearance = in.moveTurn && in.walking ? 0.101f : 0.035f;
        sole.x = side * std::clamp(side * sole.x, clearance * L, 0.32f * L);
        sole.z = std::clamp(sole.z, -0.62f * L, 0.8f * L);
        const float roll = step * contact.roll, lift = step * sole.y;
        const float toeAngle = std::clamp(std::remainder(contact.yaw - yaw, 2 * kPi), -0.72f, 0.72f);
        const Vec3 forward = turn({0, 0, -1}, yaw + toeAngle);
        const Vec3 right{-forward.z, 0, forward.x};
        const float ankle = limbs_[i].ankle.y;
        const float back = ankle * 0.95f, front = ankle * 1.69f;
        // Stepping down, bring the boot forward before the heel drops.
        // Leave the two planted positions exactly where the stride put them.
        const bool swing = paving && lift > 0 && contact.transfer > 0;
        const float start = swing ? paving(contact.plant.x, contact.plant.z) : 0;
        const float finish = swing ? paving(contact.landing.x, contact.landing.z) : 0;
        const bool down = swing && start > finish + .35f;
        if (down) {
            const float target = turn(contact.landing - at, -yaw).z / size;
            const float reach = std::max(target, -.61f * L);
            sole.z += std::min(0.f, reach - sole.z) * smooth(.39f, .86f, contact.transfer);
        }
        const Vec3 world = at + turn(sole * size, yaw);
        auto height = [&](Vec3 dir, float offset) {
            const Vec3 p = world + dir * (offset * size);
            return std::clamp((ground(p.x, p.z) - base) / size, -0.24f * L, 0.24f * L);
        };
        // Fit a small plane to this sole. Pivot the ankle around the heel on landing and
        // around the toe at push-off. Include local crossfall without tilting the whole unit.
        const float toe = height(forward, front), rear = height(forward, -back);
        const float grade = std::atan2(toe - rear, front + back);
        const float crossSlope = (height(right, ankle) - height(right, -ankle)) / (2 * ankle);
        const float bank = std::atan(crossSlope * std::cos(grade));
        const float pitch = roll + grade;
        const float pivot = roll < 0 ? front : -back;
        const float up = ankle * std::cos(bank);
        sole.y = lift + (toe * back + rear * front) / (front + back);
        sole += turn({-ankle * std::sin(bank),
                      up * std::cos(pitch) + pivot * (std::sin(grade) - std::sin(pitch)),
                      up * std::sin(pitch) + pivot * (std::cos(pitch) - std::cos(grade))}, toeAngle);
        if (paving) {
            // At a step a line through the heel and toe cuts through the
            // lip. Find the smallest rise that supports the rigid sole.
            const auto& l = limbs_[i];
            const Mat4 boot = joint(l.ankle, turn(sole, yaw), yaw + toeAngle, pitch, bank);
            float rise = 0;
            for (const Vec3 p : l.tread) {
                const Vec3 q = at + point(boot, p) * size;
                rise = std::max(rise, (paving(q.x, q.z) - base - q.y) / size);
            }
            // Carry some of the height of the last foothold through the
            // swing, then the weight settles onto the next foot.
            const float floor = ground(world.x, world.z);
            if (swing) {
                const float t = down ? smooth(.81f, 1, contact.transfer) : contact.transfer;
                const float arc = std::lerp(std::max(start, floor), std::max(finish, floor), t);
                rise = std::max(rise, (arc - floor) / size);
            }
            sole.y += rise;
            stepHeight += .5f * (rise + (floor - base) / size);
        }
        feet[i] = {sole, pitch, toeAngle, bank};
        gradeSum += grade;
    }

    // The pelvis is lowest just after contact. Weight crosses to the supporting leg, the
    // shoulders lead the opposite side and the head makes a smaller, delayed movement.
    const float strideWave = std::cos(beat - 0.13f);
    const float supportWave = std::sin(beat - 0.2f);
    // At rest let the weight settle over one leg, with short, occasional glances.
    // These are on a slower, separate rhythm from breathing and the authored fidgets.
    const float wait = 1 - weight, rest = motion.rest_;
    const float glance = wait * glanceAt(rest);
    const float balance = wait * (smooth(0.12f, 0.23f, rest) - smooth(0.55f, 0.68f, rest) - 0.5f);
    const float hipYaw = 0.055f * balance + weight * (0.105f + 0.04f * run) * strideWave;
    const float sway = 0.09f * balance - weight * (0.044f - 0.022f * run) * supportWave;
    const float walkHeight = 0.949f - 0.032f * std::cos(2 * beat - 0.60f);
    const float runHeight = 0.905f - 0.046f * std::cos(2 * beat - 1.76f * (3 / std::max(3.0f, motion.stride_)));
    const float rise = walkHeight + (runHeight - walkHeight) * run;
    // On a slope put the hips a little closer to the downhill foot and flex
    // both knees before the lower leg reaches full extension.
    const float grade = std::clamp(0.5f * gradeSum, -0.34f, 0.34f) * weight;
    Vec3 hips{L * (sway + 0.013f * breath * (1 - weight)),
              limbs_[0].ankle.y + L * (0.96f + weight * (rise - 0.96f) + 0.004f * breath - 0.16f * std::abs(grade)),
              0.65f * L * grade};
    hips.y += stepHeight;
    // Duck under a low lintel. Shift the hips back as the chest folds
    // forwards. The two leg solves below keep the same contact points.
    if (tuck > 0) {
        const float folded = (neck_.y - waist_.y) * (1 - std::cos(tuck));
        // Keep broad shoulders away from the sloping sides of the arch.
        // Settle between the feet for a deep crouch, then resume the sway.
        const float deep = smooth(.44f, .86f, tuck);
        hips.x *= 1 - deep;
        hips.y -= std::clamp(lower - folded + .055f * L * deep, 0.f, .75f * L);
        hips.z += .30f * L * tuck;
        // Leave the knee a bend axis at the top of the step.
        hips.y = std::max(hips.y, limbs_[0].ankle.y + .232f * L);
        hips.y = std::max(hips.y, std::max(feet[0].ankle.y, feet[1].ankle.y) + .18f * L);
    }
    Mat4 pelvis = joint(hips_, hips, hipYaw, -0.04f * weight - .48f * tuck, sway * 1.45f);
    // Ease down just before either knee would lock, including on uneven ground.
    const float originY = hips.y;
    for (int i = 0; i < 2; ++i) {
        const Limb& l = limbs_[i];
        const Vec3 hip = point(pelvis, l.hip);
        const Vec3 d = feet[i].ankle - hip;
        const float reach = std::sqrt(std::max(0.0f, 0.988f * L * L - d.x * d.x - d.z * d.z));
        const float maxHeight = feet[i].ankle.y + reach - (hip.y - originY);
        const float blend = std::max(0.0f, 1 - std::abs(hips.y - maxHeight) / (0.045f * L));
        hips.y = std::min(hips.y, maxHeight) - 0.01125f * L * blend * blend;
    }
    pelvis.m[13] += hips.y - originY;
    const float twist = 0.22f * glance - weight * (freeArms_ ? 0.125f : 0.095f + 0.052f * run) * std::cos(beat - 0.36f);
    const float incline = std::clamp(0.13f * gradeSum, -0.06f, 0.07f);
    const float lean = 0.045f + (0.112f + incline + 0.126f * run + 0.024f * std::sin(2 * beat - 0.4f)) * weight + 0.012f * breath;
    const float bank = -motion.turn_ * 0.12f - sway * 0.56f;
    // On the articulated uniforms the collar rises with the shoulders. The
    // head balances the inhale, then follows the eyes through a short glance.
    const float idle = face_.mm > 0 ? wait : 0;
    const float inhale = idle * (breath + .12f * std::sin(4 * kPi * motion.breath_ + .41f));
    const float fold = lean + (1.11f - lean) * tuck;
    // Reserve room for sway, then angle a wide load through the opening.
    // The projected half-width falls with the cosine of its angle.
    const float inArch = motion.halfWidth_ > 0 ? 1 - smooth(0, 1, motion.release_) : 0;
    float carryAngle = 0;
    if (inArch > 0 && loadHalfSpan_ > 0) {
        const float room = motion.halfWidth_ / size - .17f * L;
        carryAngle = std::acos(std::clamp(room / loadHalfSpan_, .26f, 1.f)) * inArch;
    }
    const float narrow = smooth(0, .4f, carryAngle);
    Mat4 chest = joint(waist_, point(pelvis, waist_), twist * (1 - .83f * narrow) + motion.turn_ * 0.15f,
                       -fold + .021f * inhale, bank);
    const Vec3 shoulders = (limbs_[0].shoulder + limbs_[1].shoulder) * 0.5f;
    Mat4 shoulderFrame = chest;
    if (carryAngle > 0) {
        // Keep the pack level in the deepest part of a crouch.
        const float turn = .4f * carryAngle * (1 - smooth(.83f, 1, tuck));
        chest = chest * joint(waist_, waist_, turn, 0);
    }
    if (inhale != 0) {
        Mat4 expand;
        expand.m[5] += .014f * inhale;
        expand.m[10] += .019f * inhale;
        expand.m[13] = waist_.y * (1 - expand.m[5]);
        expand.m[14] = waist_.z * (1 - expand.m[10]);
        chest = chest * expand;
        // Transfer the lift to the arms without scaling them or their load.
        const Vec3 lift = point(chest, shoulders) - point(shoulderFrame, shoulders);
        shoulderFrame.m[12] += lift.x;
        shoulderFrame.m[13] += lift.y;
        shoulderFrame.m[14] += lift.z;
    }
    const float dip = idle * (smooth(.66f, .704f, rest) - smooth(.723f, .793f, rest));
    const float nod = -.019f * inhale - .069f * dip + .081f * idle * glance;
    const Mat4 head = joint(neck_, point(chest, neck_), glance + motion.turn_ * 0.41f + 0.026f * breath,
                            -0.045f - 0.015f * weight * std::sin(2 * beat) + nod - .39f * tuck, bank * 0.3f + .124f * idle * glance);
    // Let the upper arms hang from the inclined shoulders.
    if (tuck > 0) shoulderFrame = shoulderFrame * joint(shoulders, shoulders, 0, tuck * 1.24f);
    const auto start = palette.size();
    palette.insert(palette.end(), ready_.begin(), ready_.end());
    auto put = [&](int index, const Mat4& m) { std::copy_n(m.m, 16, &palette[start + 16 * index]); };
    auto move = [&](int index, const Mat4& m) { mat4Mul(m.m, &ready_[16 * index], &palette[start + 16 * index]); };
    put(pelvis_, pelvis);
    put(chest_, chest);
    put(head_, head);
    expression(motion, palette.data() + start);
    const float follow = (0.048f + 0.024f * run) * weight * std::sin(2 * beat - 1.4f);
    const float relax = wrists_ ? .036f + .042f * wait - .027f * inhale - .029f * dip :
                        face_.mm > 0 ? .094f + .19f * wait - .022f * inhale - .043f * dip : .13f * wait;
    const Mat4 carry = shoulderFrame * joint(shoulders, shoulders, 0, follow - relax);
    // Move the load and both contacts as a unit. fitSleeves restores the reach.
    Mat4 load = carry;
    if (carryAngle > 0) {
        const float centred = smooth(0, .65f, carryAngle);
        const Vec3 offset{-loadCentre_.x * centred - .094f * L * carryAngle,
                          .019f * L * carryAngle, -.214f * L * carryAngle};
        load = carry * joint(loadCentre_, loadCentre_ + offset, .555f * carryAngle, -.46f * carryAngle, -.89f * carryAngle);
    }
    move(carry_, load);
    if (light_ >= 0) move(light_, load);
    for (int i = 0; i < 2; ++i) {
        const Limb& l = limbs_[i];
        const auto& foot = feet[i];
        const Vec3 hip = point(pelvis, l.hip);
        const float side = sideOf(i);
        const Vec3 pole = kneeGuide(foot.ankle - hip, side, L, tuck);
        const Vec3 knee = solveKnee(hip, foot.ankle, l.upper, l.lower, pole, side);
        put(l.thigh, segment(l.hip, l.knee, hip, knee));
        put(l.shin, segment(l.knee, l.ankle, knee, foot.ankle));
        put(l.foot, joint(l.ankle, foot.ankle, foot.yaw, foot.pitch, foot.bank));
        if (freeArms_) {
            const float swing = sideOf(i) * std::cos(beat - 0.23f);
            // Draw each hand in under its shoulder as the figure stoops.
            // Undo each inward roll at the next joint so the forearms bend
            // forward and anything hanging from the hands stays level.
            // Draw the elbows in for width even when the head fits upright.
            const float squeeze = wrists_ && inArch > 0
                                      ? inArch * smooth(0, .19f * L, .73f * L - motion.halfWidth_ / size) : 0;
            const float armTuck = std::max(tuck, .47f * squeeze);
            const float gather = smooth(.04f, .68f, armTuck);
            auto inward = [gather](Vec3 start, Vec3 end) {
                return gather > 0 ? gather * std::atan2(start.x - end.x, start.y - end.y) : 0.f;
            };
            const float upper = inward(l.shoulder, l.elbow);
            const float lowerArm = wrists_ ? inward(l.elbow, l.hand) : 0;
            const float angle = (1 - armTuck) * weight * ((0.31f + 0.21f * run) * swing - 0.08f) +
                                (.66f + .46f * (1 - armTuck)) * armTuck + .18f * gather;
            const Mat4 arm = shoulderFrame * joint(l.shoulder, l.shoulder, 0, angle, upper);
            move(l.arm, arm);
            const float bend = (1 - armTuck) * weight * (0.15f + 0.32f * run + 0.1f * swing) + 1.25f * armTuck;
            const Mat4 hinge = upper != 0 ? arm * joint(l.elbow, l.elbow, 0, 0, -upper) : arm;
            const Mat4 fore = hinge * joint(l.elbow, l.elbow, 0, bend, lowerArm);
            move(l.forearm, fore);
            if (wrists_) {
                const float trail = side * weight * .083f * std::sin(beat - .23f);
                const float flex = trail - (.35f + .62f * gather) * (angle + bend) + .014f * inhale;
                const Mat4 cuff = lowerArm != 0 ? fore * joint(l.hand, l.hand, 0, 0, -lowerArm) : fore;
                move(l.wrist, cuff * joint(l.hand, l.hand, 0, flex));
            }
        } else {
            move(l.arm, carry);
            move(l.forearm, carry);
            if (wrists_) move(l.wrist, carry);
        }
    }
}

// The big poses and the light cues live in the clip. Add a short lift and a
// slower weight transfer between its keys, with the head a little behind the
// shoulders. Use the actual frame clock so pauses and speed changes hold sync.
void InfantryRig::gesture(const InfantryMotion& motion, float* palette) const {
    const auto& in = motion.last_;
    const float t = in.actionFrame;
    const float force = (in.action == 6 ? .54f : 1.f) * (.93f + .14f * motion.seed_);
    auto beat = [this, t, force](float start, float peak, float end) {
        const auto wave = [&](float x) { return smooth(start, peak, x) - smooth(peak, end, x); };
        if (pulseKey_ >= 0) return force * wave(t - std::max(0.f, pulseKey_ - .2f));
        return force * (wave(t) + .89f * wave(t - 2) + .72f * wave(2 * (t - 4)));
    };
    const float lift = beat(0, .28f, 1.26f);
    const float lean = beat(.055f, .52f, 1.78f);
    const float settle = beat(.31f, .81f, 1.9f);
    auto get = [palette](int n, Vec3 bind) {
        Mat4 m;
        std::copy_n(&palette[16 * n], 16, m.m);
        return point(m, bind);
    };
    auto apply = [palette](int n, const Mat4& m) {
        mat4Mul(m.m, &palette[16 * n], &palette[16 * n]);
    };
    const auto pivot = get(chest_, waist_);
    const Mat4 body = joint(pivot, pivot, .049f * lean, .058f * lean - .024f * settle, -.024f * lean);
    apply(chest_, body);
    const Vec3 neck = get(chest_, neck_);
    apply(head_, joint(neck, neck, -.044f * lean, -.045f * settle, .017f * settle) * body);
    for (const Limb& l : limbs_) {
        apply(l.arm, body);
        apply(l.forearm, body);
    }
    const Vec3 centre = get(chest_, (limbs_[0].shoulder + limbs_[1].shoulder) * .5f);
    const Mat4 arms = joint(centre, centre, -.022f * lift, .059f * lift - .032f * settle) * body;
    apply(carry_, arms);
    if (light_ >= 0) {
        // The clip holds its last light cue for three ticks. A short pulse
        // keeps the unshaded mesh from obscuring the character in close-up.
        const float distance = pulseKey_ >= 0 ? std::abs(t - pulseKey_) : std::abs(std::remainder(t, 2.f));
        const float k = .035f + (pulseKey_ >= 0 ? .9f * (1 - smooth(.08f, .85f, distance))
                                               : .62f * (1 - smooth(.02f, .5f, distance)));
        const Vec3 at = get(light_, lightPivot_);
        Mat4 pulse;
        pulse.m[0] = pulse.m[5] = pulse.m[10] = k;
        pulse.m[12] = at.x * (1 - k);
        pulse.m[13] = at.y * (1 - k);
        pulse.m[14] = at.z * (1 - k);
        apply(light_, arms * pulse);
    }
}

// Final hand and torso transforms differ from the keyed action during a
// transition. Rebuild the flexible feed between those two sockets now so it
// also follows the procedural walk. See infantry_actor.sling for the bake.
void InfantryRig::feed(float* palette, float motion) const {
    auto socket = [&](int n, Vec3 pin) {
        Mat4 m;
        std::copy_n(&palette[16 * n], 16, m.m);
        return point(m, pin);
    };
    const Vec3 a = socket(carry_, links_.front().pin), b = socket(chest_, links_.back().pin);
    const float px = leg_ / 8.415f;
    const float low = std::clamp((9.6f - std::min(a.y, b.y) / px) / 6.7f, 0.f, 1.f);
    // The crawling elbow sweeps farther out than in the held pose.
    const float sweep = 2.17f + low * (3.62f - 1.49f * low + .22f * motion);
    const Vec3 bow = Vec3{sweep, -3.88f + 3.24f * low, -.84f + .33f * low} * px;
    const Vec3 normal = normalize(cross(b - a, bow));
    // A short arc-length table keeps the links equally spaced through the bend.
    constexpr int steps = 32;
    Vec3 curve[steps + 1]{a};
    float dist[steps + 1]{};
    for (int i = 1; i <= steps; ++i) {
        const float t = float(i) / steps;
        curve[i] = a + (b - a) * t + bow * (4 * t * (1 - t));
        dist[i] = dist[i - 1] + length(curve[i] - curve[i - 1]);
    }
    Vec3 p = a, step{};
    int j = 1;
    for (std::size_t i = 0; i < links_.size(); ++i) {
        if (i + 1 < links_.size()) {
            const float s = dist[steps] * float(i + 1) / float(links_.size() - 1);
            while (j < steps && dist[j] < s) ++j;
            const float t = (s - dist[j - 1]) / std::max(dist[j] - dist[j - 1], 1e-6f);
            step = curve[j - 1] + (curve[j] - curve[j - 1]) * t - p;
        }
        // At bind the long axis is -Z and the broad face points up. Only
        // stretch along the link, keeping the cross section fixed.
        const Vec3 side = normalize(cross(step, normal)), back = step * (-1 / (.63f * px));
        const Vec3 pivot = links_[i].pin;
        const Vec3 d = p - side * pivot.x - normal * pivot.y - back * pivot.z;
        const float m[16] = {side.x, side.y, side.z, 0, normal.x, normal.y, normal.z, 0,
                             back.x, back.y, back.z, 0, d.x, d.y, d.z, 1};
        std::copy_n(m, 16, &palette[16 * links_[i].node]);
        p = p + step;
    }
}

// Interpolating two valid poses independently can peel a glove away from a
// moving prop. Take the wrist from the prop, then solve the arm back to the
// shoulder. Preserve the existing sleeve roll by rotating from the drawn pose.
void InfantryRig::fitSleeves(InfantryMotion& motion, float* palette) const {
    auto read = [palette](int n) {
        Mat4 m;
        std::copy_n(&palette[16 * n], 16, m.m);
        return m;
    };
    const Mat4 chest = read(chest_), carry = read(carry_);
    Vec3 shoulder[2], offset[2];
    float reach[2];
    for (int i = 0; i < 2; ++i) {
        const auto& l = limbs_[i];
        shoulder[i] = point(chest, l.shoulder);
        offset[i] = shoulder[i] - point(carry, point(l.contact, l.cuff));
        reach[i] = l.sleeve + l.fore;
    }
    const Vec3 shift = fitReach(offset, reach);
    if (dot(shift, shift) > 0) {
        for (int n : {carry_, light_}) {
            if (n < 0) continue;
            palette[16 * n + 12] += shift.x;
            palette[16 * n + 13] += shift.y;
            palette[16 * n + 14] += shift.z;
        }
        motion.previous_.front() = read(carry_);
    }
    for (int i = 0; i < 2; ++i) {
        const auto& l = limbs_[i];
        const Mat4 hand = motion.previous_.front() * l.contact;
        const Vec3 from = shoulder[i], to = point(hand, l.cuff);
        const Mat4 arm = read(l.arm), fore = read(l.forearm);
        const Vec3 start = point(arm, l.shoulder), pivot = point(arm, l.armPivot);
        const Vec3 joint = solveKnee(from, to, l.sleeve, l.fore, pivot - start, sideOf(i));
        auto put = [&](int offset, const Mat4& pose) {
            motion.previous_[l.first + offset] = pose;
            std::copy_n(pose.m, 16, palette + joints_[l.first + offset].node * 16);
        };
        put(3, segment(start, pivot, from, joint) * arm);
        put(4, segment(point(fore, l.armPivot), point(fore, l.cuff), joint, to) * fore);
        put(5, hand);
    }
}

int InfantryRig::airborne(int base, std::vector<float>& palette, float age) const {
    // Lag behind the launch, then tuck the knees as the body rolls. The
    // torso, head, hands and device share one extra rotation around the waist.
    const std::size_t start = palette.size(), size = ready_.size();
    const float lift = smooth(0.125f, 0.51f, age);
    if (lift == 0 || base < 0 || size == 0 || std::size_t(base) * 16 + size > start) return base;
    palette.resize(start + size);
    auto original = [&](int n) {
        Mat4 m;
        std::copy_n(&palette[std::size_t(base + n) * 16], 16, m.m);
        return m;
    };
    auto put = [&](int n, const Mat4& m) { std::copy_n(m.m, 16, &palette[start + 16 * n]); };
    const float reach = smooth(0.45f, 0.95f, age);
    const float tuck = smooth(0.88f, 1.36f, age);
    const Vec3 waist = point(original(pelvis_), waist_);
    const Mat4 lean = joint(waist, waist, lift * (0.18f - 0.32f * reach),
                            -0.31f * lift + 0.54f * reach + 0.16f * tuck, 0.16f * lift - 0.24f * tuck);
    for (int n = 0; n < int(size / 16); ++n) put(n, lean * original(n));
    put(pelvis_, original(pelvis_));
    for (int i = 0; i < 2; ++i) {
        const auto& l = limbs_[i];
        const float side = sideOf(i);
        const float kick = std::sin(age * 11 + 0.32f) * side * (1 - 0.8f * tuck);
        const float thigh = (0.27f + 0.23f * kick + 0.26f * reach + 0.26f * tuck) * lift;
        const float shin = (-0.76f + 0.14f * kick - 0.23f * tuck) * lift;
        const auto pivot = [&](int n, Vec3 p, float pitch, float roll) {
            const Vec3 q = point(original(n), p);
            return joint(q, q, 0, pitch, roll);
        };
        const Mat4 upper = pivot(l.thigh, l.hip, thigh, side * lift * 0.13f);
        const Mat4 lower = upper * pivot(l.shin, l.knee, shin, 0);
        put(l.thigh, upper * original(l.thigh));
        put(l.shin, lower * original(l.shin));
        put(l.foot, lower * pivot(l.foot, l.ankle, -0.29f * lift, 0) * original(l.foot));
    }
    return int(start / 16);
}

int InfantryRig::transition(InfantryMotion& motion, int base, std::vector<float>& palette) const {
    if (base < 0) return base;
    auto& previous = motion.previous_;
    const float t = previous.empty() ? 1 : motion.blend();
    previous.resize(joints_.size());
    if (t < 1 && motion.drawnYaw_ != motion.yaw_) {
        // Express the preceding pose in the new facing before blending. Interpolating
        // both the rig and its turn independently doubles the rotation at big changes.
        const Mat4 relative = joint({}, {}, motion.drawnYaw_ - motion.yaw_, 0);
        for (auto& m : previous) m = relative * m;
    }
    motion.drawnYaw_ = motion.yaw_;
    const int action = motion.last_.action;
    const bool paired = pairedHands() && (action < 9 || action > 13);
    const bool acting = paired && motion.last_.actionFrame >= 0 && (action == 2 || action == 6);
    if ((t < 1 || paired) && !motion.locomotion()) {
        // paletteFor caches the authored clip for everyone using this frame.
        const std::size_t n = palette.size();
        palette.resize(n + ready_.size());
        if (motion.last_.bracing && canBrace())
            std::copy(braced_.begin(), braced_.end(), &palette[n]);
        else
            std::copy_n(&palette[std::size_t(base) * 16], ready_.size(), &palette[n]);
        base = int(n / 16);
    }
    auto matrix = [&](int index) { return &palette[std::size_t(base + index) * 16]; };
    if (acting && !motion.last_.bracing) gesture(motion, matrix(0));
    // The feet during a drop / rise follow the ground. Blending just the hip
    // and knee angles would sweep the boot in an arc underneath the sand.
    const bool plant = motion.plantTransition_ > 0 && t > 0 && t < 1;
    auto soleHeight = [&](const Limb& l, const Mat4& boot) {
        const float h = l.ankle.y;
        return h * std::max(0.0f, boot.m[5]) + std::max(clearance_.toe * boot.m[9], -0.95f * h * boot.m[9]);
    };
    Vec3 contacts[2];
    if (plant) for (int i = 0; i < 2; ++i) {
        const Limb& l = limbs_[i];
        auto contact = [&](const Mat4& boot) {
            Vec3 v = point(boot, l.ankle);
            v.y -= soleHeight(l, boot);
            return v;
        };
        Mat4 target;
        std::copy_n(matrix(l.foot), 16, target.m);
        contacts[i] = contact(previous[l.first + 2]) * (1 - t) + contact(target) * t;
    }
    for (std::size_t i = 0; i < joints_.size(); ++i) {
        const Joint& j = joints_[i];
        Mat4& prev = previous[i];
        float* m = matrix(j.node);
        if (t >= 1) {
            std::copy_n(m, 16, prev.m);
            continue;
        }
        // Interpolate rotations on the short arc. Reconnect each child at its parent's
        // new pivot so a large rotation cannot shorten an arm or pull a boot off the shin.
        Mat4 next;
        std::copy_n(m, 16, next.m);
        if (t > 0) {
            float tr[3], a[4], b[4], sa[3], sb[3];
            mat4ToTrs(prev.m, tr, a, sa);
            mat4ToTrs(m, tr, b, sb);
            const float dotAB = a[0] * b[0] + a[1] * b[1] + a[2] * b[2] + a[3] * b[3];
            float len = 0;
            for (int k = 0; k < 4; ++k) {
                a[k] = (1 - t) * a[k] + (dotAB < 0 ? -t : t) * b[k];
                len += a[k] * a[k];
            }
            const float inv = 1 / std::sqrt(std::max(len, 0.0001f));
            for (float& x : a) x *= inv;
            for (int k = 0; k < 3; ++k) sa[k] += t * (sb[k] - sa[k]);
            Vec3 to;
            if (j.parent >= 0) {
                Mat4 parent;
                std::copy_n(matrix(j.parent), 16, parent.m);
                to = point(parent, j.pivot);
            } else {
                to = point(prev, j.pivot) * (1 - t) + point(next, j.pivot) * t;
            }
            // The carry root has already blended along a chord. For loads on
            // the shoulder, give that chord the same arc as the turning chest.
            const bool follow = paired && shoulderLoad_ && j.node == chest_;
            Vec3 chord{};
            if (follow) chord = point(prev, shoulderRest_) * (1 - t) + point(next, shoulderRest_) * t;
            const float zero[3]{};
            mat4FromTrs(zero, a, sa, prev.m);
            const Vec3 delta = to - point(prev, j.pivot);
            prev.m[12] = delta.x;
            prev.m[13] = delta.y;
            prev.m[14] = delta.z;
            if (follow) {
                const Vec3 arc = point(prev, shoulderRest_) - chord;
                for (int n : {carry_, light_}) {
                    if (n < 0) continue;
                    float* p = matrix(n);
                    p[12] += arc.x;
                    p[13] += arc.y;
                    p[14] += arc.z;
                }
                std::copy_n(matrix(carry_), 16, previous.front().m);
            }
        }
        // Move the existing light with the prop, including the thumper indicator.
        if (j.node == carry_ && light_ >= 0) {
            float inv[16], adjustment[16];
            if (mat4Inverse(next.m, inv)) {
                mat4Mul(prev.m, inv, adjustment);
                mat4Mul(adjustment, matrix(light_), matrix(light_));
            }
        }
        std::copy_n(prev.m, 16, m);
    }
    if (plant) for (int i = 0; i < 2; ++i) {
        const Limb& l = limbs_[i];
        Mat4& thigh = previous[l.first];
        Mat4& shin = previous[l.first + 1];
        Mat4& boot = previous[l.first + 2];
        const Vec3 hip = point(thigh, l.hip);
        const Vec3 pole = point(shin, l.knee) - hip;
        Vec3 ankle = contacts[i];
        ankle.y += soleHeight(l, boot);
        const float r = length(ankle - hip);
        if (r > leg_) ankle = hip + (ankle - hip) * (leg_ / r);
        const Vec3 knee = solveKnee(hip, ankle, l.upper, l.lower, pole, sideOf(i), clearance_.knee);
        thigh = segment(l.hip, l.knee, hip, knee);
        shin = segment(l.knee, l.ankle, knee, ankle);
        const Vec3 delta = ankle - point(boot, l.ankle);
        boot.m[12] += delta.x;
        boot.m[13] += delta.y;
        boot.m[14] += delta.z;
        std::copy_n(thigh.m, 16, matrix(l.thigh));
        std::copy_n(shin.m, 16, matrix(l.shin));
        std::copy_n(boot.m, 16, matrix(l.foot));
    }
    if (paired && t > 0 && (t < 1 || acting || !motion.locomotion() || motion.halfWidth_ > 0))
        fitSleeves(motion, matrix(0));
    // A changed head transform needs matching children. Only a private pose
    // is writable here, the finished action palette may be shared by a squad.
    if (t < 1 || acting) expression(motion, matrix(0));
    if (rotor_ >= 0 && hasTip_ && (paired || t < 1)) {
        // The carried load just moved with the planted hands. Use its
        // final frame and spin around the measured muzzle in bind space.
        // Integrate an exponential spin-up / coast in game time so pause,
        // stereo draws and the second pass for shadows do not advance it.
        const float dt = float(motion.last_.time - motion.rotorTime_);
        motion.rotorTime_ = motion.last_.time;
        const bool fire = (action == 2 || action == 6) && !motion.last_.bracing;
        if (dt > 0 && (fire || motion.rotorSpeed_ > 0)) {
            const float target = fire ? 1.f / .60f : 0;
            const float tau = fire ? .062f : .158f;
            const float change = (target - motion.rotorSpeed_) * (1 - std::exp(-dt / tau));
            motion.rotorPhase_ = cycle(motion.rotorPhase_ + target * dt - tau * change);
            motion.rotorSpeed_ += change;
            if (motion.rotorSpeed_ < .0001f) motion.rotorSpeed_ = 0;
        }
        const Mat4 turn = joint(tip_, tip_, 0, 0, -2 * kPi * motion.rotorPhase_);
        mat4Mul(matrix(carry_), turn.m, matrix(rotor_));
        if (paired && !links_.empty()) feed(matrix(0), motion.weight_);
    }
    return base;
}

}  // namespace d2k::render3d
