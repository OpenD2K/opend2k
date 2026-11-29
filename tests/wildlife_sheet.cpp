// wildlife_sheet (dev tool, no game data needed): contact sheets of the Wildlife animals (render/wildlife.hpp),
// drawn with the Enhanced 2D sprite rasteriser (render/wildlife_raster.hpp) on a sand-coloured ground - the same
// meshes the 3D view draws. For looking at the designs and the animation while working on them
// (docs/enhanced-graphics.md "Wildlife").
//   wildlife_sheet OUT.bmp [mouse|hop|flee|dig|hawk|soar|bat|scorpion|walk|all] [scale]

#include "render/wildlife.hpp"
#include "render/wildlife_raster.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

using namespace d2k::render;
using Critter = Wildlife::Critter;
using Kind = Wildlife::Kind;
using State = Wildlife::State;

namespace {

struct Canvas {
    int w = 0, h = 0;
    std::vector<std::uint8_t> px;  // RGB
    Canvas(int w_, int h_) : w(w_), h(h_), px(std::size_t(w_) * h_ * 3) {}
    void fill(int x0, int y0, int x1, int y1, float r, float g, float b, bool grain) {
        for (int y = std::max(0, y0); y < std::min(h, y1); ++y)
            for (int x = std::max(0, x0); x < std::min(w, x1); ++x) {
                float n = 1;
                if (grain) n = 1.0f + 0.035f * wild::noise2(float(x) * 0.31f, float(y) * 0.31f, 5) + 0.04f * wild::noise2(float(x) * 0.045f, float(y) * 0.06f, 9);
                std::uint8_t* q = &px[(std::size_t(y) * w + x) * 3];
                q[0] = std::uint8_t(std::clamp(r * n, 0.0f, 1.0f) * 255);
                q[1] = std::uint8_t(std::clamp(g * n, 0.0f, 1.0f) * 255);
                q[2] = std::uint8_t(std::clamp(b * n, 0.0f, 1.0f) * 255);
            }
    }
    void blit(const WildRaster::Sprite& s, int gx, int gy) {
        for (int y = 0; y < s.h; ++y)
            for (int x = 0; x < s.w; ++x) {
                const int dx = gx - s.ax + x, dy = gy - s.ay + y;
                if (dx < 0 || dy < 0 || dx >= w || dy >= h) continue;
                const std::uint8_t* q = &s.rgba[(std::size_t(y) * s.w + x) * 4];
                std::uint8_t* d = &px[(std::size_t(dy) * w + dx) * 3];
                const int a = q[3];
                for (int k = 0; k < 3; ++k) d[k] = std::uint8_t((q[k] * a + d[k] * (255 - a)) / 255);
            }
    }
    bool save(const char* path) const {
        std::FILE* f = std::fopen(path, "wb");
        if (!f) return false;
        const int row = (w * 3 + 3) & ~3, size = 54 + row * h;
        std::uint8_t hd[54] = {'B', 'M'};
        auto put = [&](int o, int v) { hd[o] = std::uint8_t(v), hd[o + 1] = std::uint8_t(v >> 8), hd[o + 2] = std::uint8_t(v >> 16), hd[o + 3] = std::uint8_t(v >> 24); };
        put(2, size), put(10, 54), put(14, 40), put(18, w), put(22, h), put(34, row * h);
        hd[26] = 1, hd[28] = 24;
        std::fwrite(hd, 1, 54, f);
        std::vector<std::uint8_t> line(std::size_t(row), 0);
        for (int y = h - 1; y >= 0; --y) {
            for (int x = 0; x < w; ++x) {
                const std::uint8_t* q = &px[(std::size_t(y) * w + x) * 3];
                line[std::size_t(x) * 3] = q[2], line[std::size_t(x) * 3 + 1] = q[1], line[std::size_t(x) * 3 + 2] = q[0];
            }
            std::fwrite(line.data(), 1, line.size(), f);
        }
        std::fclose(f);
        return true;
    }
};

struct Sheet {
    Canvas cv;
    WildRaster rs;
    WildMesh mesh;
    float scale;
    Sheet(int w, int h, float s) : cv(w, h), scale(s) {}
    // The critter at canvas point (gx, gy) = its ground point, seen at camera elevation `elev` degrees.
    void put(const Critter& c, float gx, float gy, float elevDeg, bool flyerShadow = true) {
        mesh.clear();
        Wildlife::pose(c, mesh, 1.0f);
        WildView v;
        v.scale = scale;
        v.elev = elevDeg * wild::kPi / 180.0f;
        WildRaster::Sprite sp;
        const float se = std::sin(v.elev);
        if (Wildlife::flyer(c.kind)) {
            if (flyerShadow) {
                float sx, sz;
                WildRaster::shadowSlope(v, sx, sz);
                const float lift = std::min(c.z, 14.0f);
                if (rs.shadow(mesh, v, -1e9f, 0, 0, 0.3f, 0.6f, sp)) cv.blit(sp, int(gx + sx * lift * scale), int(gy + sz * lift * se * scale));
            }
            v.shadow = 0;
            v.clipGround = false;
            if (rs.body(mesh, v, 0, 0, sp)) cv.blit(sp, int(gx), int(gy - std::min(c.z, 14.0f) * std::cos(v.elev) * scale));
        } else {
            const float fx = gx - std::floor(gx), fy = gy - std::floor(gy);
            if (rs.body(mesh, v, fx, fy, sp)) cv.blit(sp, int(std::floor(gx)), int(std::floor(gy)));
        }
    }
};

void settle(Critter& c, float seconds, float t0 = 0) {
    for (float t = 0; t < seconds; t += 1.0f / 60.0f) Wildlife::animate(c, 1.0f / 60.0f, t0 + t);
}

const float kSand[3] = {0.87f, 0.68f, 0.43f};
const float kRock[3] = {0.47f, 0.31f, 0.22f};

// A turntable: the animal from eight sides at the 2D view's 45 degrees, then low side views and a top view.
void turntable(Sheet& sh, Critter c, int y0, int cell, const float* ground) {
    sh.cv.fill(0, y0, sh.cv.w, y0 + cell * 2, ground[0], ground[1], ground[2], true);
    for (int i = 0; i < 8; ++i) {
        c.heading = float(i) * wild::kPi / 4.0f;
        sh.put(c, float(cell) * (float(i) + 0.5f), float(y0) + float(cell) * 0.62f, 45);
    }
    const float elev[8] = {12, 12, 12, 12, 88, 88, 30, 65};
    const float head[8] = {0, wild::kPi / 2, wild::kPi, -wild::kPi * 0.75f, 0, -wild::kPi / 2, 0.6f, 0.6f};
    for (int i = 0; i < 8; ++i) {
        c.heading = head[i];
        sh.put(c, float(cell) * (float(i) + 0.5f), float(y0) + float(cell) * 1.66f, elev[i]);
    }
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::fprintf(stderr, "usage: wildlife_sheet OUT.bmp [mouse|hop|flee|dig|hawk|soar|bat|scorpion|walk] [scale]\n");
        return 2;
    }
    const std::string what = argc > 2 ? argv[2] : "mouse";
    const float scale = argc > 3 ? float(std::atof(argv[3])) : 16.0f;
    if (what == "mouse") {
        const int cell = int(scale * 13);
        Sheet sh(cell * 8, cell * 6, scale);
        Critter c = Wildlife::make(Kind::Mouse, 77);
        settle(c, 1.0f);
        turntable(sh, c, 0, cell, kSand);
        // sitting tall (alert), mid-hop, landing
        Critter a = Wildlife::make(Kind::Mouse, 78);
        a.state = State::Alert;
        a.lookX = 30, a.lookY = -40;
        settle(a, 1.0f);
        turntable(sh, a, cell * 2, cell, kSand);
        Critter h = Wildlife::make(Kind::Mouse, 79);
        settle(h, 0.5f);
        Wildlife::beginHop(h, 9, 0, 2.8f, 0.26f, false);
        for (int i = 0; i < 16; ++i) {
            Wildlife::stepHop(h, 1.0f / 60.0f);
            Wildlife::animate(h, 1.0f / 60.0f, 0.5f + float(i) / 60.0f);
        }
        h.x = h.y = 0;
        turntable(sh, h, cell * 4, cell, kSand);
        return sh.cv.save(argv[1]) ? 0 : 1;
    }
    if (what == "hop" || what == "flee") {
        // One hop (or three chained bounds) frame by frame at 60 Hz, side view and the 2D view.
        const bool flee = what == "flee";
        const int frames = flee ? 44 : 36, cols = 12, rows = (frames + cols - 1) / cols;
        const int cw = int(scale * (flee ? 20 : 15)), chh = int(scale * 9);
        Sheet sh(cw * cols, chh * rows * 2, scale);
        sh.cv.fill(0, 0, sh.cv.w, sh.cv.h, kSand[0], kSand[1], kSand[2], true);
        for (int view = 0; view < 2; ++view) {
            Critter c = Wildlife::make(Kind::Mouse, 91);
            settle(c, 0.6f);
            if (flee) c.state = State::Flee;
            int hops = 0;
            Wildlife::beginHop(c, flee ? 15.0f : 8.0f, 0, flee ? 3.6f : 2.8f, flee ? 0.21f : 0.26f, false);
            for (int f = 0; f < frames; ++f) {
                Wildlife::stepHop(c, 1.0f / 60.0f);
                if (flee && c.hop == Wildlife::Hop::Land && c.hopT >= 0.42f && hops < 2) {
                    ++hops;
                    Wildlife::beginHop(c, c.x + 15.0f, 0, 3.6f, 0.21f, true);
                }
                Wildlife::animate(c, 1.0f / 60.0f, 0.6f + float(f) / 60.0f);
                const int col = f % cols, row = f / cols + view * rows;
                Critter d = c;
                const float x0 = flee ? std::floor(c.x / 15.0f) * 15.0f : 0.0f;
                d.x -= x0;
                sh.put(d, float(col * cw) + scale * 4.0f + (c.x - x0) * scale * 0.55f, float(row * chh) + float(chh) * 0.8f, view == 0 ? 8.0f : 45.0f);
            }
        }
        return sh.cv.save(argv[1]) ? 0 : 1;
    }
    if (what == "dig") {
        const int frames = 24, cols = 12, cw = int(scale * 13), chh = int(scale * 10);
        Sheet sh(cw * cols, chh * 4, scale);
        sh.cv.fill(0, 0, sh.cv.w, sh.cv.h, kSand[0], kSand[1], kSand[2], true);
        for (int view = 0; view < 2; ++view) {
            Critter c = Wildlife::make(Kind::Mouse, 93);
            settle(c, 0.6f);
            c.state = State::Burrow;
            c.age = 0;
            for (int f = 0; f < frames; ++f) {
                for (int k = 0; k < 4; ++k) {
                    c.sink = wild::smooth(0.25f, 1.5f, c.age);
                    Wildlife::animate(c, 1.0f / 60.0f, 0.6f + c.age);
                }
                sh.put(c, float((f % cols) * cw) + float(cw) * 0.45f, float((f / cols + view * 2) * chh) + float(chh) * 0.7f, view == 0 ? 10.0f : 45.0f);
            }
        }
        return sh.cv.save(argv[1]) ? 0 : 1;
    }
    if (what == "hawk" || what == "bat") {
        const bool bat = what == "bat";
        const Kind kind = bat ? Kind::Bat : Kind::Hawk;
        const int cell = int(scale * (bat ? 11 : 25));
        Sheet sh(cell * 8, cell * 5, scale);
        const float* gr = bat ? kRock : kSand;
        sh.cv.fill(0, 0, sh.cv.w, sh.cv.h, gr[0], gr[1], gr[2], true);
        // Row 0: soaring (a banked circle) from eight sides in the 2D view; row 1: from straight above, and low.
        Critter c = Wildlife::make(kind, 55);
        c.z = bat ? 5 : 9;
        c.bank = bat ? 0.0f : 0.42f;
        c.turn = 0.35f;
        settle(c, 1.5f);
        for (int i = 0; i < 8; ++i) {
            c.heading = float(i) * wild::kPi / 4.0f;
            sh.put(c, float(cell) * (float(i) + 0.5f), float(cell) * 0.6f, 45);
        }
        const float elev[8] = {89, 89, 60, 60, 20, 20, 8, 8};
        const float head[8] = {-wild::kPi / 2, 0.4f, -wild::kPi / 2, 2.3f, 0, -wild::kPi / 2, 0, wild::kPi / 2};
        for (int i = 0; i < 8; ++i) {
            Critter d = c;
            d.heading = head[i];
            if (i >= 4) d.bank = 0;
            sh.put(d, float(cell) * (float(i) + 0.5f), float(cell) * 1.55f, elev[i], i < 4);
        }
        // Rows 2-3: one wing beat in 16 steps (from above-behind and from the side); row 4: gliding, wings half folded.
        for (int view = 0; view < 2; ++view) {
            Critter f = Wildlife::make(kind, 56);
            f.z = bat ? 5 : 9;
            f.beats = 4;
            settle(f, 0.6f);
            for (int i = 0; i < 8; ++i) {
                f.flapT = float(i) / 8.0f;
                Wildlife::animate(f, 0.001f, 1.0f);
                f.heading = view == 0 ? -wild::kPi / 2 : 0.0f;
                sh.put(f, float(cell) * (float(i) + 0.5f), float(cell) * (2.5f + float(view)), view == 0 ? 55.0f : 10.0f, false);
            }
        }
        if (!bat) {
            Critter g = Wildlife::make(kind, 57);
            g.z = 9;
            g.state = State::Move;
            settle(g, 3.0f);
            for (int i = 0; i < 4; ++i) {
                g.heading = float(i) * wild::kPi / 2.0f - wild::kPi / 2;
                sh.put(g, float(cell) * (float(i) + 0.5f), float(cell) * 4.5f, i < 2 ? 45.0f : 89.0f);
            }
        }
        return sh.cv.save(argv[1]) ? 0 : 1;
    }
    if (what == "scorpion") {
        const int cell = int(scale * 9);
        Sheet sh(cell * 8, cell * 6, scale);
        Critter c = Wildlife::make(Kind::Scorpion, 31);
        settle(c, 1.5f);
        turntable(sh, c, 0, cell, kRock);
        Critter a = Wildlife::make(Kind::Scorpion, 32);
        a.state = State::Alert;
        settle(a, 1.5f);
        turntable(sh, a, cell * 2, cell, kRock);
        // walking: one gait cycle in 16 steps, 2D view and from above
        sh.cv.fill(0, cell * 4, sh.cv.w, cell * 6, kSand[0], kSand[1], kSand[2], true);
        Critter w = Wildlife::make(Kind::Scorpion, 33);
        w.state = State::Move;
        settle(w, 1.0f);
        for (int i = 0; i < 16; ++i) {
            w.flapT = float(i) / 16.0f;
            Wildlife::animate(w, 0.001f, 1.0f);
            w.heading = 0.0f;
            sh.put(w, float(cell) * (float(i % 8) + 0.5f), float(cell) * (4.6f + float(i / 8)), i < 8 ? 45.0f : 89.0f);
        }
        return sh.cv.save(argv[1]) ? 0 : 1;
    }
    if (what == "sizes") {
        // Everything at gameplay sizes: 2, 3, 4, 6, 8 output px per world px, on sand.
        const float scales[5] = {2, 3, 4, 6, 8};
        Sheet sh(1200, 760, 1);
        sh.cv.fill(0, 0, sh.cv.w, sh.cv.h, kSand[0], kSand[1], kSand[2], true);
        float y = 30;
        for (float s : scales) {
            sh.scale = s;
            float x = 30;
            for (int k = 0; k < 4; ++k) {
                Critter m = Wildlife::make(Kind::Mouse, 100 + std::uint32_t(k));
                if (k == 3) m.state = State::Alert, m.lookX = 50, m.lookY = 20;
                settle(m, 1.0f);
                m.heading = float(k) * 1.9f + 0.4f;
                sh.put(m, x, y + s * 5, 45);
                x += s * 16;
            }
            for (int k = 0; k < 2; ++k) {
                Critter sc = Wildlife::make(Kind::Scorpion, 200 + std::uint32_t(k));
                settle(sc, 1.0f);
                sc.heading = float(k) * 2.2f + 0.7f;
                sh.put(sc, x, y + s * 5, 45);
                x += s * 12;
            }
            Critter hk = Wildlife::make(Kind::Hawk, 300);
            hk.z = 10, hk.bank = 0.4f, hk.heading = 0.7f;
            settle(hk, 1.0f);
            x += s * 8;
            sh.put(hk, x, y + s * 12, 45);
            x += s * 20;
            for (int k = 0; k < 3; ++k) {
                Critter bt = Wildlife::make(Kind::Bat, 400 + std::uint32_t(k));
                bt.z = 5, bt.flapT = 0.2f + 0.3f * float(k), bt.heading = float(k) * 2.0f;
                settle(bt, 0.5f);
                sh.put(bt, x, y + s * 8, 45);
                x += s * 9;
            }
            y += s * 26 + 14;
        }
        return sh.cv.save(argv[1]) ? 0 : 1;
    }
    std::fprintf(stderr, "unknown sheet '%s'\n", what.c_str());
    return 2;
}
