// Wildlife (render/wildlife.hpp): the animals' life - spawning in the view, behaviour, the sand they throw and the
// marks they leave. Render only: reads the World, never writes it; own RNG; no SDL drawing here (the meshes:
// wildlife_models.cpp, the animation: wildlife_anim.cpp, drawing: wildlife_2d.cpp and render3d/wildlife3d.cpp).

#include "render/wildlife.hpp"
#include "render/cloak.hpp"

#include "game/world.hpp"

#include <SDL3/SDL_log.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <string>

namespace d2k::render {

namespace {

constexpr float kPi = 3.14159265358979f;
namespace cf = game::cell_flags;

// A unit this near makes a mouse sit up and watch / run (world px; a cell is 32).
constexpr float kMouseAlert = 150.0f, kMouseFlee = 82.0f;
constexpr float kScorpAlert = 125.0f, kScorpFlee = 70.0f;
// The hawks roost when the lamps are this strong (dusk is 0.6, night 1) and come back below the second value.
constexpr float kHawkRoost = 0.8f, kHawkWake = 0.7f;
constexpr float kBatsOut = 0.45f, kBatsIn = 0.35f;

float wrapAngle(float a) {
    while (a > kPi) a -= 2 * kPi;
    while (a < -kPi) a += 2 * kPi;
    return a;
}
float smooth01(float a, float b, float x) {
    const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3 - 2 * t);
}
void ease(float& x, float target, float rate, float dt) { x += (target - x) * (1.0f - std::exp(-rate * dt)); }

}  // namespace

std::uint32_t Wildlife::rnd() {
    std::uint32_t x = rng_;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    return rng_ = x ? x : 0x9E3779B9u;
}

void Wildlife::reset() {
    c_.clear();
    grains_.clear();
    marks_.clear();
    clock_ = -1;
    fill_ = true;
    mapW_ = mapH_ = 0;
    time_ = 0;
}

bool Wildlife::blocked(const game::World& w, int cx, int cy) const {
    if (!w.inBounds(cx, cy)) return true;
    return (w.cell(cx, cy).flags & (cf::kBuilding | cf::kWall | cf::kConcrete | cf::kWorm)) != 0;
}

bool Wildlife::openSand(const game::World& w, int cx, int cy) const {
    if (blocked(w, cx, cy)) return false;
    const auto& c = w.cell(cx, cy);
    return (c.flags & cf::kSand) && (c.flags & cf::kDriveOn) && c.spice() == 0;
}

