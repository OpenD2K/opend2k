// On-site building animation. No renderer or mission files needed.
#include "formats/model3d.hpp"
#include "render/site_crane.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>
#include <cstdio>

namespace {
int errors;
#define CHECK(test) do { if (!(test)) { if (++errors <= 10) std::fprintf(stderr, "%d: %s\n", __LINE__, #test); } } while (false)
using namespace d2k::render::site;

void motion() {
    // Includes small turrets, a 4 by 2 port, rectangular footprints,
    // a tall tower and a low hangar in both directions. The counter
    // alone decides the pose, including when a sale runs backwards.
    for (float w : {32.f, 64.f, 96.f, 128.f}) for (float d : {32.f, 64.f, 128.f})
        for (float roof : {4.f, 24.f, 96.f, 160.f}) {
            const Layout b{w, d, roof};
            CHECK(pose(b, 0).count == 0);
            CHECK(pose(b, 1).count == 0);
            CHECK(pose(b, -1).count == 0);
            const auto peak = pose(b, .5f);
            CHECK(peak.count > 10);
            float last = -1;
            for (int i = 1; i < 1000; ++i) {
                const float p = i * .001f;
                const auto f = pose(b, p);
                CHECK(f.count <= int(f.items.size()));
                int feet = 0, rails = 0, beams = 0;
                for (int n = 0; n < f.count; ++n) {
                    const auto& a = f.items[n];
                    CHECK(std::isfinite(a.x + a.y + a.z + a.sx + a.sy + a.sz));
                    CHECK(a.sx > 0 && a.sy > 0 && a.sz > 0);
                    CHECK(a.y >= 0);
                    if (a.piece == Piece::Cart) {
                        ++feet;
                        CHECK(std::abs(a.x) >= w * .5f - 1.f);
                        CHECK(std::abs(a.z) <= .5f * d);
                    }
                    if (a.piece == Piece::Rail) ++rails;
                    if (a.piece == Piece::Truss) {
                        ++beams;
                        CHECK(a.y > roof);
                    }
                    if (a.piece == Piece::Yoke) {
                        CHECK(a.y > roof);
                        if (last > 0) CHECK(std::abs(last - a.y) < 3);
                        last = a.y;
                    }
                }
                CHECK(feet == 0 || (feet == 2 && rails == 2));
                CHECK(beams == 0 || (beams == 2 && feet == 2));
            }
        }
}

void lift() {
    const Layout a{96, 96, 50, {12, 45, -9, .4f, .18f, 20, 12}};
    bool seen = false;
    for (const auto& k : pose(a, .58f).items) {
        if (k.piece != Piece::Yoke) continue;
        seen = true;
        CHECK(std::abs(k.x - 12) < .02f && std::abs(k.z + 9) < .02f);
        CHECK(std::abs(k.y - 45) < .1f);
    }
    CHECK(seen);
    CHECK(hoistHeight(a.lift, .4f) > hoistHeight(a.lift, .48f));
    CHECK(hoistHeight(a.lift, .48f) > hoistHeight(a.lift, .56f));
    // The hoist must clear the beam at retraction. It cannot
    // follow a load outside the platform or after dismantling.
    CHECK(canLift(a, a.lift));
    auto bad = a.lift;
    bad.x = 93;
    CHECK(!canLift(a, bad));
    bad = a.lift;
    bad.start = .8f;
    CHECK(!canLift(a, bad));
}

void roofWindow() {
    // The highest factory roofs seat in the last tenth of the
    // normal assembly. The bridge has to stay up until they land.
    for (auto [start, duration] : {std::pair{.80f, .10f}, {.74f, .16f}, {.75f, .12f}}) {
        const float u = std::round(start * 255) / 255;
        const float v = std::round(duration * 255) / 255;
        const Layout l{96, 64, 42, {-3, 42, 16, siteTime(u), siteTime(u + v) - siteTime(u), 24, 12}};
        CHECK(canLift(l, l.lift));
        for (int j = 0; j <= 100; ++j) {
            const float s = j * .01f;
            const float p = siteTime(u + v * s);
            CHECK(std::abs(meshTime(p) - (u + v * s)) < 1e-5f);
            const auto poseAt = pose(l, p);
            bool connected = false;
            for (int i = 0; i < poseAt.count; ++i) {
                const auto& a = poseAt.items[i];
                if (a.piece == Piece::Yoke && std::abs(a.y - hoistHeight(l.lift, p)) < .01f &&
                    std::abs(a.x + 3) < .02f && std::abs(a.z - 16) < .02f)
                    connected = true;
            }
            if (!connected) { CHECK(connected); break; }
        }
    }
    CHECK(meshTime(.05f) == 0.f);
    CHECK(meshTime(.97f) == 1.f);
}

void delivery() {
    // At ground level the two carriers roll onto the rear of the site,
    // part company with their loads and take the lifting bridge forward.
    for (float w : {32.f, 96.f}) for (float d : {32.f, 64.f, 96.f, 128.f}) {
        const Layout l{w,d,56};
        auto position = [&l](float p) {
            for (const auto& a : pose(l, p).items)
                if (a.piece == Piece::Cart) return a.z;
            return 500.f;
        };
        CHECK(position(.03f) < position(.12f) - .18f*d);
        CHECK(position(.91f) > position(.8f));
        CHECK(position(.15f) < 0);
        const auto opened = pose(l, .168f);
        int mats = 0;
        for (const auto& a : opened.items)
            if (a.piece == Piece::Mat) {
                ++mats;
                CHECK(a.y < .5f && a.sx > w * .78f);
                CHECK(a.sz > .23f*d && std::abs(a.z) + a.sz * .5f <= .5f*d + .01f);
            }
        CHECK(mats == 4);
        for (const auto& a : pose(l, .7f).items) CHECK(a.piece != Piece::Mat);
        for (int i = 1; i < 999; ++i) {
            const float p = .001f * i;
            CHECK(std::abs(position(p + .001f) - position(p)) < 3);
            for (const auto& a : pose(l, p).items) if (a.piece == Piece::Cart)
                CHECK(std::abs(a.z) + 7.3f * a.sz <= .5f*d + .1f);
        }
    }
}

void projectedWork() {
    // At halfway the sprite is only partly seated. At the welding
    // stroke the bottom of the yoke follows the active left panel.
    for (float w : {32.f, 96.f}) for (float depth : {32.f, 64.f}) {
        const Layout l{w, depth, 52};
        for (int step = 1; step <= 99; ++step) {
            const float p = step / 100.f;
            const float edge = 27 - p * 70;
            const auto pose2d = spritePose(l, p, edge);
            const Instance *yoke = nullptr, *line = nullptr, *winch = nullptr;
            for (const auto& a : pose2d.items) {
                if (a.piece == Piece::Line) line = &a;
                if (a.piece == Piece::Yoke) yoke = &a;
                if (a.piece == Piece::Winch) winch = &a;
            }
            if (!yoke) continue;
            CHECK(line && winch);
            if (!line || !winch) continue;
            CHECK(yoke->x == line->x && line->x == winch->x && line->z == winch->z);
            CHECK(std::abs(line->y + line->sy + .8f * line->sx - winch->y) < .02f);
            CHECK(std::abs(yoke->y + 1.8f * yoke->sx - line->y) < .02f);
            if (p >= .48f && p <= .6f) {
                CHECK(std::abs(yoke->x + w / 12) < .01f);
                CHECK(std::abs(yoke->z - yoke->y * kProjection - (edge - 1.f)) < .02f);
            }
        }
    }
}

void sections() {
    // The raised panels never expose less of the building on the next
    // frame. The final state is identical across the whole front.
    for (int i = -10; i <= 110; i++) {
        const float u = .01f * float(i);
        CHECK(panel(u, 0) == 0 && panel(u, 1) == 1);
        for (int j = 0; j < 999; ++j)
            CHECK(panel(u, j * .001f) <= panel(u, (j + 1) * .001f));
    }
    CHECK(std::abs(panel(.31f, .42f) - panel(.65f, .42f)) > .025f);
}

void visibility() {
    // At high zoom a crane can be in shot after the building has left
    // the frame. Check the proxy bounds against every part, including
    // the top of the carriage during a maximum-height lift.
    const auto model = makeCrane();
    for (const Layout l : {Layout{32, 32, 4}, Layout{96, 128, 52, {15, 52, 0, .35f, .22f, 40, 28}},
                           Layout{128, 64, 144}}) {
        for (int i = 1; i < 100; ++i) {
            const auto pose3d = pose(l, i * .01f);
            for (int j = 0; j < pose3d.count; ++j) {
                const auto& a = pose3d.items[j];
                for (const auto& v : model.bodyPoses[std::size_t(a.piece)].tris) {
                    CHECK(std::abs(a.x + a.sx * v.pos[0]) <= l.width * .5f + kSideSpace);
                    CHECK(std::abs(a.z + a.sz * v.pos[2]) <= l.depth * .5f + kSideSpace);
                    CHECK(a.y + a.sy * v.pos[1] <= l.roof + kOverhead);
                }
            }
        }
    }
}

void meshes() {
    const auto m = makeCrane();
    CHECK(m.bodyPoses.size() == std::size_t(Piece::Count));
    std::size_t triangles = 0;
    for (const auto& part : m.bodyPoses) {
        CHECK(!part.empty() && part.tris.size() % 3 == 0);
        triangles += part.tris.size() / 3;
        for (const auto& v : part.tris) {
            CHECK(std::isfinite(v.pos[0] + v.pos[1] + v.pos[2]) && v.textured == 0);
            const auto n = v.nrm;
            CHECK(std::abs(n[0] * n[0] + n[1] * n[1] + n[2] * n[2] - 1.f) < 1e-4f);
        }
    }
    CHECK(triangles < 4000);
    std::printf("On-site construction crane: %zu triangles in the kit\n", triangles);
}
}  // namespace

int main() {
    motion();
    lift();
    roofWindow();
    sections();
    projectedWork();
    delivery();
    meshes();
    visibility();
    return errors ? 1 : 0;
}
