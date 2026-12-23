#pragma once
// Which parts of the ground the cache holds (docs/3d-mode.md "Ground cache"; render3d/ground_cache.* draws them). No SDL here.
//
// The Reimagined ground's look - materials, scans, spice, concrete - depends on the place only, so it is drawn once into square
// tiles seen from above and every frame only lights them. A tile of level l has 2^(l / 2) texels per world px. Each pixel of
// the picture reads the level whose texels are at least as dense as its pixels at that view depth, so the levels lie in bands
// across a tilted view and follow the zoom. A tile that is not there yet is baked, a few per frame; until then the renderer
// draws that part of the ground the old way (the same look, only slower), so nothing is ever blurred or missing.
// On a phone "slower" is half a second per frame (iPhone 16 Pro Max, 2026-12-23), so there `soft` is on: a few much coarser tiles
// (the base) of all that is in view are always there, and the ground is soft for some frames instead.

#include "render3d/math3d.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace d2k::render3d {

struct GroundTile {
    int level = 0, x = 0, y = 0;  // its place among the tiles of its level: world px / size, rounded down
    bool operator==(const GroundTile&) const = default;
};

struct GroundRect {
    float x0 = 0, z0 = 0, x1 = 0, z1 = 0;  // world px
    bool overlaps(const GroundRect& o) const { return x0 < o.x1 && o.x0 < x1 && z0 < o.z1 && o.z0 < z1; }
};

// What selects the tiles: a camera, `sharp` = the wanted texels per pixel of the picture (terrain3_fs knows the same rule).
struct GroundView {
    Vec3 eye, fwd, right, up;
    float tanX = 1, tanY = 1;  // half the picture's extent at view depth 1
    float ppu = 1;             // pixels per world px at view depth 1
};

class GroundTiles {
public:
    static constexpr int kInner = 256, kBorder = 8, kSize = kInner + 2 * kBorder;  // texels of a tile; the border is for the filter
    static constexpr int kMinLevel = -6, kMaxLevel = 8, kLevels = kMaxLevel - kMinLevel + 1;
    static constexpr int kPage = 64;  // the page table repeats after this many tiles
    static constexpr int kJobOverhead = 2000;  // a job's fixed cost, in texels

    static float density(int level) { return std::exp2(0.5f * float(level)); }  // texels per world px
    static float worldSize(int level) { return float(kInner) / density(level); }
    // The level for view depth z; k = GroundView::ppu x sharp.
    static int levelFor(float k, float z) {
        return std::clamp(int(std::ceil(2.0f * std::log2(k / std::max(z, 1.0f)))), kMinLevel, kMaxLevel);
    }
    // The base levels are every fourth one (-6, -2, 2, 6). The one under level l is two to five levels coarser (terrain3_fs knows
    // the same rule); the two coarsest levels stand on the coarsest.
    static int baseLevel(int l) { return l < kMinLevel + 2 ? kMinLevel : (l - 2 - kMinLevel) / 4 * 4 + kMinLevel; }
    static GroundRect rectOf(const GroundTile& t) {
        const float s = worldSize(t.level);
        return {float(t.x) * s, float(t.y) * s, float(t.x + 1) * s, float(t.y + 1) * s};
    }

    struct Job {  // bake the texels [x0, x1) x [y0, y1) of the slot's square
        int slot = 0;
        GroundTile tile;
        int x0 = 0, y0 = 0, x1 = kSize, y1 = kSize;
    };
    struct Params {
        GroundView view;
        GroundRect domain;       // where there is ground to bake
        float sharp = 1.0f;      // wanted texels per pixel
        int budget = 0;          // texels to bake this frame
        std::uint32_t stamp = 0;  // of the sun: tiles baked under another one are baked again when nothing else is to do
        bool hold = false;       // bake nothing new (the camera jumps about)
        bool soft = false;       // keep the base of the view: never missing, soft for a moment instead
    };

