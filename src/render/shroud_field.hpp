#pragma once
// The Enhanced "Soft" shroud's darkness field (docs/enhanced-graphics.md "Soft shroud"): pure, no
// SDL (render/soft_shroud.* owns the texture; tests/game_test.cpp checks the rules below).
//
// From the shroud bytes of the cells (Cell::shroud) it keeps a darkness mask of kTexelsPerCell x
// kTexelsPerCell texels per cell (8 px texels), meant to be stretched with linear filtering.
// The gradient is analytic, not a blur of cells:
//   D  = the exact distance (px) from the texel centre to the nearest fully shrouded cell (low
//        nibble 1; rounded corners by construction), smoothed with a small gaussian (kSmoothPx)
//        so that the stair-steps of the reveal circles and the creases of the distance field
//        disappear;
//   q  = (D - kEdgeStart) / (kEdgeTiles * 32 - kEdgeStart), clamped to 0..1; light = smoothstep(q).
// Nothing hidden is revealed: a texel within one texel of a fully shrouded cell has q = 0, so
// the bilinear filter is exactly black over the whole area of every such cell.
//
// Small openings (a shooter's cell revealed by FireAt: one clear cell in a ring of edge pieces)
// keep their light: a round pool over the clear cell, falling off smoothly inside the ring. The pool
// stays when the opening joins a larger revealed area (the field depends on the order of the reveals
// there): the game never shrouds a cell again, so a lit cell never goes dark; only a cell that does
// become fully shrouded (a load) loses it.
//
// Unit light: the player's own (and allied) units and his buildings stand in the light. It is
// part of the same field, not a separate disc: one that the plain field leaves dim (a harvester
// - sight 1 - working at the frontier or alone in the dark, where the game has revealed only
// two tiles around it; a windtrap at the very edge) narrows the edge around itself, by the
// factor on q that brings its own spot up to kUnitTarget (at most 1 + kUnitGain), falling off
// smoothly to none kUnitOuter px away. One that stands in full light already changes nothing,
// so the edge keeps its width everywhere else. Sources are given per frame at their drawn
// (interpolated) positions with sub-pixel precision; a source that appears or vanishes fades
// in / out over kUnitFadeSeconds.
//
// Reveal dissolve: q (not the darkness) fades from what is shown to its new target over
// kFadeSeconds (ease-out), so the edge glides outward. A reveal that follows the last one next
// to it within kFadeMaxSeconds (a unit revealing cell after cell as it drives) fades linearly
// over that interval instead (at least kFadeSeconds): it ends about when the next one begins,
// so the steps chain into one even glide that keeps pace with the unit, with no pulse per cell.
// A target of 0 (a cell that became fully shrouded) and snaps (first build, loads, big changes,
// fade off) are shown at once.
//
// Incremental: only the region around changed cells is recomputed (identical to a full
// rebuild); per frame only the texels with a running fade and the gradient cells around
// sources whose light moved are touched.

#include <cstddef>
#include <cstdint>
#include <vector>

namespace d2k::render {

class ShroudField {
public:
    static constexpr int kTexelsPerCell = 4;
    static constexpr float kTexelPx = 32.0f / float(kTexelsPerCell);
    // The soft edge: black up to kEdgeStart px from a fully shrouded cell, full light kEdgeTiles
    // tiles from it (the owner's knob; 3 = the 0.0.4 look).
    static constexpr float kEdgeTiles = 3.0f;
    static constexpr float kEdgeStart = 16.0f;
    static constexpr float kSmoothPx = 20.0f;  // gaussian sigma of the distance smoothing
    static constexpr float kFadeSeconds = 0.35f, kFadeMaxSeconds = 1.0f;
    static constexpr int kSnapCells = 400;
    // Unit light (see above).
    static constexpr float kUnitGain = 2.0f, kUnitInner = 16.0f, kUnitOuter = 112.0f;
    static constexpr float kUnitTarget = 0.9f;  // the q a source lifts its own position to (light 0.97)
    static constexpr float kUnitFadeSeconds = 0.3f;

    struct Tuning {
        float edgeTiles = kEdgeTiles, edgeStart = kEdgeStart, smoothPx = kSmoothPx;
        float unitGain = kUnitGain, unitInner = kUnitInner, unitOuter = kUnitOuter, unitTarget = kUnitTarget;
        bool chain = true;  // the linear chained fades of slow reveals
    };
    // A light source under a stable slot id: a pixel rect (a unit: its drawn position, x0 == x1
    // and y0 == y1; a building: its art box).
    struct Source {
        std::uint32_t slot;
        float x0, y0, x1, y1;
    };
    struct Rect { int x0, y0, x1, y1; };  // texels, x1 / y1 exclusive

    // A new map (or a new World): everything black, the next update() builds it in full.
    void reset(int cellsW, int cellsH, std::size_t slots, const Tuning& t);
    void reset(int cellsW, int cellsH, std::size_t slots) { reset(cellsW, cellsH, slots, Tuning()); }

    // One frame: the cells' shroud bytes (row-major, cellsW * cellsH), the light sources, the
    // frame's real time. fade off or snap: every change is shown at once.
    void update(const std::uint8_t* shroud, const std::vector<Source>& sources, float dt, bool fade, bool snap);
    // Whether the last update() showed its changes at once (a snap: first build, load, big change, fade off).
    bool snapped() const { return snapNow_; }

