#include "render/shroud_field.hpp"

#include <algorithm>
#include <cmath>

namespace d2k::render {

namespace {

constexpr int K = ShroudField::kTexelsPerCell;
constexpr float kPx = ShroudField::kTexelPx;
constexpr int kBlock = 16 * K;  // texels: the side of a compose / upload block (16 cells)
// A clear cell with at most this many clear cells (itself included) in its 5 x 5 neighbourhood
// is a small opening (a shooter's cell revealed by FireAt) and keeps its light: a round pool,
// full within kHoleInner px of the cell's centre, none from kHoleOuter px (inside its ring of
// edge pieces: the fully shrouded cells start 48 px from the centre).
constexpr int kHoleCells = 4;
constexpr float kHoleInner = 14.0f, kHoleOuter = 42.0f;
// The hard guarantee next to fully shrouded cells: q <= (D - one texel) / kCapRamp.
constexpr float kCapRamp = 16.0f;
constexpr float kBucketPx = 128.0f;  // the unit light's source grid (a source is listed in every bucket it can reach)
constexpr int kHoleReachCells = 3;  // a cell's change can alter the small openings' light this far
constexpr int kChainCells = 3;  // a reveal this close to the last one continues it (chained fades)

float smooth01(float v) {
    v = std::clamp(v, 0.0f, 1.0f);
    return v * v * (3.0f - 2.0f * v);
}

}  // namespace

void ShroudField::reset(int cellsW, int cellsH, std::size_t slots, const Tuning& t) {
    t_ = t;
    t_.edgeTiles = std::clamp(t.edgeTiles, 1.0f, 8.0f);
    t_.edgeStart = std::clamp(t.edgeStart, kPx, 24.0f);
    t_.smoothPx = std::clamp(t.smoothPx, 0.0f, 48.0f);
    t_.unitOuter = std::clamp(t.unitOuter, 16.0f, 192.0f);
    t_.unitInner = std::clamp(t.unitInner, 0.0f, t_.unitOuter - 8.0f);
    cw_ = std::max(0, cellsW);
    ch_ = std::max(0, cellsH);
    tw_ = cw_ * K;
    th_ = ch_ * K;
    width_ = t_.edgeTiles * 32.0f - t_.edgeStart;
    cap_ = t_.edgeTiles * 32.0f + 32.0f;
    reach_ = int(std::ceil(cap_ / 32.0f));
    const float sigma = t_.smoothPx / kPx;  // texels
    blurR_ = sigma > 0.05f ? int(std::ceil(2.2f * sigma)) : 0;
    kernel_.assign(std::size_t(2 * blurR_ + 1), 1.0f);
    if (blurR_ > 0) {
        float sum = 0;
        for (int i = -blurR_; i <= blurR_; ++i) sum += kernel_[std::size_t(i + blurR_)] = std::exp(-0.5f * float(i * i) / (sigma * sigma));
        for (float& k : kernel_) k /= sum;
    }
    const std::size_t n = std::size_t(tw_) * std::size_t(th_), nc = std::size_t(cw_) * std::size_t(ch_);
    cells_.assign(nc, 0x11);
    rowDist_.assign(std::size_t(ch_) * std::size_t(tw_), 0.0f);
    dist_.assign(n, 0.0f);
    smooth_.assign(n, 0.0f);
    tmp_.assign(n, 0.0f);
    cellBand_.assign(nc, 0);
    qT_.assign(n, 0.0f);
    holeFloor_.assign(n, 0.0f);
    qF_.assign(n, 0.0f);
    qS_.assign(n, 0.0f);
    fadeT_.assign(n, 1.0f);
    fadeDur_.assign(n, kFadeSeconds);
    flags_.assign(n, 0);
    active_.clear();
    px_.assign(n, 0xFF000000u);
    slots_.assign(slots, Slot{});
    used_.clear();
    usedNext_.clear();
    lit_.clear();
    bw_ = int(std::ceil(float(tw_) * kPx / kBucketPx)) + 1;
    bh_ = int(std::ceil(float(th_) * kPx / kBucketPx)) + 1;
    buckets_.assign(std::size_t(bw_) * std::size_t(bh_), {});
    stamp_ = 0;
    mbw_ = (tw_ + kBlock - 1) / kBlock;
    mbh_ = (th_ + kBlock - 1) / kBlock;
    boxes_.assign(std::size_t(mbw_) * std::size_t(mbh_), Rect{tw_, th_, -1, -1});
    marks_.clear();
    fadeMarks_.clear();
    cellStamp_.assign(nc, 0);
    composeStamp_ = 1;
    dirty_.clear();
    events_.clear();
    fadeSeconds_ = kFadeSeconds;
    fadeLinear_ = false;
    built_ = false;
    snapNow_ = true;
    clock_ = 0;
}

bool ShroudField::holeCell(int cx, int cy) const {
    if (!clearCell(cx, cy)) return false;
    int n = 0;
    for (int dy = -2; dy <= 2; ++dy)
        for (int dx = -2; dx <= 2; ++dx) n += clearCell(cx + dx, cy + dy);
    return n <= kHoleCells;
}

// Per texel column of cell row cy: the horizontal distance (px) from the texel's centre to the
// nearest fully shrouded cell of that row (0 inside one; beyond the cap if there is none). The
// map's border is not a shrouded cell: a revealed area stays lit up to the border.
void ShroudField::rowDistances(int cy) {
    float* out = &rowDist_[std::size_t(cy) * std::size_t(tw_)];
    const float none = cap_ * 2.0f;
    int last = -1;
    for (int cx = 0; cx < cw_; ++cx) {
        if (hiddenCell(cx, cy)) last = cx;
        for (int sx = 0; sx < K; ++sx) {
            const int tx = cx * K + sx;
            out[tx] = last == cx ? 0.0f : last < 0 ? none : (float(tx) + 0.5f) * kPx - float(last + 1) * 32.0f;
        }
    }
    int next = -1;
    for (int cx = cw_ - 1; cx >= 0; --cx) {
        if (hiddenCell(cx, cy)) next = cx;
        if (next < 0 || next == cx) continue;
        for (int sx = 0; sx < K; ++sx) {
            const int tx = cx * K + sx;
            out[tx] = std::min(out[tx], float(next) * 32.0f - (float(tx) + 0.5f) * kPx);
        }
    }
}

// The exact distance (px, at most cap_) from the texel's centre to the nearest fully shrouded
// cell: per cell row the horizontal distance is known (rowDistances), the vertical one is the
// gap to the row; rows further away than the best so far cannot win.
float ShroudField::distanceAt(int tx, int ty) const {
    const int cy = ty / K;
    const float* col = rowDist_.data() + tx;
    float h = col[std::size_t(cy) * std::size_t(tw_)];
    if (h <= 0.0f) return 0.0f;
    float best = std::min(h, cap_), best2 = best * best;
    const float fy = (float(ty % K) + 0.5f) * kPx;  // below the cell row's top
    for (int k = 1; k <= reach_; ++k) {
        const float up = fy + float(k - 1) * 32.0f, down = 32.0f - fy + float(k - 1) * 32.0f;
        if (std::min(up, down) >= best) break;
        if (cy - k >= 0 && up < best) {
            h = col[std::size_t(cy - k) * std::size_t(tw_)];
            const float d2 = h * h + up * up;
            if (d2 < best2) {
                best2 = d2;
                best = std::sqrt(d2);
            }
        }
        if (cy + k < ch_ && down < best) {
            h = col[std::size_t(cy + k) * std::size_t(tw_)];
            const float d2 = h * h + down * down;
            if (d2 < best2) {
                best2 = d2;
                best = std::sqrt(d2);
            }
        }
    }
    return best;
}

// Marks the cells a texel rect touches: their texels are composed at the end of the update
// (each cell once, however many reveals and light sources overlap there).
void ShroudField::mark(int tx0, int ty0, int tx1, int ty1) {
    tx0 = std::max(0, tx0);
    ty0 = std::max(0, ty0);
    tx1 = std::min(tw_, tx1);
    ty1 = std::min(th_, ty1);
    if (tx1 <= tx0 || ty1 <= ty0) return;
    for (int cy = ty0 / K; cy <= (ty1 - 1) / K; ++cy)
        for (int cx = tx0 / K; cx <= (tx1 - 1) / K; ++cx) {
            const std::size_t c = std::size_t(cy) * std::size_t(cw_) + std::size_t(cx);
            if (cellStamp_[c] == composeStamp_) continue;
            cellStamp_[c] = composeStamp_;
            marks_.push_back(std::uint32_t(c));
        }
}

// A new target for texel i: shown at once (a snap, or 0 = next to a fully shrouded cell), or
// faded in from what is shown now.
void ShroudField::setTarget(std::size_t i, float q) {
    if (q == qT_[i]) return;
    qT_[i] = q;
    if (snapNow_ || q <= 0.0f) {
        qS_[i] = qF_[i] = q;
        fadeT_[i] = 1.0f;  // (an active_ entry left behind ends in advanceFades)
        return;
    }
    qF_[i] = qS_[i];
    fadeT_[i] = 0.0f;
    fadeDur_[i] = fadeSeconds_;
    flags_[i] = std::uint8_t((flags_[i] & 1) | (fadeLinear_ ? 2 : 0));
    if (!(flags_[i] & 1)) {
        flags_[i] |= 1;
        active_.push_back(std::uint32_t(i));
    }
}

// Recomputes the field around the changed cells of [cx0, cx1) x [cy0, cy1) (cells_ and the row
// distances are up to date), in two stages run over all changed boxes one after the other: the
// distance within reach_ cells (rebuildDistance; it returns the box of the texels whose distance
// did change - about half of them do not: the shrouded side stays 0), then the smoothing blurR_
// texels around that box and the targets (rebuildTargets). Equal to a full rebuild.
ShroudField::Rect ShroudField::rebuildDistance(int cx0, int cy0, int cx1, int cy1) {
    const int dx0 = std::max(0, cx0 - reach_) * K, dx1 = std::min(cw_, cx1 + reach_) * K;
    const int dy0 = std::max(0, cy0 - reach_) * K, dy1 = std::min(ch_, cy1 + reach_) * K;
    Rect c{tw_, th_, -1, -1};
    for (int ty = dy0; ty < dy1; ++ty) {
        float* row = &dist_[std::size_t(ty) * std::size_t(tw_)];
        int first = -1, last = -1;
        for (int tx = dx0; tx < dx1; ++tx) {
            const float d = distanceAt(tx, ty);
            if (d == row[tx]) continue;
            row[tx] = d;
            if (first < 0) first = tx;
            last = tx;
        }
        if (first < 0) continue;
        c.x0 = std::min(c.x0, first);
        c.x1 = std::max(c.x1, last + 1);
        c.y0 = std::min(c.y0, ty);
        c.y1 = std::max(c.y1, ty + 1);
    }
    return c;
}

// changed: the texels whose distance changed (rebuildDistance); the cells' own change reaches
// kHoleReachCells further (small openings).
void ShroudField::rebuildTargets(int cx0, int cy0, int cx1, int cy1, const Rect& changed) {
    const int tw = tw_, th = th_;
    int qcx0 = cx0 - kHoleReachCells, qcy0 = cy0 - kHoleReachCells, qcx1 = cx1 + kHoleReachCells, qcy1 = cy1 + kHoleReachCells;
    if (changed.x1 > changed.x0) {
        qcx0 = std::min(qcx0, std::max(0, changed.x0 - blurR_) / K);
        qcy0 = std::min(qcy0, std::max(0, changed.y0 - blurR_) / K);
        qcx1 = std::max(qcx1, (changed.x1 + blurR_ + K - 1) / K);
        qcy1 = std::max(qcy1, (changed.y1 + blurR_ + K - 1) / K);
    }
    qcx0 = std::max(0, qcx0);
    qcy0 = std::max(0, qcy0);
    qcx1 = std::min(cw_, qcx1);
    qcy1 = std::min(ch_, qcy1);
    const int qx0 = qcx0 * K, qx1 = qcx1 * K, qy0 = qcy0 * K, qy1 = qcy1 * K;
    // Smoothing (separable gaussian, clamp to edge at the map border).
    if (blurR_ > 0) {
        const float* kw = kernel_.data() + blurR_;
        const int ry0 = std::max(0, qy0 - blurR_), ry1 = std::min(th, qy1 + blurR_);
        for (int y = ry0; y < ry1; ++y) {
            const float* row = &dist_[std::size_t(y) * std::size_t(tw)];
            float* out = &tmp_[std::size_t(y) * std::size_t(tw)];
            for (int x = qx0; x < qx1; ++x) {
                float s = 0;
                if (x - blurR_ >= 0 && x + blurR_ < tw) {
                    for (int i = -blurR_; i <= blurR_; ++i) s += kw[i] * row[x + i];
                } else {
                    for (int i = -blurR_; i <= blurR_; ++i) s += kw[i] * row[std::clamp(x + i, 0, tw - 1)];
                }
                out[x] = s;
            }
        }
        for (int y = qy0; y < qy1; ++y)
            for (int x = qx0; x < qx1; ++x) {
                float s = 0;
                for (int i = -blurR_; i <= blurR_; ++i) s += kw[i] * tmp_[std::size_t(std::clamp(y + i, 0, th - 1)) * std::size_t(tw) + std::size_t(x)];
                smooth_[std::size_t(y) * std::size_t(tw) + std::size_t(x)] = s;
            }
    } else {
        for (int y = qy0; y < qy1; ++y)
            for (int x = qx0; x < qx1; ++x) smooth_[std::size_t(y) * std::size_t(tw) + std::size_t(x)] = dist_[std::size_t(y) * std::size_t(tw) + std::size_t(x)];
    }
    // Targets, per cell (also: does the cell have gradient texels).
    for (int cy = qcy0; cy < qcy1; ++cy)
        for (int cx = qcx0; cx < qcx1; ++cx) {
            // Small openings in or next to this cell.
            int holes[9][2], nHoles = 0;
            for (int dy = -1; dy <= 1; ++dy)
                for (int dx = -1; dx <= 1; ++dx)
                    if (holeCell(cx + dx, cy + dy)) {
                        holes[nHoles][0] = cx + dx;
                        holes[nHoles++][1] = cy + dy;
                    }
            bool band = false;
            for (int sy = 0; sy < K; ++sy)
                for (int sx = 0; sx < K; ++sx) {
                    const int tx = cx * K + sx, ty = cy * K + sy;
                    const std::size_t i = std::size_t(ty) * std::size_t(tw) + std::size_t(tx);
                    const float capQ = (dist_[i] - kPx) / kCapRamp;
                    float q = std::clamp(std::min((smooth_[i] - t_.edgeStart) / width_, capQ), 0.0f, 1.0f);
                    float hq = 0.0f;  // the small openings' light here
                    if (nHoles > 0 && capQ > 0.0f) {
                        const float px = (float(tx) + 0.5f) * kPx, py = (float(ty) + 0.5f) * kPx;
                        for (int h = 0; h < nHoles; ++h) {
                            const float ex = float(holes[h][0]) * 32.0f + 16.0f - px, ey = float(holes[h][1]) * 32.0f + 16.0f - py;
                            const float d = std::sqrt(ex * ex + ey * ey);
                            if (d < kHoleOuter) hq = std::max(hq, std::min((kHoleOuter - d) / (kHoleOuter - kHoleInner), 1.0f));
                        }
                    }
                    // The pool stays (holeFloor_): the opening stops being "small" once the player's own sight
                    // reaches it, and the plain field there - fully shrouded cells a tile or two away - is
                    // near black; the shooter's cell went dark until the sight had cleared enough around it
                    // (owner 2026-11-25: "covered in fog of war again ... flickering once"). The game never
                    // shrouds a cell again (re/notes/shroud.md), so the light a cell was given is kept;
                    // a cell that does become fully shrouded (capQ 0 next to it) loses it.
                    float& floor = holeFloor_[i];
                    floor = capQ > 0.0f ? std::max(floor, hq) : 0.0f;
                    q = std::max(q, std::min(floor, capQ));  // (q <= 1: clamped below)
                    band = band || (q > 0.0f && q < 1.0f);
                    setTarget(i, q);
                }
            cellBand_[std::size_t(cy) * std::size_t(cw_) + std::size_t(cx)] = band;
        }
    mark(qx0, qy0, qx1, qy1);
}

// Runs the active fades by dt seconds.
void ShroudField::advanceFades(float dt) {
    std::size_t keep = 0;
    for (std::size_t k = 0; k < active_.size(); ++k) {
        const std::uint32_t i = active_[k];
        float& t = fadeT_[i];
        if (t < 1.0f) {
            t = std::min(1.0f, t + dt / fadeDur_[i]);
            const float u = 1.0f - t, e = (flags_[i] & 2) ? t : 1.0f - u * u * u;
            qS_[i] = t >= 1.0f ? qT_[i] : qF_[i] + (qT_[i] - qF_[i]) * e;
            fadeMarks_.push_back(i);
        }
        if (t < 1.0f) active_[keep++] = i;
        else flags_[i] &= std::uint8_t(~1u);
    }
    active_.resize(keep);
}

// The gradient cells around a source whose light moved or changed are composed again (the
// cells without gradient texels - black or in full light - do not depend on it; texels with a
// running fade are composed every frame anyway).
void ShroudField::markSource(const Slot& s) {
    if (s.extra <= 0.0f) return;
    const int cx0 = std::max(0, int(std::floor((s.x0 - t_.unitOuter) / 32.0f))), cy0 = std::max(0, int(std::floor((s.y0 - t_.unitOuter) / 32.0f)));
    const int cx1 = std::min(cw_ - 1, int(std::floor((s.x1 + t_.unitOuter) / 32.0f)));
    const int cy1 = std::min(ch_ - 1, int(std::floor((s.y1 + t_.unitOuter) / 32.0f)));
    for (int cy = cy0; cy <= cy1; ++cy)
        for (int cx = cx0; cx <= cx1; ++cx) {
            const std::size_t c = std::size_t(cy) * std::size_t(cw_) + std::size_t(cx);
            if (!cellBand_[c] || cellStamp_[c] == composeStamp_) continue;
            cellStamp_[c] = composeStamp_;
            marks_.push_back(std::uint32_t(c));
        }
}

// The shown q at a pixel position (bilinear, as the texture is filtered).
float ShroudField::shownAt(float x, float y) const {
    const float u = std::clamp(x / kPx - 0.5f, 0.0f, float(tw_ - 1)), v = std::clamp(y / kPx - 0.5f, 0.0f, float(th_ - 1));
    const int x0 = int(u), y0 = int(v), x1 = std::min(tw_ - 1, x0 + 1), y1 = std::min(th_ - 1, y0 + 1);
    const float fx = u - float(x0), fy = v - float(y0);
    const float* r0 = &qS_[std::size_t(y0) * std::size_t(tw_)];
    const float* r1 = &qS_[std::size_t(y1) * std::size_t(tw_)];
    return (r0[x0] * (1 - fx) + r0[x1] * fx) * (1 - fy) + (r1[x0] * (1 - fx) + r1[x1] * fx) * fy;
}

// The shown darkness at a pixel position (render/shroud_field.hpp): the texture's alpha, bilinear.
float ShroudField::darknessAt(float x, float y) const {
    if (tw_ <= 0 || th_ <= 0 || px_.size() < std::size_t(tw_) * std::size_t(th_)) return 1.0f;
    if (!(x >= 0.0f && y >= 0.0f && x <= float(cw_ * 32) && y <= float(ch_ * 32))) return 1.0f;
    const float u = std::clamp(x / kPx - 0.5f, 0.0f, float(tw_ - 1)), v = std::clamp(y / kPx - 0.5f, 0.0f, float(th_ - 1));
    const int x0 = int(u), y0 = int(v), x1 = std::min(tw_ - 1, x0 + 1), y1 = std::min(th_ - 1, y0 + 1);
    const float fx = u - float(x0), fy = v - float(y0);
    auto a = [&](int tx, int ty) { return float(px_[std::size_t(ty) * std::size_t(tw_) + std::size_t(tx)] >> 24) / 255.0f; };
    return (a(x0, y0) * (1 - fx) + a(x1, y0) * fx) * (1 - fy) + (a(x0, y1) * (1 - fx) + a(x1, y1) * fx) * fy;
}

// The unit light. Each source asks for just enough: the factor that brings the q shown at its
// own position (a building: the dimmest of its centre and the middles of its sides) up to full
// light, with a small margin (kUnitTarget) - none for one that stands in full light already, at
// most 1 + unitGain -, times its fade-in / fade-out strength.
void ShroudField::updateSources(const std::vector<Source>& in, float dt) {
    if (in.empty() && used_.empty()) return;
    if (++stamp_ == 0) {  // (wrap: years of frames)
        for (Slot& s : slots_) s.seen = 0;
        stamp_ = 1;
    }
    const float step = snapNow_ ? 1.0f : dt / kUnitFadeSeconds;
    const std::size_t lit = lit_.size();
    usedNext_.clear();
    lit_.clear();
    auto extraOf = [&](const Slot& o) {
        const float mx = 0.5f * (o.x0 + o.x1), my = 0.5f * (o.y0 + o.y1);
        float q = shownAt(mx, my);
        if (o.x1 > o.x0 || o.y1 > o.y0) q = std::min({q, shownAt(o.x0, my), shownAt(o.x1, my), shownAt(mx, o.y0), shownAt(mx, o.y1)});
        return o.strength * std::clamp(t_.unitTarget / std::max(q, 1.0e-3f) - 1.0f, 0.0f, t_.unitGain);
    };
    for (const Source& s : in) {
        if (s.slot >= slots_.size()) continue;
        Slot& o = slots_[s.slot];
        if (o.seen == stamp_) continue;
        o.seen = stamp_;
        // Another object in the slot (or a jump): its light starts over.
        if (o.used && (std::abs(s.x0 - o.x0) > 96.0f || std::abs(s.y0 - o.y0) > 96.0f)) {
            markSource(o);
            o.extra = o.strength = 0.0f;
        }
        Slot n = o;
        n.x0 = s.x0;
        n.y0 = s.y0;
        n.x1 = s.x1;
        n.y1 = s.y1;
        n.strength = std::min(1.0f, (o.used ? o.strength : 0.0f) + step);
        n.used = true;
        n.extra = extraOf(n);
        if (n.extra != o.extra || (n.extra > 0.0f && (n.x0 != o.x0 || n.y0 != o.y0 || n.x1 != o.x1 || n.y1 != o.y1))) {
            markSource(o);
            markSource(n);
        }
        o = n;
        usedNext_.push_back(s.slot);
        if (o.extra > 0.0f) lit_.push_back(s.slot);
    }
    for (const std::uint32_t id : used_) {  // gone: fades out where it was
        Slot& o = slots_[id];
        if (o.seen == stamp_) continue;
        markSource(o);
        o.strength -= step;
        if (o.strength <= 0.0f) {
            o.extra = o.strength = 0.0f;
            o.used = false;
            continue;
        }
        o.extra = extraOf(o);
        markSource(o);
        usedNext_.push_back(id);
        if (o.extra > 0.0f) lit_.push_back(id);
    }
    used_.swap(usedNext_);
    if (lit == 0 && lit_.empty()) return;
    for (auto& b : buckets_) b.clear();
    for (const std::uint32_t id : lit_) {
        const Slot& o = slots_[id];
        const int bx0 = std::clamp(int(std::floor((o.x0 - t_.unitOuter) / kBucketPx)), 0, bw_ - 1);
        const int by0 = std::clamp(int(std::floor((o.y0 - t_.unitOuter) / kBucketPx)), 0, bh_ - 1);
        const int bx1 = std::clamp(int(std::floor((o.x1 + t_.unitOuter) / kBucketPx)), 0, bw_ - 1);
        const int by1 = std::clamp(int(std::floor((o.y1 + t_.unitOuter) / kBucketPx)), 0, bh_ - 1);
        for (int by = by0; by <= by1; ++by)
            for (int bx = bx0; bx <= bx1; ++bx) buckets_[std::size_t(by) * std::size_t(bw_) + std::size_t(bx)].push_back(id);
    }
}

// The unit light at a texel: the factor on q, 1 (none) .. 1 + unitGain. The sources' shares
// add up (smooth: no crease between two units' lights).
float ShroudField::gainAt(int tx, int ty) const {
    if (lit_.empty()) return 1.0f;
    const float px = (float(tx) + 0.5f) * kPx, py = (float(ty) + 0.5f) * kPx;
    const auto& bucket = buckets_[std::size_t(int(py / kBucketPx)) * std::size_t(bw_) + std::size_t(int(px / kBucketPx))];
    if (bucket.empty()) return 1.0f;
    const float outer2 = t_.unitOuter * t_.unitOuter, span = t_.unitOuter - t_.unitInner;
    float extra = 0.0f;
    for (const std::uint32_t id : bucket) {
        const Slot& s = slots_[id];
        const float dx = std::max({s.x0 - px, 0.0f, px - s.x1}), dy = std::max({s.y0 - py, 0.0f, py - s.y1}), d2 = dx * dx + dy * dy;
        if (d2 >= outer2) continue;
        extra += s.extra * (1.0f - smooth01((std::sqrt(d2) - t_.unitInner) / span));
        if (extra >= t_.unitGain) break;  // (as much as there can be)
    }
    return 1.0f + std::min(extra, t_.unitGain);
}

// Darkness of a texel from the shown q and the unit light; what changed goes into the block's
// upload box.
void ShroudField::compose(std::size_t i, int tx, int ty) {
    ++composed_;
    float q = qS_[i];
    std::uint32_t a = 255;
    if (q >= 1.0f) {
        a = 0;
    } else if (q > 0.0f) {
        q = std::min(1.0f, q * gainAt(tx, ty));
        a = std::uint32_t(std::lround((1.0f - q * q * (3.0f - 2.0f * q)) * 255.0f));
    }
    if ((px_[i] >> 24) == a) return;
    px_[i] = a << 24;
    Rect& d = boxes_[std::size_t(ty / kBlock) * std::size_t(mbw_) + std::size_t(tx / kBlock)];
    d.x0 = std::min(d.x0, tx);
    d.y0 = std::min(d.y0, ty);
    d.x1 = std::max(d.x1, tx + 1);
    d.y1 = std::max(d.y1, ty + 1);
}

// Composes the marked cells and the fading texels outside them; collects the changed texels'
// boxes (one per 16x16-cell block).
void ShroudField::composeMarked() {
    dirty_.clear();
    composed_ = 0;
    for (const std::uint32_t c : marks_) {
        const int tx0 = int(c % std::uint32_t(cw_)) * K, ty0 = int(c / std::uint32_t(cw_)) * K;
        for (int ty = ty0; ty < ty0 + K; ++ty)
            for (int tx = tx0; tx < tx0 + K; ++tx) compose(std::size_t(ty) * std::size_t(tw_) + std::size_t(tx), tx, ty);
    }
    for (const std::uint32_t i : fadeMarks_) {
        const int tx = int(i % std::uint32_t(tw_)), ty = int(i / std::uint32_t(tw_));
        if (cellStamp_[std::size_t(ty / K) * std::size_t(cw_) + std::size_t(tx / K)] != composeStamp_) compose(i, tx, ty);
    }
    marks_.clear();
    fadeMarks_.clear();
    if (++composeStamp_ == 0) {  // (the next update's marks)
        std::fill(cellStamp_.begin(), cellStamp_.end(), 0u);
        composeStamp_ = 1;
    }
    for (Rect& d : boxes_) {
        if (d.x1 <= d.x0) continue;
        dirty_.push_back(d);
        d = Rect{tw_, th_, -1, -1};
    }
}

void ShroudField::update(const std::uint8_t* shroud, const std::vector<Source>& sources, float dt, bool fade, bool snap) {
    dirty_.clear();
    if (tw_ <= 0 || th_ <= 0) return;
    clock_ += double(std::max(0.0f, dt));
    const int cw = cw_, ch = ch_;
    if (!built_) {
        built_ = true;
        snapNow_ = true;
        std::copy(shroud, shroud + std::size_t(cw) * std::size_t(ch), cells_.begin());
        for (int cy = 0; cy < ch; ++cy) rowDistances(cy);
        rebuildDistance(0, 0, cw, ch);
        rebuildTargets(0, 0, cw, ch, Rect{0, 0, tw_, th_});
    } else {
        // Per 16x16-cell block, the bounding box of the cells whose byte changed (units revealing
        // at opposite ends of the map do not rebuild everything between).
        constexpr int B = 16;
        const int bw = (cw + B - 1) / B, bh = (ch + B - 1) / B;
        std::vector<Rect> boxes(std::size_t(bw) * std::size_t(bh), Rect{cw, ch, -1, -1});
        int changed = 0;
        for (int y = 0; y < ch; ++y) {
            bool row = false;
            for (int x = 0; x < cw; ++x) {
                std::uint8_t& l = cells_[std::size_t(y) * std::size_t(cw) + std::size_t(x)];
                const std::uint8_t s = shroud[std::size_t(y) * std::size_t(cw) + std::size_t(x)];
                if (s == l) continue;
                const bool shape = ((s & 0xF) == 1) != ((l & 0xF) == 1) || ((s & 0xF) == 0) != ((l & 0xF) == 0);
                l = s;
                if (!shape) continue;  // (one edge piece instead of another: nothing to do)
                ++changed;
                row = true;
                Rect& b = boxes[std::size_t(y / B) * std::size_t(bw) + std::size_t(x / B)];
                b.x0 = std::min(b.x0, x);
                b.y0 = std::min(b.y0, y);
                b.x1 = std::max(b.x1, x + 1);
                b.y1 = std::max(b.y1, y + 1);
            }
            if (row) rowDistances(y);
        }
        snapNow_ = snap || !fade || changed > kSnapCells;
        // Each stage sees the previous one finished for all changed cells, so a texel in two
        // boxes' regions gets the same value twice: the result equals a full rebuild.
        std::vector<Rect> changedDist(boxes.size(), Rect{0, 0, 0, 0});
        for (std::size_t k = 0; k < boxes.size(); ++k)
            if (boxes[k].x1 > boxes[k].x0) changedDist[k] = rebuildDistance(boxes[k].x0, boxes[k].y0, boxes[k].x1, boxes[k].y1);
        // The dissolve of each box: kFadeSeconds, ease-out - or, when the last reveal next to it
        // was at most kFadeMaxSeconds ago (a unit revealing cell after cell), a linear fade over
        // that interval (at least kFadeSeconds), which ends about when the next reveal begins:
        // the steps chain into one even glide. One duration per reveal: its texels move together.
        const float now = float(clock_);
        const std::size_t before = events_.size();
        for (std::size_t bi = 0; bi < boxes.size(); ++bi) {
            const Rect& b = boxes[bi];
            if (b.x1 <= b.x0) continue;
            float gap = 1.0e9f;
            for (std::size_t k = 0; k < before; ++k) {
                const Event& e = events_[k];
                if (e.cells.x0 < b.x1 + kChainCells && b.x0 < e.cells.x1 + kChainCells && e.cells.y0 < b.y1 + kChainCells &&
                    b.y0 < e.cells.y1 + kChainCells)
                    gap = std::min(gap, now - e.time);
            }
            fadeLinear_ = t_.chain && gap <= kFadeMaxSeconds;
            fadeSeconds_ = fadeLinear_ ? std::max(gap, kFadeSeconds) : kFadeSeconds;
            rebuildTargets(b.x0, b.y0, b.x1, b.y1, changedDist[bi]);
            events_.push_back({b, now});
        }
        events_.erase(std::remove_if(events_.begin(), events_.end(), [&](const Event& e) { return now - e.time > kFadeMaxSeconds; }),
                      events_.end());
    }
    if (!active_.empty()) advanceFades(fade && !snap ? dt : 1.0e9f);
    updateSources(sources, dt);
    composeMarked();
}

}  // namespace d2k::render