    void reset(int slots) {
        slots_.assign(std::size_t(std::max(0, slots)), {});
        where_.clear();
        jobs_.clear();
        missing_.clear();
        page_.assign(std::size_t(kPage) * kPage * kLevels, 0);
        bias_ = 1.0f;
        tight_ = 0;
        last_ = {};
        pageDirty_ = true;
    }
    // More slots; the tiles that are there stay where they are.
    void grow(int slots) {
        slots_.resize(std::size_t(std::max(slots, int(slots_.size()))));
        bias_ = 1.0f;
        tight_ = 0;
    }
    int slots() const { return int(slots_.size()); }
    // For how many frames in a row there were too few of them (bias() below 1).
    int tight() const { return tight_; }
    bool used(int slot) const { return slots_[std::size_t(slot)].used; }
    int ready() const { return int(where_.size()); }
    // Everything has to be baked again (another map, another look).
    void clear() { reset(slots()); }
    // The look of the ground there changed: the old picture stays until the new one is baked, first thing in the next frames.
    void invalidate(const GroundRect& r) {
        for (Slot& s : slots_) {
            if (!s.used) continue;
            const float d = density(s.tile.level);
            const GroundRect t = rectOf(s.tile);
            const float b = float(kBorder);
            // (whole pairs of texels: the colours have half the size)
            const auto at = [&](float w, int up) { return std::clamp((int(std::floor(w * d + b)) + up) / 2 * 2, 0, kSize); };
            const int x0 = at(r.x0 - t.x0, 0), y0 = at(r.z0 - t.z0, 0), x1 = at(r.x1 - t.x0, 3), y1 = at(r.z1 - t.z0, 3);
            if (x1 <= x0 || y1 <= y0) continue;
            if (s.x1 <= s.x0) s.x0 = x0, s.y0 = y0, s.x1 = x1, s.y1 = y1;
            else s.x0 = std::min(s.x0, x0), s.y0 = std::min(s.y0, y0), s.x1 = std::max(s.x1, x1), s.y1 = std::max(s.y1, y1);
        }
    }

    // Once per frame. heights(rect) -> pair(lowest, highest ground there); lit(rect) -> false where it is all black (never baked).
    // Afterwards jobs() are to be baked before the picture is drawn, page() tells the shader what is where, and missing() is
    // the ground in view that has no tile yet.
    template <class Heights, class Lit>
    void update(const Params& p, Heights&& heights, Lit&& lit) {
        ++frame_;
        jobs_.clear();
        missing_.clear();
        if (slots_.empty()) return;
        // Too much ground in view for the slots (a tilted camera on a large screen): fewer texels per pixel, back as soon as it fits.
        const int room = int(slots_.size()) - int(slots_.size()) / 12;
        for (int tries = 0; tries < 8; ++tries) {
            select(p, p.sharp * bias_, heights, lit, wanted_);
            findBase(p.soft);
            if (int(wanted_.size() + base_.size()) <= room || bias_ < 0.3f) break;
            bias_ *= 0.84f;
            roomy_ = 0;
        }
        if (bias_ < 1.0f && int(wanted_.size()) * 10 < room * 6 && ++roomy_ > 30) bias_ = std::min(1.0f, bias_ / 0.84f), roomy_ = 0;
        tight_ = bias_ < 1.0f ? tight_ + 1 : 0;

        fresh_.clear();
        int budget = p.budget;
        const auto add = [&](int slot, int x0, int y0, int x1, int y1) {
            jobs_.push_back({slot, slots_[std::size_t(slot)].tile, x0, y0, x1, y1});
            budget -= (x1 - x0) * (y1 - y0) + kJobOverhead;
        };
        // 1. What is in view and shows an old picture.
        for (const Want& w : wanted_) {
            const int i = find(w.tile);
            if (i < 0) {
                fresh_.push_back(w);
                continue;
            }
            Slot& s = slots_[std::size_t(i)];
            s.wanted = frame_;
            if (s.x1 > s.x0 && (budget > 0 || jobs_.empty())) {
                add(i, s.x0, s.y0, s.x1, s.y1);
                s.x0 = s.x1 = 0;
            }
        }
        // The base of the view, whatever the budget says (a dozen tiles after a jump, hardly ever one while the camera moves).
        for (const GroundTile& t : base_)
            if (const int i = find(t); i >= 0) slots_[std::size_t(i)].wanted = frame_;
        for (const GroundTile& t : base_) {
            int i = find(t);
            if (i < 0) {
                if ((i = claim(t)) < 0) break;
                slots_[std::size_t(i)].stamp = p.stamp;
                add(i, 0, 0, kSize, kSize);
            } else if (Slot& s = slots_[std::size_t(i)]; s.x1 > s.x0 && budget > 0 && !inJobs(i)) {
                add(i, s.x0, s.y0, s.x1, s.y1);
                s.x0 = s.x1 = 0;
            }
        }
        // 2. What is in view and not there, the middle of the view first; then what the camera is moving to.
        std::sort(fresh_.begin(), fresh_.end(), [](const Want& a, const Want& b) { return a.order < b.order; });
        const auto bake = [&](const GroundTile& t) {
            const int i = claim(t);
            if (i < 0) return false;
            slots_[std::size_t(i)].stamp = p.stamp;
            add(i, 0, 0, kSize, kSize);
            return true;
        };
        for (const Want& w : fresh_) {
            if (p.hold || budget < kSize * kSize / 2) break;
            if (find(w.tile) >= 0) continue;  // (it is a base tile, baked just now)
            if (!bake(w.tile)) break;
        }
        if (!p.hold && budget >= kSize * kSize / 2 && last_.valid) {
            Params q = p;
            q.view = ahead(p.view);
            select(q, p.sharp * bias_, heights, lit, ahead_);
            std::sort(ahead_.begin(), ahead_.end(), [](const Want& a, const Want& b) { return a.order < b.order; });
            for (const Want& w : ahead_) {
                if (const int i = find(w.tile); i >= 0) slots_[std::size_t(i)].wanted = std::max(slots_[std::size_t(i)].wanted, frame_ - 1);
                else if (budget < kSize * kSize / 2 || !bake(w.tile)) break;
                else slots_[std::size_t(jobs_.back().slot)].wanted = frame_ - 1;
            }
        }
        // 3. A new sun (the day goes on): one tile per frame, when there is nothing else to do.
        if (jobs_.empty())
            for (const Want& w : wanted_)
                if (const int i = find(w.tile); i >= 0 && slots_[std::size_t(i)].stamp != p.stamp) {
                    slots_[std::size_t(i)].stamp = p.stamp;
                    add(i, 0, 0, kSize, kSize);
                    break;
                }
        if (jobs_.empty())
            for (const GroundTile& t : base_)
                if (const int i = find(t); i >= 0 && slots_[std::size_t(i)].stamp != p.stamp) {
                    slots_[std::size_t(i)].stamp = p.stamp;
                    add(i, 0, 0, kSize, kSize);
                    break;
                }
        for (const Want& w : fresh_)
            if (find(w.tile) < 0 && !covered(w.tile, p.soft)) missing_.push_back(rectOf(w.tile));
        last_ = {p.view, true};
        buildPage(p.view);
    }

