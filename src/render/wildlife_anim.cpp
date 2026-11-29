// Wildlife (render/wildlife.hpp): the animation - a mouse's hop in its phases, and the pose channels of every
// animal following its state (the primary motion straight from the phase, ears / tail / head on springs so they
// lag and settle). No World here: the sheet tool runs the same code.

#include "render/wildlife.hpp"

#include <algorithm>
#include <cmath>

namespace d2k::render {

namespace {

using wild::kPi;
using wild::mixf;
using wild::smooth;
using Critter = Wildlife::Critter;
using Hop = Wildlife::Hop;
using State = Wildlife::State;

// A mouse at rest: hip height over the ground, the body's pitch (it sits up on its haunches), the toes' place
// ahead of the hip joint.
constexpr float kStanceH = 1.22f, kStancePitch = 0.44f, kToe0 = 1.3f;
// Spare channels: where the head wants to look (yaw), how tall it wants to stand.
constexpr int kAuxLook = 21, kAuxTall = 22, kAuxSniff = 23;
static_assert(Wildlife::kMouseChannels <= kAuxLook, "the mouse's pose channels and its spare ones share Critter::ch");

float rnd01(Critter& c) {
    c.rng = c.rng * 1664525u + 1013904223u;
    return float((c.rng >> 8) & 0xFFFFFFu) / 16777216.0f;
}
float rndIn(Critter& c, float a, float b) { return a + (b - a) * rnd01(c); }

// A damped spring towards `target` (stiffness k, damping d), stepped finely enough for any frame time.
void spring(float& x, float& v, float target, float k, float d, float dt) {
    const int n = std::max(1, int(std::ceil(dt / 0.008f)));
    const float h = dt / float(n);
    for (int i = 0; i < n; ++i) {
        v += ((target - x) * k - v * d) * h;
        x += v * h;
    }
}
void ease(float& x, float target, float rate, float dt) { x += (target - x) * (1.0f - std::exp(-rate * dt)); }

// A smooth curve through n keys (times t ascending in 0..1, values v) at p.
float keys(float p, const float* t, const float* v, int n) {
    if (p <= t[0]) return v[0];
    if (p >= t[n - 1]) return v[n - 1];
    int i = 0;
    while (i + 2 < n && p > t[i + 1]) ++i;
    const float f = (p - t[i]) / (t[i + 1] - t[i]);
    const float v0 = v[std::max(0, i - 1)], v1 = v[i], v2 = v[i + 1], v3 = v[std::min(n - 1, i + 2)];
    const float f2 = f * f, f3 = f2 * f;
    return 0.5f * ((2 * v1) + (-v0 + v2) * f + (2 * v0 - 5 * v1 + 4 * v2 - v3) * f2 + (-v0 + 3 * v1 - 3 * v2 + v3) * f3);
}

float wrapAngle(float a) {
    while (a > kPi) a -= 2 * kPi;
    while (a < -kPi) a += 2 * kPi;
    return a;
}

void animateMouse(Critter& c, float dt, float time) {
    float* ch = c.ch;
    const float p = std::clamp(c.hopT, 0.0f, 1.0f);
    const bool alert = c.state == State::Alert, flee = c.state == State::Flee, burrow = c.state == State::Burrow,
               emerge = c.state == State::Emerge;

    // Idle habits: a look-around, a spell of sitting tall, ear twitches, sniffing.
    if (c.hop == Hop::None && (c.state == State::Idle || c.state == State::Move)) {
        if ((c.habit[0] -= dt) <= 0) {
            c.habit[0] = rndIn(c, 0.7f, 2.6f);
            ch[kAuxLook] = rnd01(c) < 0.3f ? 0.0f : rndIn(c, -0.85f, 0.85f);
        }
        if ((c.habit[2] -= dt) <= 0) {
            const bool up = ch[kAuxTall] < 0.5f && c.state == State::Idle;
            ch[kAuxTall] = up ? 1.0f : 0.0f;
            c.habit[2] = up ? rndIn(c, 0.9f, 2.0f) : rndIn(c, 3.0f, 8.0f);
        }
        if ((c.habit[1] -= dt) <= 0) {
            c.habit[1] = rndIn(c, 0.5f, 2.2f);
            c.chv[rnd01(c) < 0.5f ? 0 : 1] += rndIn(c, 4.0f, 9.0f) * (rnd01(c) < 0.7f ? 1.0f : -1.0f);
        }
        if ((c.habit[3] -= dt) <= 0) {
            c.habit[3] = rndIn(c, 1.2f, 3.5f);
            ch[kAuxSniff] = rndIn(c, 0.5f, 1.1f);  // a burst of sniffing this long
        }
    } else if (c.hop != Hop::None || flee || burrow) {
        ch[kAuxTall] = 0;
        ch[kAuxLook] = 0;
    }
    if (alert) {
        ch[kAuxTall] = 1;
        ch[kAuxLook] = std::clamp(wrapAngle(std::atan2(c.lookY - c.y, c.lookX - c.x) - c.heading), -1.25f, 1.25f);
    }
    ch[kAuxSniff] = std::max(0.0f, ch[kAuxSniff] - dt);
    ease(ch[Wildlife::kTall], c.hop == Hop::None && !burrow && !emerge ? ch[kAuxTall] : 0.0f, alert ? 9.0f : 5.0f, dt);
    const float tall = ch[Wildlife::kTall];

    // The primary motion, straight from the hop's phase.
    float hipX = 0, hipH = kStanceH + 0.42f * tall, pitch = kStancePitch + 0.55f * tall, toeX = kToe0, toeY = 0, footUp = 0,
          squash = 0, arms = 0;
    float tailLift = -0.45f - 0.2f * tall, tailCurl = 0.3f, earBack = alert ? 0.02f : 0.2f, headPitch = -0.08f;
    switch (c.hop) {
    case Hop::None:
        // breathing; the hindquarters shift a little
        squash = 0.05f * std::sin(time * 9.0f + float(c.seed & 31));
        break;
    case Hop::Crouch: {
        const float e = smooth(0, 1, p);
        hipH = mixf(kStanceH, 0.9f, e);
        hipX = 0.15f * e;
        pitch = mixf(kStancePitch, 0.2f, e);
        squash = 0.6f * e;
        tailLift = mixf(-0.45f, 0.1f, e);
        earBack = 0.3f;
    } break;
    case Hop::Push: {
        const float e = p * p;
        hipH = mixf(0.9f, 3.25f, e);
        hipX = mixf(0.15f, 1.1f, e);
        pitch = mixf(0.2f, 0.62f, e);
        squash = mixf(0.6f, -0.75f, e);
        footUp = 1.15f * e;
        tailLift = 0.45f;
        tailCurl = 0.5f;
        earBack = 0.95f;  // the ears stay behind as the head shoots up
    } break;
    case Hop::Air: {
        hipH = mixf(3.25f, 2.25f, p);
        hipX = mixf(1.1f, -0.5f, p);
        static const float kt[5] = {0.0f, 0.22f, 0.5f, 0.8f, 1.0f};
        static const float kp[5] = {0.62f, 0.52f, 0.24f, 0.02f, -0.04f};
        static const float kx[5] = {0.25f, -1.75f, -0.55f, 1.15f, 1.85f};   // the toes from the hip joint: trailing,
        static const float ky[5] = {-3.25f, -2.05f, -1.45f, -1.8f, -2.25f};  // tucked, reaching for the ground
        static const float kf[5] = {1.15f, 1.3f, 0.9f, 0.2f, 0.12f};
        static const float ks[5] = {-0.75f, -0.4f, 0.2f, -0.1f, -0.3f};
        pitch = keys(p, kt, kp, 5);
        toeX = hipX + keys(p, kt, kx, 5);
        toeY = hipH + keys(p, kt, ky, 5);
        footUp = keys(p, kt, kf, 5);
        squash = keys(p, kt, ks, 5);
        tailLift = mixf(0.5f, 0.85f, smooth(0.35f, 0.9f, p));  // the tail swings up as the nose comes down
        tailCurl = 0.7f;
        earBack = flee ? 1.2f : mixf(0.75f, 0.4f, p);
        headPitch = 0.04f;
        arms = 0.35f * smooth(0.6f, 1.0f, p);
    } break;
    case Hop::Land: {
        const float a = smooth(0.0f, 0.42f, p), b = smooth(0.42f, 1.0f, p);
        hipX = mixf(mixf(-0.5f, 0.2f, a), 0.0f, b);
        hipH = mixf(mixf(2.25f, 0.92f, a), kStanceH, b);
        pitch = mixf(mixf(-0.04f, 0.2f, a), kStancePitch, b);
        squash = mixf(mixf(-0.3f, 0.8f, a), 0.0f, b);
        footUp = mixf(0.12f, 0.0f, a);
        tailLift = mixf(-0.3f, -0.45f, b);  // whips down behind the landing
        tailCurl = 0.45f;
        earBack = mixf(-0.25f, 0.2f, b);    // and the ears flop forward
        arms = 0.5f * (1.0f - b);
        headPitch = mixf(-0.2f, -0.08f, b);
    } break;
    }
    if (burrow) {
        // Head down, the forepaws scrabbling, the hind feet kicking the sand back.
        const float e = smooth(0.0f, 0.28f, c.age);
        pitch = mixf(pitch, -0.62f, e);
        hipH = mixf(hipH, 1.45f, e);
        hipX = mixf(hipX, 0.25f, e);
        arms = e;
        headPitch = mixf(headPitch, -0.75f, e);
        earBack = 1.25f;
        tailLift = -0.4f;  // (the tail stays on the sand and slides in after it: wildlife_models.cpp)
        tailCurl = 0.2f;
        ch[Wildlife::kDig] += dt * 9.0f;
        ch[Wildlife::kKick] += dt * 5.5f * smooth(0.2f, 0.5f, c.sink);
    } else if (emerge) {
        // Nose first, then a look round with only head and ears out of the sand.
        const float e = smooth(0.25f, 0.9f, c.sink);
        pitch = mixf(pitch, 0.95f, e);
        hipH = mixf(hipH, 1.3f, e);
        headPitch = mixf(headPitch, 0.1f, e);
        earBack = mixf(0.05f, 0.9f, smooth(0.6f, 0.95f, c.sink));
        arms = 0.6f * e;
        tailLift = mixf(tailLift, -0.2f, e);
    }
    ch[Wildlife::kHipX] = hipX;
    ch[Wildlife::kHipH] = hipH;
    ch[Wildlife::kBodyPitch] = pitch;
    ch[Wildlife::kToeX] = toeX;
    ch[Wildlife::kToeY] = toeY;
    ch[Wildlife::kFootUp] = footUp;
    ch[Wildlife::kSquash] = squash;
    ease(ch[Wildlife::kArms], arms, 22.0f, dt);

    // Secondary motion on springs: ears, tail, head.
    spring(ch[Wildlife::kEarL], c.chv[0], earBack, 240.0f, 13.0f, dt);
    spring(ch[Wildlife::kEarR], c.chv[1], earBack, 210.0f, 12.0f, dt);
    ease(ch[Wildlife::kEarTurn], alert ? 1.0f : 0.0f, 8.0f, dt);
    spring(ch[Wildlife::kTailLift], c.chv[2], tailLift, 150.0f, 15.0f, dt);
    spring(ch[Wildlife::kTailCurl], c.chv[3], tailCurl, 90.0f, 14.0f, dt);
    const float swayT = c.hop == Hop::None ? 0.55f * std::sin(time * 0.45f + float(c.seed >> 5 & 63) * 0.1f) : flee ? 0.25f * std::sin(time * 9.0f) : 0.1f;
    spring(ch[Wildlife::kTailSway], c.chv[4], swayT, 60.0f, 11.0f, dt);
    const float sniff = ch[kAuxSniff] > 0 ? 0.06f * std::sin(time * 38.0f) : 0.0f;
    spring(ch[Wildlife::kHeadPitch], c.chv[5], headPitch + sniff, 220.0f, 22.0f, dt);
    spring(ch[Wildlife::kHeadYaw], c.chv[6], c.hop == Hop::None && !burrow ? ch[kAuxLook] : 0.0f, alert ? 200.0f : 110.0f, alert ? 22.0f : 17.0f, dt);
}

void animateHawk(Critter& c, float dt, float time) {
    float* ch = c.ch;
    const bool flapping = c.beats > 0;
    ch[Wildlife::kFlapPhase] = c.flapT - std::floor(c.flapT);
    ease(ch[Wildlife::kFlapAmp], flapping ? 1.0f : 0.0f, flapping ? 9.0f : 4.5f, dt);
    const bool glide = c.state == State::Move || c.state == State::Burrow || c.state == State::Emerge;
    const float amp = ch[Wildlife::kFlapAmp];
    ease(ch[Wildlife::kFold], (glide ? 0.5f : 0.0f) * (1.0f - amp), 2.2f, dt);
    ease(ch[Wildlife::kTailSpread], std::clamp((glide ? 0.2f : 0.85f) + 0.35f * std::abs(c.bank) - 0.25f * amp, 0.0f, 1.0f), 2.5f, dt);
    ease(ch[Wildlife::kTailTwist], std::clamp(c.bank * 0.55f + 0.08f * std::sin(time * 1.7f + float(c.seed & 15)), -0.6f, 0.6f), 4.0f, dt);
    // It watches the ground on the inside of its circle, the head turning in small quick steps.
    const float scan = 0.35f * std::sin(time * 0.6f + float(c.seed & 31)) + 0.15f * std::sin(time * 1.9f);
    spring(ch[Wildlife::kHawkHeadYaw], c.chv[0], std::clamp(c.turn * 1.2f + scan, -0.8f, 0.8f), 60.0f, 13.0f, dt);
    spring(ch[Wildlife::kHawkHeadPitch], c.chv[1], -0.28f + 0.1f * std::sin(time * 0.43f), 60.0f, 13.0f, dt);
    ease(ch[Wildlife::kTipFlex], (glide ? 0.25f : 0.6f) + 0.08f * std::sin(time * 1.3f + float(c.seed & 7)), 3.0f, dt);
}

void animateBat(Critter& c, float dt, float time) {
    (void)time;
    float* ch = c.ch;
    ch[Wildlife::kBatPhase] = c.flapT - std::floor(c.flapT);
    ease(ch[Wildlife::kBatAmp], c.beats > 0 ? 1.0f : 0.25f, 14.0f, dt);
    ease(ch[Wildlife::kBatGlide], c.beats > 0 ? 0.0f : 1.0f, 12.0f, dt);
}

void animateScorpion(Critter& c, float dt, float time) {
    float* ch = c.ch;
    const bool alert = c.state == State::Alert, run = c.state == State::Flee, walk = c.state == State::Move || run;
    ch[Wildlife::kGait] = c.flapT;
    ease(ch[Wildlife::kStride], walk || c.state == State::Burrow || c.state == State::Emerge ? 1.0f : 0.0f, 9.0f, dt);
    const float ph = float(c.seed & 63) * 0.1f;
    spring(ch[Wildlife::kTailCurlS], c.chv[0], (alert ? 0.55f : run ? 0.8f : 1.0f) + 0.05f * std::sin(time * 0.9f + ph), 70.0f, 12.0f, dt);
    spring(ch[Wildlife::kTailSwayS], c.chv[1], (alert ? 0.22f * std::sin(time * 7.0f) : 0.12f * std::sin(time * 0.6f + ph)), 80.0f, 12.0f, dt);
    const float idleOpen = 0.35f + 0.2f * std::sin(time * 0.8f + ph);
    spring(ch[Wildlife::kClawL], c.chv[2], alert ? 0.95f : run ? 0.3f : idleOpen, 90.0f, 14.0f, dt);
    spring(ch[Wildlife::kClawR], c.chv[3], alert ? 0.95f : run ? 0.3f : 0.35f + 0.2f * std::sin(time * 0.67f + ph + 2.0f), 90.0f, 14.0f, dt);
    spring(ch[Wildlife::kClawRaise], c.chv[4], alert ? 1.0f : run ? 0.15f : 0.0f, 80.0f, 14.0f, dt);
    ease(ch[Wildlife::kBodyLift], alert || run ? 1.0f : 0.0f, 7.0f, dt);
}

}  // namespace

void Wildlife::beginHop(Critter& c, float tx, float ty, float height, float airSeconds, bool chained) {
    c.fx = c.x;
    c.fy = c.y;
    c.tx = tx;
    c.ty = ty;
    c.hopH = height;
    c.hopDir = std::atan2(ty - c.y, tx - c.x);
    c.airDur = std::max(0.08f, airSeconds);
    c.z = 0;
    c.hopT = 0;
    if (chained && c.hop == Hop::Land) {  // straight out of the landing's squash
        c.hop = Hop::Push;
        c.hopDur = 0.04f;
    } else {
        c.hop = Hop::Crouch;
        c.hopDur = chained ? 0.05f : 0.1f;
    }
}

bool Wildlife::stepHop(Critter& c, float dt) {
    if (c.hop == Hop::None) return false;
    while (dt > 0 && c.hop != Hop::None) {
        const float left = (1.0f - c.hopT) * c.hopDur;
        // (a chained hop leaves the landing at its deepest squash: the caller starts the next hop there)
        const float use = std::min(dt, left);
        c.hopT += use / c.hopDur;
        dt -= use;
        // It turns into the hop as it gathers itself and takes off.
        if (c.hop != Hop::Land) c.heading += wrapAngle(c.hopDir - c.heading) * (1.0f - std::exp(-use * 18.0f));
        if (c.hop == Hop::Air) {
            const float t = std::min(c.hopT, 1.0f);
            c.x = c.fx + (c.tx - c.fx) * t;
            c.y = c.fy + (c.ty - c.fy) * t;
            c.z = c.hopH * 4 * t * (1 - t);
        }
        if (c.hopT < 0.9999f) break;
        c.hopT = 0;
        switch (c.hop) {
        case Hop::Crouch:
            c.hop = Hop::Push;
            c.hopDur = 0.05f;
            break;
        case Hop::Push:
            c.hop = Hop::Air;
            c.hopDur = c.airDur;
            break;
        case Hop::Air:
            c.hop = Hop::Land;
            c.hopDur = 0.16f;
            c.x = c.tx;
            c.y = c.ty;
            c.z = 0;
            break;
        default:
            c.hop = Hop::None;
            break;
        }
    }
    return c.hop != Hop::None;
}

void Wildlife::animate(Critter& c, float dt, float time) {
    c.age += dt;
    switch (c.kind) {
    case Kind::Mouse: animateMouse(c, dt, time); break;
    case Kind::Hawk: animateHawk(c, dt, time); break;
    case Kind::Bat: animateBat(c, dt, time); break;
    case Kind::Scorpion: animateScorpion(c, dt, time); break;
    }
}

Wildlife::Critter Wildlife::make(Kind k, std::uint32_t seed) {
    Critter c;
    c.kind = k;
    c.seed = seed ? seed : 1;
    c.rng = c.seed * 2654435761u + 12345u;
    const float r = rnd01(c);
    switch (k) {
    case Kind::Mouse:
        c.size = 0.92f + 0.2f * r;
        c.ch[kHipH] = kStanceH;
        c.ch[kBodyPitch] = kStancePitch;
        c.ch[kToeX] = kToe0;
        c.ch[kEarL] = c.ch[kEarR] = 0.2f;
        c.ch[kTailLift] = -0.45f;
        c.ch[kTailCurl] = 0.3f;
        for (float& h : c.habit) h = rndIn(c, 0.3f, 2.5f);
        break;
    case Kind::Hawk:
        c.size = 0.95f + 0.15f * r;
        c.ch[kTailSpread] = 0.8f;
        c.ch[kTipFlex] = 0.6f;
        c.ch[kHawkHeadPitch] = -0.28f;
        c.speed = 34;
        break;
    case Kind::Bat:
        c.size = 0.9f + 0.25f * r;
        c.beats = 1;
        c.ch[kBatAmp] = 1;
        break;
    case Kind::Scorpion:
        c.size = 0.9f + 0.25f * r;
        c.ch[kTailCurlS] = 1;
        c.ch[kClawL] = c.ch[kClawR] = 0.4f;
        break;
    }
    return c;
}

}  // namespace d2k::render
