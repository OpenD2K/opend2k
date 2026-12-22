// A travelling bridge crane for the optional on-site look. The hook
// follows an actual part of the building when the model offers one.
// Nothing is added to the object pools or to the collision grid.
#include "render/site_crane.hpp"

#include "formats/model3d.hpp"

#include <algorithm>
#include <cassert>
#include <cmath>

namespace d2k::render::site {
namespace {

float ease(float a, float b, float t) {
    t = std::clamp((t - a) / (b - a), 0.f, 1.f);
    return t * t * (3.f - 2.f * t);
}

float scale(const Layout& l) {
    return std::clamp(std::min(l.width, l.depth) / 78.f, .61f, 1.08f);
}

}  // namespace

bool canLift(const Layout& l, const Lift& f) {
    const float k = scale(l);
    return f.duration > .02f && f.start >= .32f && f.start + f.duration <= .74f &&
           f.drop > 0 && f.top > 0 && std::abs(f.x) < l.width * .5f - 10 * k &&
           std::abs(f.z) < l.depth * .5f - 8 * k;
}

float hoistHeight(const Lift& f, float p) {
    // Match the easing and final bounce in model_vs (AssembleMotion::Lower).
    const float s = std::clamp((p - f.start) / f.duration, 0.f, 1.f);
    const float bounce = .07f * std::sin(std::clamp((s - .7f) / .3f, 0.f, 1.f) * 3.14159265f);
    return f.top - f.height * .4f * (1.f - ease(0, .35f, s)) + f.drop * (std::pow(1.f - s, 2.2f) + bounce);
}

Pose pose(const Layout& l, float p) {
    Pose r;
    if (!(p > 0 && p < 1) || l.width < 8 || l.depth < 8) return r;
    auto put = [&](Piece piece, float x, float y, float z, float sx, float sy, float sz) {
        if (std::min({sx, sy, sz}) < .0001f) return;
        assert(r.count < int(r.items.size()));
        r.items[r.count++] = {piece, x, y, z, sx, sy, sz};
    };
    const float k = scale(l), half = .5f * l.width, run = l.depth * .5f - 8 * k;
    const auto& a = l.lift;
    const bool load = canLift(l, a);
    const float arrival = load ? a.start : .52f, seat = load ? a.start + a.duration : .66f;
    const float tx = load ? a.x : 0, tz = load ? a.z : 0;
    const float peak = std::max(l.roof + 19 * k, load ? a.top + a.drop + 12 * k : 0.f);
    // The carriers deliver the folded bridge from the far edge and
    // unroll the tracks and the four courses of the levelling mat.
    // The mat draws back under the plinth as the walls take its weight.
    const float edge = .5f * l.depth;
    const float dock = std::min(run, .19f * l.depth);
    const float z0 = -edge + (edge - dock) * ease(0, .15f, p);
    const float z1 = dock + (edge - dock) * ease(.875f, 1, p);
    const float z = std::lerp(std::lerp(z0, tz, ease(.15f, arrival, p)), z1, ease(seat, .894f, p));
    const float retract = 1 - ease(.92f, 1, p);
    const float ground = ease(0, .05f, p) * retract;
    const float base = std::clamp((edge - std::abs(z)) / (7.5f * k), 0.f, 1.f);
    const float extension = ease(.078f, .212f, p) * (1 - ease(.861f, .932f, p));
    const float railY = .36f + k * ground, foot = railY + 3.f * k * base;
    const float track = ease(0, .106f, p) * (1 - ease(.912f, 1, p));
    const float sill = ease(.041f, .137f, p) * (1 - ease(.87f, .957f, p));
    const float trackZ = (p < .5f ? -1 : 1) * (1 - track) * edge;
    for (int j = 0; j < 4; ++j) {
        const float start = .014f + .029f * j;
        const float w = ease(start, start + .054f, p) * (1 - ease(.24f + start, .40f + start, p));
        put(Piece::Mat, 0, .035f, edge * (.5f * j - .75f), (l.width - 4.8f * k) * w, w, edge * .493f);
    }
    const float h = (peak - foot) * extension;
    const float bridge = ease(.212f, .292f, p) * (1 - ease(.785f, .86f, p));
    // The girders meet above the roof and slide into their own caps
    // before the masts fold. No cross member descends through a wall.
    for (float sign : {-1.f, 1.f}) {
        const float x = sign * half;
        for (float end : {-1.f, 1.f})
            put(Piece::Sill, x * (1 - .5f * sill), .36f, trackZ + end * (l.depth * .5f - 1.8f * k) * track,
                half * sill, k * ground, k);
        put(Piece::Rail, x, .36f, trackZ, k, k * ground, l.depth * track);
        put(Piece::Cart, x, railY, z, k * base, k * base, k * base);
        put(Piece::Mast, x, foot, z, k * base, h * .55f, k * base);
        put(Piece::Piston, x, foot + .53f * h, z, k * base, h * .47f, k * base);
        put(Piece::Cap, x, foot + h, z, k * base, k * base, k * base);
        put(Piece::Truss, x * (1 - .5f * bridge), peak, z, half * bridge, k, k);
    }
    const float head = ease(.29f, .32f, p) * (1 - ease(.755f, .788f, p));
    if (head > .001f) {
        const float x = std::lerp(0.f, tx, ease(.29f, arrival, p)) * (1 - ease(seat, .773f, p));
        const float target = load ? hoistHeight(a, p) : l.roof + 1.5f * k;
        const float slack = ease(.29f, arrival, p) * (1 - ease(seat, .78f, p));
        const float block = peak - 6.f * k;
        const float low = std::min(std::lerp(block, target, slack), block);
        const float s = k * head;
        put(Piece::Winch, x, peak, z, s, s, s);
        put(Piece::Line, x, low + 1.8f * s, z, s, peak - low - 2.6f * s, s);
        put(Piece::Yoke, x, low, z, s, s, s);
    }
    return r;
}

Pose spritePose(const Layout& l, float p, float front) {
    auto frame = pose(l, p);
    const float reach = ease(.31f, .47f, p) * (1 - ease(.62f, .755f, p));
    if (reach <= 0) return frame;
    float shift = 0;
    for (int i = 0; i < frame.count; ++i) {
        const auto& a = frame.items[i];
        if (a.piece == Piece::Line) {
            // Extend the ropes to the edge of the newly revealed panel.
            // Keep the pulley and crossbar clear as a tall roof seats.
            const float edgeY = (a.z - front + 1.f) / kProjection;
            const float y0 = a.y - 1.8f * a.sx;
            shift = std::clamp(edgeY - y0, -y0, std::max(0.f, a.sy - 2.f * a.sx)) * reach;
        }
    }
    for (int i = 0; i < frame.count; ++i) {
        auto& a = frame.items[i];
        if (a.piece != Piece::Winch && a.piece != Piece::Line && a.piece != Piece::Yoke) continue;
        a.x -= l.width * reach / 12;
        if (a.piece != Piece::Winch) a.y += shift;
        if (a.piece == Piece::Line) a.sy -= shift;
    }
    return frame;
}

float panel(float u, float reveal) {
    // Six prefabricated sections, the two middle ones first. A course
    // locks in before the next, with a short overlap between courses.
    constexpr float delay[] = {.15f, .09f, 0, .055f, .11f, .19f};
    const int i = std::clamp(int(u * 6), 0, 5);
    float h = 0;
    for (int j = 0; j < 3; ++j) {
        const float t0 = .27f * float(j) + delay[i];
        h += ease(t0, t0 + .27f, reveal);
    }
    return h / 3;
}

namespace {

constexpr unsigned iron = 0x403932, recess = 0x251f1e, steel = 0x847b70, bright = 0xc3b7a5;
constexpr unsigned enamel = 0xc47933, brass = 0xe6a24e, oxide = 0x8e4829, edge = 0xf0cd88;
constexpr unsigned lamp = 0xffe6ac, blue = 0xb9f9ff, paint = 0xc6b493;

struct P { float x, y, z; };

// The longer members have a unit length on the sliding axis.
// Split the kit into rigid pieces once. Each draw only positions them.
struct Builder {
    formats::MeshPart& out;
    void quad(unsigned c, P a, P b, P d, P e) {
        const P u{b.x - a.x, b.y - a.y, b.z - a.z}, v{e.x - a.x, e.y - a.y, e.z - a.z};
        const P n{u.y * v.z - u.z * v.y, u.z * v.x - u.x * v.z, u.x * v.y - u.y * v.x};
        const float h = std::sqrt(n.x * n.x + n.y * n.y + n.z * n.z);
        for (auto p : {a, b, d, a, d, e}) {
            formats::MeshVertex w;
            w.pos[0] = p.x;
            w.pos[1] = p.y;
            w.pos[2] = p.z;
            w.nrm[0] = n.x / h;
            w.nrm[1] = n.y / h;
            w.nrm[2] = n.z / h;
            w.lit = (c == lamp || c == blue) ? 0.f : 1.f;
            w.textured = 0;
            w.metal = c == steel || c == bright ? .68f : .32f;
            w.gloss = c == bright ? .56f : .19f;
            w.house = c == paint ? .86f : 0.f;
            for (int i = 0; i < 3; ++i) w.rgba[i] = float((c >> ((2 - i) * 8)) & 255) / 255.f;
            out.tris.push_back(w);
        }
    }