    const std::vector<Job>& jobs() const { return jobs_; }
    // The jobs never reached the graphics chip.
    void jobsLost() {
        for (const Job& j : jobs_) {
            Slot& s = slots_[std::size_t(j.slot)];
            if (s.used) where_.erase(key(s.tile));
            s = {};
        }
        jobs_.clear();
    }
    bool missing(const GroundRect& r) const {
        for (const GroundRect& m : missing_)
            if (m.overlaps(r)) return true;
        return false;
    }
    bool complete() const { return missing_.empty(); }
    int wanted() const { return int(wanted_.size()); }
    float bias() const { return bias_; }
    // kPage x (kPage * kLevels) entries, RGBA8: red + 256 x green = the slot, alpha 255 = there is a tile. The entry of tile
    // (x, y) of level l is (x & 63, (y & 63) + 64 * (l - kMinLevel)). True once after every change.
    const std::vector<std::uint32_t>& page() const { return page_; }
    bool takePageDirty() { return std::exchange(pageDirty_, false); }
    int slotAt(const GroundTile& t) const { return find(t); }  // -1 = not there

private:
    struct Slot {
        GroundTile tile;
        bool used = false;
        std::uint64_t wanted = 0;
        std::uint32_t stamp = 0;
        int x0 = 0, y0 = 0, x1 = 0, y1 = 0;  // texels with an old picture
    };
    struct Want {
        GroundTile tile;
        float order = 0;
    };
    static std::uint64_t key(const GroundTile& t) {
        return std::uint64_t(std::uint8_t(t.level - kMinLevel)) << 48 | std::uint64_t(std::uint32_t(t.y) & 0xFFFFFFu) << 24 | (std::uint32_t(t.x) & 0xFFFFFFu);
    }
    int find(const GroundTile& t) const {
        const auto it = where_.find(key(t));
        return it == where_.end() ? -1 : it->second;
    }
    // A slot for a new tile: a free one, else the one nothing has asked for the longest. -1: all of them are in view.
    int claim(const GroundTile& t) {
        int best = -1;
        for (int i = 0; i < int(slots_.size()); ++i) {
            const Slot& s = slots_[std::size_t(i)];
            if (!s.used) {
                best = i;
                break;
            }
            if (s.wanted + 1 < frame_ && (best < 0 || s.wanted < slots_[std::size_t(best)].wanted)) best = i;
        }
        if (best < 0) return -1;
        Slot& s = slots_[std::size_t(best)];
        if (s.used) where_.erase(key(s.tile));
        s = {};
        s.tile = t;
        s.used = true;
        s.wanted = frame_;
        where_[key(t)] = best;
        return best;
    }
    // Whether the shader finds a picture everywhere under a tile that is not there: it looks one level coarser, then one and two finer.
    bool covered(const GroundTile& t, bool soft) const {
        const GroundRect r = rectOf(t);
        for (const int l : {t.level - 1, t.level + 1, t.level + 2, soft ? baseLevel(t.level) : kMinLevel - 1}) {
            if (l < kMinLevel || l > kMaxLevel) continue;
            const float s = worldSize(l), e = 1e-3f * s;
            bool all = true;
            for (int y = int(std::floor((r.z0 + e) / s)); all && y <= int(std::floor((r.z1 - e) / s)); ++y)
                for (int x = int(std::floor((r.x0 + e) / s)); all && x <= int(std::floor((r.x1 - e) / s)); ++x) all = find({l, x, y}) >= 0;
            if (all) return true;
        }
        return false;
    }
    // The coarse tiles under everything in view (none: soft is off).
    void findBase(bool soft) {
        base_.clear();
        if (!soft) return;
        baseSeen_.clear();
        for (const Want& w : wanted_) {
            const int l = baseLevel(w.tile.level);
            const GroundRect r = rectOf(w.tile);
            const float s = worldSize(l), e = 1e-3f * worldSize(w.tile.level);
            for (int y = int(std::floor((r.z0 + e) / s)); y <= int(std::floor((r.z1 - e) / s)); ++y)
                for (int x = int(std::floor((r.x0 + e) / s)); x <= int(std::floor((r.x1 - e) / s)); ++x)
                    if (baseSeen_.insert(key({l, x, y})).second) base_.push_back({l, x, y});
        }
    }
    bool inJobs(int slot) const {
        for (const Job& j : jobs_)
            if (j.slot == slot) return true;
        return false;
    }
    // The camera a quarter of a second on, if it goes on as in the last frame.
    GroundView ahead(const GroundView& v) const {
        constexpr float k = 15;
        const GroundView& o = last_.view;
        GroundView a = v;
        a.eye = v.eye + (v.eye - o.eye) * k;
        a.fwd = normalize(v.fwd + (v.fwd - o.fwd) * k);
        a.right = normalize(v.right + (v.right - o.right) * k);
        a.up = cross(a.right, a.fwd);
        // (never quite still, so that the next row of tiles is there before it is needed)
        a.tanX *= 1.08f;
        a.tanY *= 1.08f;
        return a;
    }
    template <class Heights, class Lit>
    void select(const Params& p, float sharp, Heights&& heights, Lit&& lit, std::vector<Want>& out) const {
        out.clear();
        const GroundView& v = p.view;
        const float k = v.ppu * sharp;
        const auto [low, high] = heights(p.domain);
        // Where the picture's corners meet the ground: the whole footprint and its depths.
        float zMin = 1e30f, zMax = 0;
        GroundRect all{1e30f, 1e30f, -1e30f, -1e30f};
        const float reach = 40.0f * std::max(1.0f, v.eye.y - low);
        for (int c = 0; c < 4; ++c) {
            const Vec3 d = v.fwd + v.right * ((c & 1) ? v.tanX : -v.tanX) + v.up * ((c & 2) ? v.tanY : -v.tanY);
            for (const float h : {low, high}) {
                const float z = d.y < -1e-4f ? std::clamp((h - v.eye.y) / d.y, 0.0f, reach) : reach;
                zMin = std::min(zMin, z);
                zMax = std::max(zMax, z);
                all.x0 = std::min(all.x0, v.eye.x + d.x * z), all.x1 = std::max(all.x1, v.eye.x + d.x * z);
                all.z0 = std::min(all.z0, v.eye.z + d.z * z), all.z1 = std::max(all.z1, v.eye.z + d.z * z);
            }
        }
        const Vec3 side[4] = {v.right + v.fwd * v.tanX, v.right * -1.0f + v.fwd * v.tanX, v.up + v.fwd * v.tanY, v.up * -1.0f + v.fwd * v.tanY};
        const auto spread = [](const Vec3& n, float ex, float ey, float ez) { return std::fabs(n.x) * ex + std::fabs(n.y) * ey + std::fabs(n.z) * ez; };
        for (int l = levelFor(k, zMin); l >= levelFor(k, zMax); --l) {
            // The band of depths this level serves.
            const float z0 = l == kMaxLevel ? 0.0f : k * std::exp2(-0.5f * float(l)), z1 = l == kMinLevel ? 1e30f : k * std::exp2(-0.5f * float(l - 1));
            GroundRect r = all;
            if (std::fabs(v.up.y) > 0.1f) {  // (its own box: a far band is wide, the near ones are small)
                GroundRect b{1e30f, 1e30f, -1e30f, -1e30f};
                for (int c = 0; c < 8; ++c) {
                    const float z = std::clamp((c & 1) ? z1 : z0, zMin, zMax), h = (c & 2) ? high : low;
                    const Vec3 q = v.eye + v.fwd * z + v.right * (((c & 4) ? v.tanX : -v.tanX) * z) + v.up * ((h - v.eye.y - v.fwd.y * z) / v.up.y);
                    b.x0 = std::min(b.x0, q.x), b.x1 = std::max(b.x1, q.x), b.z0 = std::min(b.z0, q.z), b.z1 = std::max(b.z1, q.z);
                }
                r = {std::max(r.x0, b.x0), std::max(r.z0, b.z0), std::min(r.x1, b.x1), std::min(r.z1, b.z1)};
            }
            r = {std::max(r.x0, p.domain.x0), std::max(r.z0, p.domain.z0), std::min(r.x1, p.domain.x1), std::min(r.z1, p.domain.z1)};
            if (r.x1 <= r.x0 || r.z1 <= r.z0) continue;
            const float s = worldSize(l);
            for (int y = int(std::floor(r.z0 / s)); y <= int(std::floor(r.z1 / s)); ++y)
                for (int x = int(std::floor(r.x0 / s)); x <= int(std::floor(r.x1 / s)); ++x) {
                    const GroundTile t{l, x, y};
                    GroundRect q = rectOf(t);
                    if (!q.overlaps(p.domain)) continue;
                    const auto [h0, h1] = heights(q);
                    const float ex = 0.5f * s, ey = 0.5f * (h1 - h0) + 1.0f;
                    const Vec3 c{q.x0 + ex - v.eye.x, 0.5f * (h0 + h1) - v.eye.y, q.z0 + ex - v.eye.z};
                    bool in = true;
                    for (const Vec3& n : side) in = in && dot(c, n) + spread(n, ex, ey, ex) >= 0;
                    const float z = dot(c, v.fwd), dz = spread(v.fwd, ex, ey, ex);
                    if (!in || z + dz < z0 || z - dz > z1 || !lit(q)) continue;
                    // (how far from the middle of the picture, in its own size)
                    const float sx = dot(c, v.right) / (std::max(z, 1.0f) * v.tanX), sy = dot(c, v.up) / (std::max(z, 1.0f) * v.tanY);
                    out.push_back({t, sx * sx + sy * sy});
                }
        }
    }
    void buildPage(const GroundView& v) {
        // The tiles round the middle of the view only: farther ones could stand in another one's place.
        const float t = v.fwd.y < -1e-3f ? std::min(v.eye.y / -v.fwd.y, 1e5f) : 0.0f;
        const float cx = v.eye.x + v.fwd.x * t, cz = v.eye.z + v.fwd.z * t;
        next_.assign(page_.size(), 0);
        for (std::size_t i = 0; i < slots_.size(); ++i) {
            const Slot& s = slots_[i];
            if (!s.used) continue;
            const float size = worldSize(s.tile.level);
            if (std::abs(s.tile.x - int(std::floor(cx / size))) >= kPage / 2 || std::abs(s.tile.y - int(std::floor(cz / size))) >= kPage / 2) continue;
            const int px = s.tile.x & (kPage - 1), py = (s.tile.y & (kPage - 1)) + kPage * (s.tile.level - kMinLevel);
            next_[std::size_t(py) * kPage + std::size_t(px)] = std::uint32_t(i) | 0xFF000000u;
        }
        if (next_ != page_) {
            page_.swap(next_);
            pageDirty_ = true;
        }
    }

    struct Last {
        GroundView view;
        bool valid = false;
    };
    std::vector<Slot> slots_;
    std::unordered_map<std::uint64_t, int> where_;
    std::vector<Want> wanted_, fresh_, ahead_;
    std::vector<GroundTile> base_;
    std::unordered_set<std::uint64_t> baseSeen_;
    std::vector<Job> jobs_;
    std::vector<GroundRect> missing_;
    std::vector<std::uint32_t> page_, next_;
    bool pageDirty_ = true;
    std::uint64_t frame_ = 1;
    float bias_ = 1.0f;
    int roomy_ = 0, tight_ = 0;
    Last last_;
};

}  // namespace d2k::render3d