bool Wildlife::rockEdge(const game::World& w, int cx, int cy, int* crackX, int* crackY) const {
    if (blocked(w, cx, cy)) return false;
    const auto& c = w.cell(cx, cy);
    if ((c.flags & cf::kSand) || !(c.flags & cf::kWalkOn)) return false;
    static const int d[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
    for (const auto& o : d) {
        const int x = cx + o[0], y = cy + o[1];
        if (!w.inBounds(x, y)) continue;
        const std::uint32_t f = w.cell(x, y).flags;
        if (!(f & (cf::kWalkOn | cf::kDriveOn)) && !(f & (cf::kBuilding | cf::kWall))) {  // a cliff, not a building
            if (crackX) *crackX = x, *crackY = y;
            return true;
        }
    }
    return false;
}

bool Wildlife::clearCell(const game::World& w, int cx, int cy) const {
    if (!w.inBounds(cx, cy)) return false;
    return !shroud_ || (w.cell(cx, cy).shroud & 0xF) == 0;
}

bool Wildlife::groundVisible(const game::World& w, float x, float y, bool clearOnly) const {
    const int cx = int(std::floor(x / 32)), cy = int(std::floor(y / 32));
    if (!w.inBounds(cx, cy)) return false;
    if (!shroud_) return true;
    const int s = w.cell(cx, cy).shroud & 0xF;
    return clearOnly ? s == 0 : s != 1;
}

bool Wildlife::visible(const game::World& w, const Critter& c) const {
    if (c.alpha <= 0.01f) return false;
    if (flyer(c.kind)) return c.sink < 0.98f && groundVisible(w, c.x, c.y, false);
    const int cx = int(std::floor(c.x / 32)), cy = int(std::floor(c.y / 32));
    if (debug_ == 3) return groundVisible(w, c.x, c.y, true);
    return groundVisible(w, c.x, c.y, true) && !blocked(w, cx, cy);
}

bool Wildlife::inView(float x, float y, float margin) const {
    return x >= view_[0] - margin && y >= view_[1] - margin && x <= view_[2] + margin && y <= view_[3] + margin;
}

void Wildlife::gatherThreats(const game::World& w) {
    threats_.clear();
    combat_.clear();
    if (debug_ == 3) return;  // the close-up line-up stays calm
    constexpr float kMargin = 6 * 32;
    for (const auto& side : w.sides()) {
        for (int i = side.firstUnit; i >= 0; i = side.nextObject(i)) {
            const auto& u = side.units[std::size_t(i)];
            if (!u.alive || (u.flags & (game::unit_flags::kNotDrawn | game::unit_flags::kCarried | game::unit_flags::kFlying)) ||
                cloakedFrom(u, w.viewSide()))
                continue;
            const float x = float(u.posX) / 65536.0f, y = float(u.posY) / 65536.0f;
            if (inView(x, y, kMargin)) threats_.push_back({x, y});
        }
        for (int i = side.firstExplosion; i >= 0; i = side.nextObject(i)) {
            const auto& e = side.explosions[std::size_t(i)];
            if (!e.alive) continue;
            const float x = float(e.posX) / 65536.0f, y = float(e.posY) / 65536.0f;
            if (inView(x, y, kMargin)) threats_.push_back({x, y});
            if (combat_.size() < 512) combat_.push_back({x, y});
        }
        for (int i = side.firstBullet; i >= 0; i = side.nextObject(i)) {
            const auto& b = side.bullets[std::size_t(i)];
            if (!b.alive || combat_.size() >= 512) continue;
            combat_.push_back({float(b.posX) / 65536.0f, float(b.posY) / 65536.0f});
        }
    }
}

float Wildlife::nearestThreat(float x, float y, float& tx, float& ty) const {
    float best = 1e30f;
    for (const Pt& p : threats_) {
        const float d = (p.x - x) * (p.x - x) + (p.y - y) * (p.y - y);
        if (d < best) best = d, tx = p.x, ty = p.y;
    }
    return std::sqrt(best);
}

void Wildlife::addPuff(float x, float y, float z, float size, bool rock) {
    if (grains_.size() >= 220) return;
    Grain g;
    g.x = x + frand(-0.6f, 0.6f);
    g.y = y + frand(-0.6f, 0.6f);
    g.z = z;
    g.vx = frand(-2.5f, 2.5f) + 1.5f;  // a breath of wind
    g.vy = frand(-2.0f, 2.0f) + 0.6f;
    g.vz = frand(2.0f, 5.0f);
    g.life = frand(0.55f, 0.95f);
    g.size = size;
    g.puff = 1;
    g.rock = rock ? 1 : 0;
    grains_.push_back(g);
}

// Sand thrown backwards from under the animal: n grains fanning out behind it, up and away.
void Wildlife::spray(const Critter& c, float back, int n, float power, bool rock) {
    const float ch = std::cos(c.heading), sh = std::sin(c.heading);
    for (int i = 0; i < n && grains_.size() < 220; ++i) {
        const float a = c.heading + kPi + frand(-0.55f, 0.55f), sp = power * frand(0.55f, 1.25f);
        Grain g;
        g.x = c.x - ch * back + frand(-0.5f, 0.5f);
        g.y = c.y - sh * back + frand(-0.5f, 0.5f);
        g.z = 0.3f;
        g.vx = std::cos(a) * sp;
        g.vy = std::sin(a) * sp;
        g.vz = power * frand(0.8f, 1.5f);
        g.life = frand(0.35f, 0.7f);
        g.size = frand(0.18f, 0.36f) * scale(c);
        g.tone = frand() < 0.55f ? frand(0.5f, 0.7f) : frand(0.85f, 1.0f);
        g.rock = rock ? 1 : 0;
        grains_.push_back(g);
    }
}

void Wildlife::addMark(float x, float y, float heading, float size, int kind, float life) {
    if (marks_.size() >= 64) marks_.erase(marks_.begin());
    Mark m;
    m.x = x;
    m.y = y;
    m.heading = heading;
    m.size = size;
    m.kind = std::uint8_t(kind);
    m.life = life;
    marks_.push_back(m);
}

// A hop of `len` px in direction `dir` (the mouse turns into it as it takes off); on a cell that is not open sand it
// looks for another way.
bool Wildlife::hopTowards(const game::World& w, Critter& c, float dir, float len, float height, float air, bool chained) {
    for (int attempt = 0; attempt < 6; ++attempt) {
        const float hd = dir + (attempt == 0 ? 0.0f : frand(-1.1f, 1.1f) * float(attempt));
        const float nx = c.x + std::cos(hd) * len, ny = c.y + std::sin(hd) * len;
        if (debug_ == 3 || openSand(w, int(std::floor(nx / 32)), int(std::floor(ny / 32)))) {
            beginHop(c, nx, ny, height, air, chained);
            return true;
        }
    }
    return false;
}

void Wildlife::updateMouse(const game::World& w, Critter& c, float dt) {
    const int cx = int(std::floor(c.x / 32)), cy = int(std::floor(c.y / 32));
    if (debug_ != 3 && !openSand(w, cx, cy) && c.state != State::Burrow) {  // a building / concrete / spice under it: gone
        c.alpha = 0;
        return;
    }
    float tx = 0, ty = 0;
    const float d = nearestThreat(c.x, c.y, tx, ty);
    const bool calm = c.state == State::Idle || c.state == State::Move || c.state == State::Alert;
    auto flee = [&] {
        c.state = State::Flee;
        c.age = 0;
        c.timer = frand(0.8f, 1.4f);
        c.chain = true;
        c.lookX = tx, c.lookY = ty;
    };
    if (calm && d < kMouseFlee) {
        flee();
    } else if ((c.state == State::Idle || c.state == State::Move) && d < kMouseAlert && c.hop == Hop::None) {
        c.state = State::Alert;
        c.age = 0;
        c.timer = 0.6f;
    }
    if ((c.state == State::Alert || c.state == State::Flee) && d < 1e6f) c.lookX = tx, c.lookY = ty;

    const bool wasAir = c.hop == Hop::Air;
    stepHop(c, dt);
    if (wasAir && c.hop == Hop::Land) {  // touched down: prints, a little sand when it is in a hurry
        const float k = scale(c);
        addMark(c.x + std::cos(c.heading) * 1.2f * k, c.y + std::sin(c.heading) * 1.2f * k, c.heading, k, 1, 16.0f);
        if (c.state == State::Flee) {
            spray(c, -0.6f, 3, 9.0f, false);
            addPuff(c.x, c.y, 0.3f, 1.0f, false);
        }
    }
    // Out of the landing's squash straight into the next bound (running), or settled again.
    const bool ready = c.hop == Hop::None || (c.hop == Hop::Land && c.hopT >= 0.42f && c.chain);

    switch (c.state) {
    case State::Emerge: {
        // The sand heaves, the head comes out and looks round, then the rest follows with a hop.
        const float look = c.timer;  // how long it looks round first
        if (c.age < 0.3f) c.sink = 1.0f - 0.36f * smooth01(0.0f, 0.3f, c.age);
        else if (c.age < 0.3f + look) c.sink = 0.64f;
        else c.sink = 0.64f * (1.0f - smooth01(0.0f, 0.4f, c.age - 0.3f - look));
        if (c.pause > 0 && (c.pause -= dt) <= 0) spray(c, 0.5f, 4, 8.0f, false);
        if (d < kMouseFlee && c.sink > 0.5f) {  // something is coming: back down
            c.state = State::Burrow;
            c.age = 0.25f + 1.25f * c.sink;  // (the same slide, from where it is)
            break;
        }
        if (c.age >= 0.7f + look) {
            c.sink = 0;
            c.state = State::Idle;
            c.age = 0;
            c.timer = frand(0.5f, 1.5f);
            addMark(c.x, c.y, c.heading, scale(c), 0, 22.0f);
        }
    } break;
    case State::Idle:
        c.timer -= dt;
        if (c.timer <= 0 && c.hop == Hop::None) {
            if (debug_ != 3 && frand() < 0.1f) {  // now and then one goes back into its burrow by itself
                c.state = State::Burrow;
                c.age = 0;
                break;
            }
            c.state = State::Move;
            c.age = 0;
            c.heading = wrapAngle(c.heading);
            c.timer = frand(1.2f, 3.5f);  // how long it keeps hopping about
            c.pause = 0;
            c.chain = false;
        }
        break;
    case State::Move:
        c.timer -= dt;
        if (c.hop == Hop::None) {
            if (c.timer <= 0) {
                c.state = State::Idle;
                c.age = 0;
                c.timer = frand(1.5f, 5.0f);
            } else if ((c.pause -= dt) <= 0) {
                // (the first hop of a spell may go anywhere, the next ones keep roughly on)
                const float dir = c.heading + (c.age < 0.05f ? frand(-1.7f, 1.7f) : frand(-0.7f, 0.7f));
                c.chain = frand() < 0.35f;  // sometimes two or three hops in a row
                if (!hopTowards(w, c, dir, frand(4.5f, 7.5f), frand(1.0f, 1.6f), frand(0.19f, 0.24f), false)) {
                    c.state = State::Idle;
                    c.age = 0;
                    c.timer = frand(1.0f, 2.0f);
                }
                c.pause = frand(0.15f, 0.7f);
            }
        } else if (ready && c.chain) {
            c.chain = frand() < 0.5f;
            hopTowards(w, c, c.heading + frand(-0.4f, 0.4f), frand(4.5f, 7.0f), frand(1.0f, 1.5f), frand(0.19f, 0.23f), true);
        }
        break;
    case State::Alert:
        // Sitting tall, watching it (wildlife_anim.cpp turns head and ears to lookX / lookY).
        if (d > kMouseAlert + 24.0f) {
            if ((c.timer -= dt) <= 0) {
                c.state = State::Idle;
                c.age = 0;
                c.timer = frand(0.6f, 2.0f);
                c.group = 0;
            }
        } else {
            c.timer = 0.6f;
            // It will not sit with its back to the danger: a small hop round to face it.
            if (c.hop == Hop::None && c.age > 0.35f && std::abs(wrapAngle(std::atan2(ty - c.y, tx - c.x) - c.heading)) > 1.5f) {
                c.chain = false;
                hopTowards(w, c, std::atan2(ty - c.y, tx - c.x) + frand(-0.5f, 0.5f), 1.6f, 0.9f, 0.16f, false);
                c.age = 0;
            }
        }
        break;
    case State::Flee:
        c.timer -= dt;
        if (ready) {
            if (c.timer <= 0) {
                // Far enough: stop and look back - unless it is still close, or this is the second fright.
                if (d < 130.0f || c.group >= 1) {
                    if (c.hop == Hop::None) {
                        c.state = State::Burrow;
                        c.age = 0;
                    } else {
                        c.chain = false;  // (finish the landing first)
                    }
                } else if (c.hop == Hop::None) {
                    c.state = State::Alert;
                    c.age = 0;
                    c.timer = 0.6f;
                    c.group = 1;
                } else {
                    c.chain = false;
                }
            } else {
                // Away from the threat, with a jink.
                const float dir = (d < 260.0f ? std::atan2(c.y - ty, c.x - tx) : std::atan2(c.y - c.lookY, c.x - c.lookX)) + frand(-0.55f, 0.55f);
                c.chain = true;
                if (!hopTowards(w, c, dir, frand(12.0f, 16.5f), frand(2.1f, 2.9f), frand(0.19f, 0.22f), true)) {
                    c.timer = 0;  // cornered: down it goes
                    c.group = 1;
                    c.chain = false;
                }
            }
        }
        break;
    case State::Burrow: {
        // Head down, digging: the paws throw the sand back in bursts while it slides in.
        c.sink = smooth01(0.25f, 1.5f, c.age);
        if (c.age > 0.12f && c.age < 1.0f && (c.pause -= dt) <= 0) {
            c.pause = 0.11f;
            spray(c, 1.2f * scale(c) * (1.0f - c.sink), 5, 15.0f, false);
            if (frand() < 0.65f) addPuff(c.x - std::cos(c.heading) * 2.0f, c.y - std::sin(c.heading) * 2.0f, 0.5f, frand(1.5f, 2.2f), false);
        }
        if (c.age > 0.3f && !(c.tag & 2)) {  // the burrow's mouth and the fan of sand behind it grow as it digs
            c.tag |= 2;
            const float k = scale(c);
            addMark(c.x + std::cos(c.heading) * 1.6f * k, c.y + std::sin(c.heading) * 1.6f * k, c.heading, k, 0, 27.0f);
        }
        if (c.age >= 1.55f) c.alpha = 0;
    } break;
    }
}

void Wildlife::updateScorpion(const game::World& w, Critter& c, float dt) {
    const int cx = int(std::floor(c.x / 32)), cy = int(std::floor(c.y / 32));
    if (debug_ != 3 && blocked(w, cx, cy) && c.state != State::Burrow) {
        c.alpha = 0;
        return;
    }
    float tx = 0, ty = 0;
    const float d = nearestThreat(c.x, c.y, tx, ty);
    const bool calm = c.state == State::Idle || c.state == State::Move || c.state == State::Alert;
    if (calm && d < kScorpFlee) {
        // Into the crack: the cliff edge next to its cell (or the nearest one round it).
        int kx = -1, ky = -1;
        bool found = rockEdge(w, cx, cy, &kx, &ky);
        for (int r = 1; !found && r <= 2; ++r)
            for (int oy = -r; oy <= r && !found; ++oy)
                for (int ox = -r; ox <= r && !found; ++ox)
                    if (rockEdge(w, cx + ox, cy + oy, &kx, &ky)) found = true;
        c.state = State::Flee;
        c.age = 0;
        if (found) {
            // The point on the cliff's border closest to the scorpion.
            c.tx = std::clamp(c.x, float(kx * 32) - 1.0f, float(kx * 32 + 32) + 1.0f);
            c.ty = std::clamp(c.y, float(ky * 32) - 1.0f, float(ky * 32 + 32) + 1.0f);
        } else {
            c.tx = c.x + std::cos(c.heading) * 6.0f;
            c.ty = c.y + std::sin(c.heading) * 6.0f;
        }
        c.timer = 2.5f;
    } else if ((c.state == State::Idle || c.state == State::Move) && d < kScorpAlert) {
        c.state = State::Alert;
        c.age = 0;
        c.timer = 0.8f;
    }
    // Walks towards (tx, ty), turning as it goes; the legs' cycle follows the ground covered. True when there.
    auto walk = [&](float speed, float turnRate) {
        const float dx = c.tx - c.x, dy = c.ty - c.y, l = std::sqrt(dx * dx + dy * dy);
        if (l < 0.6f) return true;
        const float dh = std::clamp(wrapAngle(std::atan2(dy, dx) - c.heading), -dt * turnRate, dt * turnRate);
        c.heading += dh;
        // (it turns on the spot first when the goal is behind it)
        const float ahead = std::max(0.0f, std::cos(wrapAngle(std::atan2(dy, dx) - c.heading)));
        const float step = std::min(l, speed * dt * ahead);
        c.x += std::cos(c.heading) * step;
        c.y += std::sin(c.heading) * step;
        c.flapT += step / (1.53f * scale(c)) + std::abs(dh) * 0.55f;  // (a cycle carries the body stride / duty)
        return false;
    };
    switch (c.state) {
    case State::Emerge:
        c.sink = 1.0f - smooth01(0.0f, 0.6f, c.age);
        c.flapT += dt * 3.2f;
        if (c.age >= 0.6f) c.sink = 0, c.state = State::Idle, c.age = 0, c.timer = frand(1.0f, 3.0f);
        break;
    case State::Idle:
        c.timer -= dt;
        if (c.timer <= 0) {
            // A short walk over the rock nearby.
            for (int attempt = 0; attempt < 6; ++attempt) {
                const float a = frand(0, 2 * kPi), r = frand(10, 34);
                // (the staging keeps it round the place it was put)
                const float nx = debug_ == 3 ? c.cx + std::cos(a) * r * 0.4f : c.x + std::cos(a) * r;
                const float ny = debug_ == 3 ? c.cy + std::sin(a) * r * 0.4f : c.y + std::sin(a) * r;
                const int ncx = int(std::floor(nx / 32)), ncy = int(std::floor(ny / 32));
                if (debug_ == 3 || (w.inBounds(ncx, ncy) && !blocked(w, ncx, ncy) && !(w.cell(ncx, ncy).flags & cf::kSand) &&
                                    (w.cell(ncx, ncy).flags & cf::kWalkOn))) {
                    c.tx = nx;
                    c.ty = ny;
                    c.state = State::Move;
                    c.age = 0;
                    c.timer = 9;
                    break;
                }
            }
            if (c.state == State::Idle) c.timer = frand(1.0f, 3.0f);
        }
        break;
    case State::Move:
        c.timer -= dt;
        if (walk(6.5f, 2.2f) || c.timer <= 0) c.state = State::Idle, c.age = 0, c.timer = frand(2.5f, 8.0f);
        break;
    case State::Alert: {
        // Squares up to it: turns to face it, tail high, claws up and open.
        const float want = std::atan2(ty - c.y, tx - c.x);
        const float dh = std::clamp(wrapAngle(want - c.heading), -dt * 2.4f, dt * 2.4f);
        c.heading += dh;
        c.flapT += std::abs(dh) * 0.55f;
        if (d > kScorpAlert + 20.0f) {
            if ((c.timer -= dt) <= 0) c.state = State::Idle, c.age = 0, c.timer = frand(1.5f, 4.0f);
        } else {
            c.timer = 0.8f;
        }
    } break;
    case State::Flee:
        c.timer -= dt;
        if (walk(30.0f, 9.0f) || c.timer <= 0) {
            c.state = State::Burrow;
            c.age = 0;
            addPuff(c.x, c.y, 0.3f, 1.2f, true);
        }
        break;
    case State::Burrow:
        c.flapT += dt * 4.5f;
        c.sink = smooth01(0.0f, 0.45f, c.age);
        if (c.age >= 0.5f) c.alpha = 0;
        break;
    }
}

// A new thermal for a hawk: somewhere over the map, away from (awayX, awayY) when it is fleeing.
void Wildlife::pickThermal(const game::World& w, Critter& c, float awayX, float awayY, bool away) {
    const float mapW = float(w.width() * 32), mapH = float(w.height() * 32);
    float bx = c.cx, by = c.cy, best = -1e30f;
    for (int i = 0; i < 6; ++i) {
        const float x = frand(0.12f, 0.88f) * mapW, y = frand(0.12f, 0.88f) * mapH;
        const float fromHere = std::sqrt((x - c.x) * (x - c.x) + (y - c.y) * (y - c.y));
        // A few hundred px on; fleeing: far from the fighting, but not right across the map.
        const float score = away ? std::sqrt((x - awayX) * (x - awayX) + (y - awayY) * (y - awayY)) - 0.3f * fromHere
                                 : -std::abs(fromHere - 420.0f);
        if (score > best) best = score, bx = x, by = y;
    }
    c.cx = bx;
    c.cy = by;
    c.radius = frand(70, 120);
}

void Wildlife::updateHawk(const game::World& w, Critter& c, float dt) {
    const float mapW = float(w.width() * 32), mapH = float(w.height() * 32);
    // Fighting near it (shots and blasts within ~10 cells): it beats away to a thermal elsewhere.
    if (c.state == State::Idle || c.state == State::Move) {
        float px = 0, py = 0;
        int n = 0;
        for (const Pt& p : combat_) {
            const float dx = c.x - p.x, dy = c.y - p.y;
            if (dx * dx + dy * dy < 320.0f * 320.0f) px += p.x, py += p.y, ++n;
        }
        if (n > 0) {
            pickThermal(w, c, px / float(n), py / float(n), true);
            c.state = State::Flee;
            c.age = 0;
            c.beats = 6;
        }
    }
    // Night: it leaves over the nearest edge of the map; at dawn it comes back.
    const bool roostTime = night_ > kHawkRoost;
    if (roostTime && c.state != State::Burrow && c.state != State::Emerge) {
        const float l = c.x, r = mapW - c.x, t = c.y, b = mapH - c.y, m = std::min(std::min(l, r), std::min(t, b));
        c.cx = m == l ? -300.0f : m == r ? mapW + 300.0f : c.x;
        c.cy = m == t ? -300.0f : m == b ? mapH + 300.0f : c.y;
        c.state = State::Burrow;
        c.age = 0;
        c.beats = 5;
    } else if (!roostTime && night_ < kHawkWake && c.state == State::Burrow) {
        pickThermal(w, c, 0, 0, false);
        c.state = State::Emerge;
        c.age = 0;
        c.beats = 4;
    }

    float wantSpeed = 34.0f, wantHeading = c.heading;
    const float dx = c.cx - c.x, dy = c.cy - c.y, r = std::max(1.0f, std::sqrt(dx * dx + dy * dy));
    switch (c.state) {
    case State::Idle: {
        // Soaring: round the thermal at its radius, climbing; the thermal drifts with the wind.
        const float tx = c.dir * dy / r, ty = -c.dir * dx / r;  // (the tangent: the centre stays on the inside)
        const float e = std::clamp((r - c.radius) / c.radius * 1.5f, -0.9f, 0.9f);
        wantHeading = std::atan2(ty + dy / r * e, tx + dx / r * e);
        if (debug_ != 3) c.cruiseZ = std::min(134.0f, c.cruiseZ + 1.5f * dt);  // (the staging holds its height)
        c.cx = std::clamp(c.cx + 2.4f * dt, 0.1f * mapW, 0.9f * mapW);
        c.cy = std::clamp(c.cy + 1.1f * dt, 0.1f * mapH, 0.9f * mapH);
        c.timer -= dt;
        if (c.timer <= 0 || c.cruiseZ >= 133.5f) {
            pickThermal(w, c, 0, 0, false);
            c.state = State::Move;
            c.age = 0;
            c.beats = 3 + float(rnd() % 3);
        } else if ((c.pause -= dt) <= 0) {
            c.pause = frand(7.0f, 16.0f);
            c.beats = 3 + float(rnd() % 3);
        }
    } break;
    case State::Move:
    case State::Flee:
    case State::Emerge:
        // Gliding (or beating, in a hurry) to the next thermal; into its circle the way it comes.
        wantHeading = std::atan2(dy, dx);
        wantSpeed = c.state == State::Flee ? 58.0f : 46.0f;
        if (c.state == State::Flee && c.beats < 1.5f) c.beats = 3;
        if (c.state != State::Flee) c.cruiseZ = std::max(96.0f, c.cruiseZ - 2.0f * dt);
        if (r < c.radius * 1.6f) {
            const float cross = std::cos(c.heading) * dy - std::sin(c.heading) * dx;
            c.dir = cross > 0 ? 1.0f : -1.0f;
            c.state = State::Idle;
            c.age = 0;
            c.timer = frand(25.0f, 50.0f);
            c.pause = frand(4.0f, 10.0f);
        }
        break;
    case State::Burrow:
        wantHeading = std::atan2(dy, dx);
        wantSpeed = r < 40.0f ? 0.0f : 46.0f;  // (parked out there until dawn)
        if (c.beats < 0.5f && frand() < dt / 5.0f) c.beats = 3;
        break;
    case State::Alert:
        break;
    }
    const float want = std::clamp(wrapAngle(wantHeading - c.heading) * 2.2f, -1.25f, 1.25f);
    ease(c.turn, want, 2.6f, dt);
    c.heading = wrapAngle(c.heading + c.turn * dt);
    ease(c.speed, wantSpeed, 1.2f, dt);
    c.x += std::cos(c.heading) * c.speed * dt;
    c.y += std::sin(c.heading) * c.speed * dt;
    // It leans into its turns (a coordinated turn's bank), with a little unrest from the air.
    const float bank = std::atan(c.speed * c.turn / 27.0f) + 0.035f * std::sin(time_ * 2.3f + float(c.seed & 63)) +
                       0.02f * std::sin(time_ * 5.1f + float(c.seed >> 6 & 63));
    ease(c.bank, std::clamp(bank, -0.95f, 0.95f), 3.5f, dt);
    const bool flapping = c.beats > 0;
    ease(c.pitch, flapping ? 0.09f : c.state == State::Idle ? 0.03f : -0.05f, 2.0f, dt);
    ease(c.z, c.cruiseZ + 3.5f * std::sin(time_ * 0.31f + float(c.seed & 255)), 0.8f, dt);
    if (flapping) {
        const float before = std::floor(c.flapT);
        c.flapT += dt * 3.3f;
        if (std::floor(c.flapT) > before) c.beats -= 1.0f;
        if (c.beats <= 0) c.beats = 0, c.flapT = std::floor(c.flapT);
    }
    // Over the edge of the map it is gone (fading over the last cells), and back the same way.
    const float edge = std::min(std::min(c.x, mapW - c.x), std::min(c.y, mapH - c.y));
    c.alpha = std::clamp(edge / 64.0f, 0.0f, 1.0f);
}

void Wildlife::updateBat(const game::World& w, Critter& c, float dt) {
    (void)w;
    // Out of the crack, hunting in quick darts round the group's ground, back into the crack.
    c.timer -= dt;
    if ((c.timer <= 0 || night_ < kBatsIn) && c.state != State::Burrow && debug_ != 3) {
        c.state = State::Burrow;
        c.age = 0;
    }
    if (c.state == State::Emerge) {
        c.sink = 1.0f - smooth01(0.0f, 0.5f, c.age);
        if (c.age >= 0.5f) c.sink = 0, c.state = State::Move, c.age = 0;
    }
    float gx = c.tx, gy = c.ty, gz = c.cruiseZ;
    if (c.state == State::Burrow) {
        gx = c.fx, gy = c.fy, gz = 5.0f;  // home: the crack it came out of
        const float dh = std::sqrt((c.x - gx) * (c.x - gx) + (c.y - gy) * (c.y - gy));
        if (dh < 9.0f) {
            c.sink = std::min(1.0f, c.sink + dt / 0.35f);
            if (c.sink >= 1.0f) c.alpha = 0;
        }
    } else if ((c.pause -= dt) <= 0) {
        // A new point to dart at: somewhere in the hunting ground, at another height; now and then a short glide.
        const float a = frand(0, 2 * kPi), rr = std::sqrt(frand());
        c.tx = c.cx + std::cos(a) * rr * c.radius;
        c.ty = c.cy + std::sin(a) * rr * c.radius * 0.72f;
        c.cruiseZ = frand(11.0f, 27.0f);
        c.pause = frand(0.22f, 0.75f);
        c.beats = frand() < 0.14f ? 0.0f : 1.0f;
        c.speed = frand(50.0f, 74.0f);
        gx = c.tx, gy = c.ty, gz = c.cruiseZ;
    }
    const float dx = gx - c.x, dy = gy - c.y, l = std::max(1e-3f, std::sqrt(dx * dx + dy * dy));
    const float k = 1.0f - std::exp(-dt * 5.5f);
    const float ovx = c.vx, ovy = c.vy;
    c.vx += (dx / l * c.speed - c.vx) * k;
    c.vy += (dy / l * c.speed - c.vy) * k;
    c.x += c.vx * dt;
    c.y += c.vy * dt;
    ease(c.z, gz, 3.0f, dt);
    if (c.vx * c.vx + c.vy * c.vy > 1.0f) {
        const float nh = std::atan2(c.vy, c.vx);
        const float rate = dt > 1e-5f ? wrapAngle(nh - std::atan2(ovy, ovx)) / dt : 0.0f;
        ease(c.bank, std::clamp(rate * 0.22f, -1.0f, 1.0f), 9.0f, dt);
        c.heading = nh;
    }
    ease(c.pitch, std::clamp((gz - c.z) * 0.05f, -0.45f, 0.45f), 6.0f, dt);
    c.flapT += dt * (8.6f + 1.2f * std::sin(time_ * 3.0f + float(c.seed & 31)));
}

void Wildlife::spawn(const game::World& w, bool fill) {
    const int vx0 = std::max(0, int(std::floor(view_[0] / 32))), vy0 = std::max(0, int(std::floor(view_[1] / 32)));
    const int vx1 = std::min(w.width() - 1, int(std::floor(view_[2] / 32))), vy1 = std::min(w.height() - 1, int(std::floor(view_[3] / 32)));
    if (vx1 < vx0 || vy1 < vy0) return;
    const int cells = (vx1 - vx0 + 1) * (vy1 - vy0 + 1);
    const float midX = (view_[0] + view_[2]) * 0.5f, midY = (view_[1] + view_[3]) * 0.5f;
    int mice = 0, scorps = 0;
    std::vector<int> groups;
    for (const Critter& c : c_) {
        if (c.kind == Kind::Mouse) ++mice;
        else if (c.kind == Kind::Scorpion) ++scorps;
        else if (c.kind == Kind::Bat && c.state != State::Burrow && std::find(groups.begin(), groups.end(), c.group) == groups.end())
            groups.push_back(c.group);
    }
    int batGroups = int(groups.size());
    const int wantMice = debug_ ? 6 : std::clamp(cells / 240, 1, 5);
    const int wantScorps = debug_ ? 2 : std::clamp(cells / 700, 0, 2);
    const int wantBats = night_ > kBatsOut ? (cells > 2500 ? 2 : 1) : 0;
    // A random cell of the view (debug: within ~5 cells of its centre).
    // D2K_WILDLIFE_DEBUG=2: the mice in a ring round the view's centre (put a unit's route through it: it scares them
    // off - the evidence recordings).
    const bool ring = debug_ == 2;
    auto pick = [&](int& cx, int& cy) {
        if (ring) {
            const float a = frand(0, 2 * kPi), r = frand(20, 70);
            cx = std::clamp(int(std::floor((midX + std::cos(a) * r) / 32)), 0, w.width() - 1);
            cy = std::clamp(int(std::floor((midY + std::sin(a) * r) / 32)), 0, w.height() - 1);
        } else if (debug_) {
            cx = std::clamp(int(std::floor(midX / 32)) + int(frand(-5, 6)), 0, w.width() - 1);
            cy = std::clamp(int(std::floor(midY / 32)) + int(frand(-4, 5)), 0, w.height() - 1);
        } else {
            cx = vx0 + int(frand() * float(vx1 - vx0 + 1));
            cy = vy0 + int(frand() * float(vy1 - vy0 + 1));
        }
    };
    auto quiet = [&](float x, float y, float r) {
        float tx, ty;
        return nearestThreat(x, y, tx, ty) > r;
    };
    auto apart = [&](Kind k, float x, float y, float r) {
        for (const Critter& c : c_)
            if (c.kind == k && (c.x - x) * (c.x - x) + (c.y - y) * (c.y - y) < r * r) return false;
        return true;
    };
    auto settle = [&](Critter& c) {
        for (int i = 0; i < 20; ++i) animate(c, 0.03f, time_);
        c.age = 0;
    };
    const int rounds = fill ? 6 : 1;
    for (int round = 0; round < rounds; ++round) {
        if (mice < wantMice) {
            for (int a = 0; a < 14; ++a) {
                int cx, cy;
                pick(cx, cy);
                float x = float(cx * 32) + frand(4, 28), y = float(cy * 32) + frand(4, 28);
                if (ring) {  // exactly on the ring
                    const float an = std::atan2(y - midY, x - midX), r = frand(20, 70);
                    x = midX + std::cos(an) * r;
                    y = midY + std::sin(an) * r;
                    cx = int(std::floor(x / 32));
                    cy = int(std::floor(y / 32));
                }
                if (!openSand(w, cx, cy) || !clearCell(w, cx, cy) || !quiet(x, y, ring ? 86.0f : kMouseAlert + 20.0f) ||
                    !apart(Kind::Mouse, x, y, ring ? 24.0f : 48.0f))
                    continue;
                Critter c = make(Kind::Mouse, rnd());
                c.x = x;
                c.y = y;
                c.heading = frand(-kPi, kPi);
                c.group = 0;  // (mice: how often it has been frightened)
                if (fill) {
                    c.state = State::Idle;
                    c.timer = frand(0.2f, 3.0f);
                    settle(c);
                } else {
                    c.state = State::Emerge;
                    c.sink = 1;
                    c.timer = frand(0.5f, 1.3f);
                    c.pause = 0.05f;
                    addPuff(x, y, 0.2f, 1.2f, false);
                }
                c_.push_back(c);
                ++mice;
                break;
            }
        }
        if (scorps < wantScorps) {
            for (int a = 0; a < 18; ++a) {
                int cx, cy;
                pick(cx, cy);
                int kx = 0, ky = 0;
                if (!rockEdge(w, cx, cy, &kx, &ky) || !clearCell(w, cx, cy)) continue;
                // Out of the crack: at the cliff side of the cell.
                const float x = float(cx * 32) + 16 + float(kx - cx) * 11 + frand(-6, 6);
                const float y = float(cy * 32) + 16 + float(ky - cy) * 11 + frand(-6, 6);
                if (!quiet(x, y, kScorpAlert + 10.0f) || !apart(Kind::Scorpion, x, y, 96)) continue;
                Critter c = make(Kind::Scorpion, rnd());
                c.x = x;
                c.y = y;
                c.heading = std::atan2(float(cy - ky), float(cx - kx)) + frand(-0.6f, 0.6f);
                c.state = fill ? State::Idle : State::Emerge;
                c.sink = fill ? 0.0f : 1.0f;
                c.timer = frand(0.5f, 3.0f);
                c.flapT = frand(0, 1);
                if (fill) settle(c);
                else addPuff(x, y, 0.2f, 1.0f, true);
                c_.push_back(c);
                ++scorps;
                break;
            }
        }
        if (batGroups < wantBats) {
            for (int a = 0; a < 24; ++a) {
                int cx, cy;
                pick(cx, cy);
                int kx = 0, ky = 0;
                if (!rockEdge(w, cx, cy, &kx, &ky) || !clearCell(w, cx, cy)) continue;
                const int group = nextGroup_++;
                const int nb = 3 + int(frand() * 3);
                const float gx = float(cx * 32 + 16), gy = float(cy * 32 + 16), life = frand(25, 45);
                // (their crack: the cliff side of the cell)
                const float hx = gx + float(kx - cx) * 13, hy = gy + float(ky - cy) * 13;
                for (int i = 0; i < nb; ++i) {
                    Critter c = make(Kind::Bat, rnd());
                    c.group = group;
                    c.cx = gx;
                    c.cy = gy;
                    c.radius = frand(26, 40);
                    c.fx = hx;
                    c.fy = hy;
                    c.x = fill ? gx + frand(-20, 20) : hx;
                    c.y = fill ? gy + frand(-14, 14) : hy;
                    c.z = fill ? frand(12, 24) : 5.0f;
                    c.cruiseZ = c.z;
                    c.tx = c.x, c.ty = c.y;
                    c.flapT = frand(0, 1);
                    c.speed = 60;
                    c.state = fill ? State::Move : State::Emerge;
                    c.sink = fill ? 0.0f : 1.0f;
                    c.age = fill ? 0.0f : -0.25f * float(i);  // (they come out one after another)
                    c.timer = life + frand(0, 4);
                    c_.push_back(c);
                }
                ++batGroups;
                break;
            }
        }
    }
}

void Wildlife::update(const game::World& w, double seconds, const float view[4], float night, bool shroud) {
    if (w.width() != mapW_ || w.height() != mapH_ || seconds < clock_ - 1.0) {
        reset();
        mapW_ = w.width();
        mapH_ = w.height();
        // Seeded per map (its size and a sample of its cells), never from the game's RNG.
        std::uint32_t h = 2166136261u ^ std::uint32_t(mapW_ * 977 + mapH_);
        for (int i = 0; i < 64 && mapW_ > 0 && mapH_ > 0; ++i) {
            const int x = (i * 37) % mapW_, y = (i * 53) % mapH_;
            h = (h ^ w.cell(x, y).tile) * 16777619u;
        }
        rng_ = h ? h : 1;
        static const int dbg = [] {
            const char* e = std::getenv("D2K_WILDLIFE_DEBUG");
            return e && e[0] >= '1' && e[0] <= '3' ? e[0] - '0' : 0;
        }();
        debug_ = dbg;
    }
    const float dt = clock_ < 0 ? 0.0f : float(std::clamp(seconds - clock_, 0.0, 0.1));
    clock_ = seconds;
    time_ += dt;
    night_ = night;
    shroud_ = shroud;
    // A jump of the view (minimap click, a load): populate the new view at once instead of letting them emerge.
    const float ow = view_[2] - view_[0];
    if (std::abs(view[0] - view_[0]) > ow * 0.6f || std::abs(view[1] - view_[1]) > (view_[3] - view_[1]) * 0.6f) fill_ = true;
    for (int i = 0; i < 4; ++i) view_[i] = view[i];
    gatherThreats(w);
    const float midX = (view_[0] + view_[2]) * 0.5f, midY = (view_[1] + view_[3]) * 0.5f;
    // The staging (D2K_WILDLIFE_DEBUG=3): D2K_WILDLIFE_SHOW=mouse,scorpion,hawk,bat picks the kinds of the line-up
    // (default: all but the bats by day).
    static const std::string show = [] {
        const char* e = std::getenv("D2K_WILDLIFE_SHOW");
        return std::string(e ? e : "");
    }();
    auto shown = [&](const char* kind, bool byDefault) { return show.empty() ? byDefault : show.find(kind) != std::string::npos; };

    // The hawks: one, two on the large maps (global, not tied to the view).
    const int wantHawks = debug_ == 3 ? (shown("hawk", true) ? 1 : 0) : w.width() * w.height() >= 9000 ? 2 : 1;
    int hawks = 0;
    for (const Critter& c : c_) hawks += c.kind == Kind::Hawk;
    while (hawks < wantHawks) {
        Critter c = make(Kind::Hawk, rnd());
        const float mapW = float(w.width() * 32), mapH = float(w.height() * 32);
        if (debug_ && hawks == 0) {  // right over the view's centre (2D draws it up the screen by its height)
            c.radius = debug_ == 3 ? 58.0f : 75.0f;
            c.cruiseZ = debug_ == 3 ? 60.0f : 110.0f;
            if (const char* e = std::getenv("D2K_WILDLIFE_HAWK_Z"); e && debug_ == 3) c.cruiseZ = std::clamp(float(std::atof(e)), 6.0f, 140.0f);
            c.cx = midX;
            c.cy = midY + (debug_ == 3 ? 0.0f : c.cruiseZ * 0.7f);
            c.timer = 1e9f;
        } else {
            c.cx = frand(0.2f, 0.8f) * mapW;
            c.cy = frand(0.2f, 0.8f) * mapH;
            c.radius = frand(70, 120);
            c.cruiseZ = frand(100, 125);
            c.timer = frand(15, 45);
        }
        const float a = frand(0, 2 * kPi);
        c.dir = frand() < 0.5f ? -1.0f : 1.0f;
        c.x = c.cx + std::cos(a) * c.radius;
        c.y = c.cy + std::sin(a) * c.radius;
        c.z = c.cruiseZ;
        c.heading = a + c.dir * kPi * 0.5f;
        c.turn = c.dir * 34.0f / c.radius;
        c.bank = std::atan(34.0f * c.turn / 27.0f);
        c.pause = frand(3.0f, 9.0f);
        c.state = State::Idle;
        if (night_ > kHawkRoost && debug_ != 3) {  // a night start: roosting beyond the edge already
            c.state = State::Burrow;
            c.cx = -300.0f, c.cy = c.y;
            c.x = -300.0f;
            c.alpha = 0;
        }
        for (int i = 0; i < 20; ++i) animate(c, 0.05f, time_);
        c_.push_back(c);
        ++hawks;
    }

    if (debug_ == 3) {
        // The close-up line-up (D2K_WILDLIFE_DEBUG=3): one of each kind round the view's centre, whatever the ground;
        // the first mouse runs through its whole repertoire in a loop (D2K_WILDLIFE_ACT picks one act).
        if (fill_) {
            c_.erase(std::remove_if(c_.begin(), c_.end(), [](const Critter& c) { return c.kind != Kind::Hawk; }), c_.end());
            auto put = [&](Kind k, float ox, float oy, float heading) {
                Critter c = make(k, rnd());
                c.x = c.cx = midX + ox;
                c.y = c.cy = midY + oy;
                c.heading = heading;
                c.timer = 1e9f;
                for (int i = 0; i < 20; ++i) animate(c, 0.03f, time_);
                c.age = 0;
                c_.push_back(c);
                return c_.size() - 1;
            };
            if (shown("mouse", true)) {
                c_[put(Kind::Mouse, -8.0f, 3.0f, 0.5f)].tag = 1;
                if (!std::getenv("D2K_WILDLIFE_ACT") || std::string(std::getenv("D2K_WILDLIFE_ACT")) != "hop") put(Kind::Mouse, 9.0f, -6.0f, 2.4f);
            }
            showT_ = 0;
            if (shown("scorpion", true)) {
                put(Kind::Scorpion, 10.0f, 9.0f, -2.2f);
                c_[put(Kind::Scorpion, -15.0f, -9.0f, 0.3f)].tag = 1;
            }
            for (int i = 0; i < 4 && shown("bat", night_ > 0.3f); ++i) {
                const std::size_t b = put(Kind::Bat, frand(-10, 10), frand(-8, 8), 0);
                Critter& c = c_[b];
                c.cx = midX, c.cy = midY, c.radius = 26;
                c.fx = midX, c.fy = midY;
                c.z = c.cruiseZ = frand(12, 22);
                c.tx = c.x, c.ty = c.y;
                c.state = State::Move;
                c.speed = 60;
                c.flapT = frand(0, 1);
            }
            fill_ = false;
        }
        // The show: the actor mouse (tag 1) hops about, is startled, flees, digs in, and a new one comes out.
        // D2K_WILDLIFE_ACT=hop|flee|dig|alert|still picks one act instead of the whole round.
        static const std::string act = [] {
            const char* e = std::getenv("D2K_WILDLIFE_ACT");
            return std::string(e ? e : "");
        }();
        bool actor = false;
        for (Critter& c : c_) {
            if (c.kind != Kind::Mouse) continue;
            if (!(c.tag & 1)) {  // the bystander: sits and looks about (hops about in the "hop" act)
                if (act != "hop" && c.state == State::Idle) c.timer = 9;
                continue;
            }
            actor = true;
            showT_ += dt;
            const float awayX = c.x - std::cos(c.heading) * 70.0f, awayY = c.y - std::sin(c.heading) * 70.0f;
            auto startle = [&] {
                c.state = State::Flee, c.age = 0, c.timer = 1.0f, c.chain = true, c.group = 1;
                c.lookX = awayX, c.lookY = awayY;
            };
            if (act == "hop") {  // round a ring of six points, a sniff between the hops
                static int point = 0;
                if (c.state == State::Idle) c.timer = 9;
                if (c.state == State::Idle && c.hop == Hop::None && (c.pause -= dt) <= 0) {
                    point = (point + 1) % 6;
                    const float a = float(point) * kPi / 3.0f;
                    beginHop(c, midX - 2.0f + std::cos(a) * 10.0f, midY + 2.0f + std::sin(a) * 7.0f, 1.5f, 0.24f, false);
                    c.pause = 0.5f;
                }
            } else if (act == "still") {
                if (c.state == State::Idle) c.timer = 9;
            } else if (act == "alert") {
                if (c.state == State::Idle || c.state == State::Move) c.state = State::Alert, c.age = 0;
                if (c.state == State::Alert) c.timer = 1.0f, c.lookX = midX + 60.0f, c.lookY = midY - 80.0f;
            } else if (act == "dig") {
                if (c.state == State::Idle && c.hop == Hop::None && showT_ > 1.0f) c.state = State::Burrow, c.age = 0, c.pause = 0;
            } else if (act == "flee") {
                if (c.state == State::Idle && c.hop == Hop::None && showT_ > 0.8f) startle();
            } else {
                if (showT_ > 4.0f && showT_ < 6.0f && (c.state == State::Idle || c.state == State::Move) && c.hop == Hop::None)
                    c.state = State::Alert, c.age = 0;
                if (c.state == State::Alert) c.timer = 1.0f, c.lookX = midX + 70.0f, c.lookY = midY - 60.0f;
                if (showT_ >= 6.0f && c.state == State::Alert && c.hop == Hop::None) startle();
            }
        }
        // The second scorpion takes a walk and squares up to something now and then.
        for (Critter& c : c_) {
            if (c.kind != Kind::Scorpion || !(c.tag & 1)) continue;
            const float t = std::fmod(time_, 9.0f);
            if (t > 5.0f && t < 7.5f && (c.state == State::Idle || c.state == State::Move)) c.state = State::Alert, c.age = 0;
            if (c.state == State::Alert) c.timer = t < 7.5f ? 0.5f : 0.0f;
            else if (c.state == State::Idle) c.timer = std::min(c.timer, 0.5f);
        }
        if (!actor && shown("mouse", true) && (spawnTimer_ -= dt) <= 0) {  // the next one digs itself out near the centre
            Critter c = make(Kind::Mouse, rnd());
            c.tag = 1;
            c.x = midX + frand(-12, 2);
            c.y = midY + frand(-5, 7);
            c.heading = frand(-0.6f, 0.9f);
            c.state = State::Emerge;
            c.sink = 1;
            c.timer = 0.9f;
            c.pause = 0.05f;
            c_.push_back(c);
            spawnTimer_ = 1.2f;
            showT_ = 0;
        }
    } else {
        spawnTimer_ -= dt;
        if (fill_ || spawnTimer_ <= 0) {
            spawn(w, fill_);
            fill_ = false;
            spawnTimer_ = frand(1.5f, 3.5f);
        }
    }

    for (Critter& c : c_) {
        switch (c.kind) {
        case Kind::Mouse: updateMouse(w, c, dt); break;
        case Kind::Scorpion: updateScorpion(w, c, dt); break;
        case Kind::Hawk: updateHawk(w, c, dt); break;
        case Kind::Bat: updateBat(w, c, dt); break;
        }
        animate(c, dt, time_);
    }
    // Gone: burrowed, back in the crack, or far out of the view (ground animals and bats).
    constexpr float kKeep = 6 * 32;
    c_.erase(std::remove_if(c_.begin(), c_.end(),
                            [&](const Critter& c) {
                                if (c.kind == Kind::Hawk) return false;
                                if (debug_ == 3) return c.alpha <= 0.0f && c.kind != Kind::Bat;
                                if (c.kind == Kind::Bat) return c.alpha <= 0.0f || !inView(c.cx, c.cy, kKeep);
                                return c.alpha <= 0.0f || !inView(c.x, c.y, kKeep);
                            }),
             c_.end());
    static const bool logOn = std::getenv("D2K_WILDLIFE_LOG") != nullptr;
    if (debug_ || logOn) {  // D2K_WILDLIFE_DEBUG / D2K_WILDLIFE_LOG=1: a line every 2 s (LOG: with where they are)
        static float logT = 0;
        if ((logT -= dt) <= 0) {
            logT = 2;
            int n[4] = {};
            for (const Critter& c : c_) ++n[int(c.kind)];
            SDL_Log("Wildlife: %d mice, %d hawks, %d bats, %d scorpions; %zu grains; view %.0f,%.0f..%.0f,%.0f; night %.2f", n[0], n[1],
                    n[2], n[3], grains_.size(), view_[0], view_[1], view_[2], view_[3], night_);
            if (logOn)
                for (const Critter& c : c_)
                    SDL_Log("Wildlife:   %s at %.0f,%.0f (cell %d,%d) z %.0f state %d", c.kind == Kind::Mouse ? "mouse" : c.kind == Kind::Hawk ? "hawk"
                                                                                       : c.kind == Kind::Bat ? "bat" : "scorpion",
                            c.x, c.y, int(c.x / 32), int(c.y / 32), c.z, int(c.state));
        }
    }
    // The sand in the air: grains fall, puffs drift and thin out.
    for (Grain& g : grains_) {
        g.age += dt;
        g.x += g.vx * dt;
        g.y += g.vy * dt;
        g.z += g.vz * dt;
        if (g.puff) {
            g.vz *= std::exp(-dt * 2.5f);
            g.vx *= std::exp(-dt * 1.2f);
            g.vy *= std::exp(-dt * 1.2f);
        } else {
            g.vz -= 70.0f * dt;
            if (g.z <= 0) g.z = 0, g.age = g.life;
        }
    }
    grains_.erase(std::remove_if(grains_.begin(), grains_.end(), [](const Grain& g) { return g.age >= g.life; }), grains_.end());
    for (Mark& m : marks_) m.age += dt;
    marks_.erase(std::remove_if(marks_.begin(), marks_.end(), [](const Mark& m) { return m.age >= m.life; }), marks_.end());
}

}  // namespace d2k::render