    // Centre in XZ and height above the bottom face. Optional rake for braces.
    void box(unsigned c, float x, float y, float z, float w, float h, float d, float rake = 0) {
        const float x0 = x - w * .5f, x1 = x + w * .5f, z0 = z - d * .5f, z1 = z + d * .5f;
        const P a{x0, y, z1}, b{x1, y, z1}, f{x1, y, z0}, g{x0, y, z0};
        const P j{x0 + rake, y + h, z1}, k{x1 + rake, y + h, z1}, l{x1 + rake, y + h, z0}, m{x0 + rake, y + h, z0};
        quad(c, a, b, k, j);
        quad(c, b, f, l, k);
        quad(c, f, g, m, l);
        quad(c, g, a, j, m);
        quad(c, j, k, l, m);
        quad(c, g, f, b, a);
    }

    void tube(unsigned c, float x, float y, float z, float r, float h) {
        constexpr float u[] = {1, .707107f, 0, -.707107f, -1, -.707107f, 0, .707107f, 1, .707107f, 0};
        for (int i = 0; i < 8; ++i) {
            const P a{x + r * u[i], y, z + r * u[i + 2]}, b{x + r * u[i + 1], y, z + r * u[i + 3]};
            quad(c, a, b, {b.x, y + h, b.z}, {a.x, y + h, a.z});
        }
    }
};

}  // namespace

formats::Model3D makeCrane() {
    formats::Model3D kit;
    kit.name = "construction gantry";
    kit.bodyPoses.resize(std::size_t(Piece::Count));
    auto piece = [&](Piece p) { return Builder{kit.bodyPoses[std::size_t(p)]}; };
    {
        auto m = piece(Piece::Sill);
        m.box(iron, 0, 0, 0, 1, .52f, 3.4f);
        m.box(steel, 0, .52f, 0, 1, .21f, 2.4f);
        for (int i = -4; i <= 4; ++i)
            m.box((i & 1) ? enamel : iron, i * .11f, .73f, .32f, .09f, .15f, 1.15f);
    }
    {
        auto m = piece(Piece::Rail);
        m.box(recess, 0, 0, 0, 4.65f, .46f, 1);
        for (float s : {-1.f, 1.f}) {
            m.box(steel, s * 1.4f, .46f, 0, .9f, .53f, 1);
            m.box(bright, s * 1.4f, .99f, 0, .52f, .12f, 1);
        }
        for (int i = -3; i <= 3; ++i) m.box(iron, 0, .46f, .14f * i, 1.8f, .3f, .024f);
    }
    {
        // Ribbed steel load spreaders. Only the leading edges pass
        // above the building plane. The front-to-back order of the four
        // courses remains the same on a 1 by 1 turret and a large port.
        auto m = piece(Piece::Mat);
        m.box(iron, 0, 0, 0, 1, .055f, 1);
        for (float s : {-1.f, 1.f}) {
            m.box(0x756653, .244f*s, .055f, 0, .477f, .025f, .95f);
            m.box(steel, .244f*s, .08f, .021f, .451f, .02f, .805f);
            m.box(recess, .403f*s, .10f, 0, .026f, .03f, .777f);
            m.box(brass, .403f*s, .13f, -.24f, .018f, .02f, .198f);
            for (float t : {-1.f, 1.f})
                m.box(0x9b8973, .21f*s, .10f, .313f*t, .313f, .012f, .041f);
        }
        m.box(bright, 0, .06f, .39f, .006f, .04f, .12f);
    }
    {
        auto m = piece(Piece::Cart);
        for (float s : {-1.f, 1.f}) {
            // The dark side treads straddle the rail. Recessed wheel
            // hubs, return shoes, side skirts and painted service covers.
            m.box(recess, 3.08f * s, -.87f, 0, 2.45f, 2.67f, 12.35f);
            m.box(iron, 3.08f * s, -.21f, 0, 2.46f, 1.96f, 13.42f);
            m.box(oxide, 3.07f * s, 1.8f, 0, 2.67f, .35f, 12.25f);
            m.box(enamel, 3.06f * s, 2.15f, 0, 2.31f, .46f, 11.91f);
            m.box(paint, 3.06f * s, 2.61f, -3.2f, 2.30f, .12f, 2.42f);
            for (int i = -3; i <= 3; ++i) {
                m.box(steel, 4.344f * s, -.22f, 1.61f * i, .18f, 1.1f, 1.28f);
                m.box(iron, 4.46f * s, .05f, 1.61f * i, .09f, .58f, .62f);
                m.box(iron, 4.335f * s, -.67f, 1.71f * i, .15f, .33f, 1.51f);
            }
            m.box(brass, 3.11f * s, .16f, 6.73f, 1.7f, .98f, .37f);
            m.box(lamp, 3.11f * s, .54f, 6.94f, 1.35f, .36f, .14f);
        }
        m.box(iron, 0, .12f, 0, 5.2f, 2.25f, 13);
        m.box(oxide, 0, 2.37f, 0, 5.9f, .65f, 13.5f);
        for (float s : {-1.f, 1.f}) {
            m.box(enamel, 0, .37f, s * 5.64f, 5.6f, 1.85f, 2.9f);
            m.box(steel, 0, 2.77f, s * 4.44f, 4.5f, 1.8f, 3.8f);
            for (int i = -1; i <= 1; ++i)
                m.box(recess, 1.15f * i, 4.59f, s * 4.44f, .59f, .16f, 2.6f);
            m.box(lamp, 0, 1.4f, s * 7.12f, 3, .48f, .16f);
        }
    }
    {
        auto m = piece(Piece::Mast);
        m.box(recess, 0, .02f, 0, 3.6f, .91f, 3.3f);
        for (float s : {-1.f, 1.f}) {
            m.box(enamel, s * 1.84f, 0, 0, .81f, .96f, 4.9f);
            m.box(steel, 0, .04f, s * 1.82f, .8f, .87f, .48f);
            m.box(edge, s * 1.84f, .08f, 2.49f, .24f, .84f, .16f);
        }
        for (int j = 0; j < 5; ++j) {
            const float p = .02f + j * .18f;
            m.box(j == 4 ? brass : iron, 0, p, 0, 4.85f, .027f, 5.12f);
        }
        m.box(oxide, 0, .91f, 0, 4.93f, .085f, 5.37f);
        m.box(steel, 0, .98f, 0, 5.08f, .02f, 5.6f);
    }
    {
        auto m = piece(Piece::Piston);
        m.tube(bright, 0, 0, 0, 1.35f, 1);
        for (float s : {-1.f, 1.f}) m.box(iron, s * 1.4f, 0, 0, .31f, 1, 2.82f);
        m.box(oxide, 0, .88f, 0, 3.5f, .12f, 3.5f);
    }
    {
        auto m = piece(Piece::Cap);
        m.box(iron, 0, -1, 0, 5, 6, 6.5f);
        m.box(enamel, 0, -.6f, 0, 5.6f, 4.3f, 7.8f);
        m.box(brass, 0, 3.7f, 0, 5.6f, 1.25f, 7.2f);
        m.box(iron, 0, 4.95f, 0, 5.88f, .57f, 7.43f);
        m.box(paint, 0, 5.52f, .09f, 4.26f, .24f, 5.84f);
        for (float s : {-1.f, 1.f}) {
            m.box(iron, 0, 1.27f, s * 3.98f, 4.6f, 2.11f, .58f);
            m.box(lamp, 0, 1.78f, s * 4.28f, 3.2f, .85f, .15f);
        }
    }
    {
        // One half span. Recessed flanges, open Warren truss and a top rail.
        auto m = piece(Piece::Truss);
        for (float s : {-1.f, 1.f}) {
            m.box(iron, 0, 0, 1.41f * s, 1, .72f, .93f);
            m.box(enamel, 0, 3.8f, 1.41f * s, 1, .87f, 1.13f);
            for (int i = 0; i < 8; ++i) {
                const float end = (i & 1) ? .119f : 0;
                m.box(i & 1 ? oxide : brass, i * .12f + end - .48f, .68f, 1.4f * s, .027f, 3.17f, .8f,
                      i & 1 ? -.119f : .119f);
            }
        }
        for (int i = 0; i <= 4; ++i) m.box(steel, -.48f + i * .24f, 3.8f, 0, .038f, .54f, 2.26f);
        m.box(bright, 0, 4.65f, .97f, 1, .27f, .66f);
        m.box(iron, 0, 4.65f, -.97f, 1, .27f, .66f);
    }
    {
        auto m = piece(Piece::Winch);
        m.box(recess, 0, -1.32f, 0, 9.02f, 1.36f, 5.2f);
        m.box(iron, 0, 4.93f, 0, 12, 1.f, 6.82f);
        m.box(enamel, 0, 5.93f, -.2f, 9.9f, 1.71f, 5.38f);
        for (int j = -2; j <= 2; ++j) m.box(iron, j * 1.55f, 7.64f, -.3f, .79f, .16f, 3.3f);
        for (float s : {-1.f, 1.f}) {
            m.box(oxide, 0, -.94f, s * 2.97f, 10.11f, 6.f, 1.7f);
            m.box(brass, 0, -.63f, s * 3.93f, 9.5f, 4.88f, .35f);
            m.box(iron, 0, .52f, s * 4.15f, 6.62f, 2.88f, .31f);
            m.box(blue, 0, .88f, s * 4.32f, 4.22f, .73f, .12f);
        }
    }
    {
        auto m = piece(Piece::Line);
        for (float s : {-1.f, 1.f}) {
            m.box(iron, s * 3.53f, 0, .41f, .47f, 1, .51f);
            m.box(steel, s * 3.53f, 0, -.44f, .33f, 1, .31f);
        }
    }
    {
        auto m = piece(Piece::Yoke);
        m.box(recess, 0, .08f, 0, 10, .94f, 3.35f);
        m.box(enamel, 0, 1.02f, 0, 10.24f, 1.38f, 2.72f);
        m.box(steel, 0, 2.4f, 0, 10.6f, .37f, 2.98f);
        for (float s : {-1.f, 1.f}) {
            m.box(iron, 4.4f * s, 0, 0, 1.86f, 1.f, 4.47f);
            m.box(lamp, 4.37f * s, .61f, 2.27f, 1.37f, .41f, .23f);
        }
        for (int i = -2; i <= 2; ++i) m.box(iron, 1.78f * i - .28f, 1.02f, 1.42f, .69f, 1.38f, .19f, .59f);
    }
    return kit;
}
}  // namespace d2k::render::site