    int width() const { return tw_; }
    int height() const { return th_; }
    // ABGR8888, black with alpha = darkness.
    const std::vector<std::uint32_t>& pixels() const { return px_; }
    // The texel rects whose pixels changed in the last update().
    const std::vector<Rect>& dirty() const { return dirty_; }
    // The shown darkness (0..1) at map pixel (x, y), bilinear between the texel centres as the
    // GPU's linear clamp-to-edge sampler reads the mask; 1 outside the map (and before a build).
    // 3D models: a flyer's fade at the edge of the shroud (render3d/models.cpp).
    float darknessAt(float x, float y) const;

    // (tests / debugging)
    float target(int tx, int ty) const { return qT_[std::size_t(ty) * std::size_t(tw_) + std::size_t(tx)]; }
    float shown(int tx, int ty) const { return qS_[std::size_t(ty) * std::size_t(tw_) + std::size_t(tx)]; }
    int alpha(int tx, int ty) const { return int(px_[std::size_t(ty) * std::size_t(tw_) + std::size_t(tx)] >> 24); }
    std::size_t fading() const { return active_.size(); }
    std::size_t composed() const { return composed_; }  // texels looked at by the last update()

private:
    struct Slot {
        float x0 = 0, y0 = 0, x1 = 0, y1 = 0;
        float strength = 0;  // the fade-in / fade-out, 0..1
        float extra = 0;     // what it adds to the factor on q at its own position (0 = none)
        std::uint32_t seen = 0;
        bool used = false;
    };
    bool hiddenCell(int cx, int cy) const {
        return cx >= 0 && cy >= 0 && cx < cw_ && cy < ch_ && (cells_[std::size_t(cy) * std::size_t(cw_) + std::size_t(cx)] & 0xF) == 1;
    }
    bool clearCell(int cx, int cy) const {
        return cx >= 0 && cy >= 0 && cx < cw_ && cy < ch_ && (cells_[std::size_t(cy) * std::size_t(cw_) + std::size_t(cx)] & 0xF) == 0;
    }
    bool holeCell(int cx, int cy) const;
    void rowDistances(int cy);
    float distanceAt(int tx, int ty) const;
    Rect rebuildDistance(int cx0, int cy0, int cx1, int cy1);  // cell rect, exclusive
    void rebuildTargets(int cx0, int cy0, int cx1, int cy1, const Rect& changed);
    void setTarget(std::size_t i, float q);
    void updateSources(const std::vector<Source>& in, float dt);
    void markSource(const Slot& s);
    void advanceFades(float dt);
    void mark(int tx0, int ty0, int tx1, int ty1);  // texel rect (exclusive) to compose
    float gainAt(int tx, int ty) const;
    float shownAt(float x, float y) const;
    void compose(std::size_t i, int tx, int ty);
    void composeMarked();

    Tuning t_;
    int cw_ = 0, ch_ = 0, tw_ = 0, th_ = 0;
    float width_ = 80.0f, cap_ = 128.0f;  // the edge's width (px), the largest distance kept
    int reach_ = 4;                       // cells: reach of a cell change on the distance
    int blurR_ = 6;                       // texels: the smoothing kernel's radius
    std::vector<float> kernel_;
    bool built_ = false, snapNow_ = true;
    double clock_ = 0;

    std::vector<std::uint8_t> cells_;   // the shroud bytes the field was built from
    std::vector<float> rowDist_;        // per cell row and texel column: px to the nearest fully shrouded cell of the row
    std::vector<float> dist_, smooth_, tmp_;
    std::vector<std::uint8_t> cellBand_;  // per cell: has texels inside the gradient (0 < target < 1)
    // The dissolve: per texel the target, the value the fade started from, the value shown, the
    // fade's progress (1 = done) and its duration.
    std::vector<float> qT_, qF_, qS_, fadeT_, fadeDur_;
    // Per texel the most light a small opening has given it (kept: see rebuildTargets).
    std::vector<float> holeFloor_;
    std::vector<std::uint8_t> flags_;  // 1 = in active_, 2 = linear fade
    std::vector<std::uint32_t> active_;
    std::vector<std::uint32_t> px_;
    // The recent reveals (changed cell boxes with their time) and the dissolve of the one being
    // rebuilt (see update()).
    struct Event {
        Rect cells;
        float time;
    };
    std::vector<Event> events_;
    float fadeSeconds_ = kFadeSeconds;
    bool fadeLinear_ = false;

    // Unit light.
    std::vector<Slot> slots_;
    std::vector<std::uint32_t> used_, usedNext_, lit_;  // slots in use; those that add light
    std::vector<std::vector<std::uint32_t>> buckets_;
    int bw_ = 0, bh_ = 0;
    std::uint32_t stamp_ = 0;

    // This update: the cells (each once: cellStamp_) and the fading texels to compose, and per
    // 16x16-cell block the box of the texels whose pixel changed.
    std::vector<std::uint32_t> marks_, fadeMarks_, cellStamp_;
    std::uint32_t composeStamp_ = 1;
    std::vector<Rect> boxes_;
    int mbw_ = 0, mbh_ = 0;
    std::vector<Rect> dirty_;
    std::size_t composed_ = 0;
};

}  // namespace d2k::render
