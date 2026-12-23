#pragma once
// Levels of detail (docs/3d-models.md "Levels of detail"): which of a model's simpler versions (formats::Model3D::levels, written by
// tools/models/model_levels.py) a draw uses. Without SDL (tests/model_sides_test.cpp).

#include <cstdint>
#include <unordered_map>

namespace d2k::render3d {

// A level may be shown while a world pixel covers at most size(l) real pixels of the rendered picture; the finest level first.
// `last` = what was drawn before (0 = the full model, l + 1 = level l; -1 = nothing yet): it stays until the picture is kHold
// past the limit, so a slow zoom changes each model once and never back and forth.
constexpr float kLevelHold = 1.06f;
// From this share of the finest level's limit on the full model's textures are made as sharp as the picture: in time for the switch.
constexpr float kNearFull = 0.75f;
template <class Size> int pickLevel(int count, Size&& size, float px, int last = -1) {
    const auto at = [&](float p) {
        int l = 0;
        while (l < count && p <= size(l)) ++l;
        return l;
    };
    if (last < 0 || last > count) return at(px);
    const int fine = at(px * kLevelHold), coarse = at(px / kLevelHold);
    return last < fine ? fine : last > coarse ? coarse : last;
}

// The picture's scale as the levels count it. px: view pixels per world pixel at the object, times the object's own scale.
struct LevelView {
    float pixels = 1;   // real pixels per view pixel (3D resolution; a view pixel already follows Retina, the render scale and a split)
    float closest = 0;  // view pixels per world pixel at the closest zoom (0 = unknown)
    float detail = 1;   // the quality levels' number: 0.7 = simpler models earlier, 1.4 = later
    // What is as large as at the closest zoom is always the full model, however few pixels the picture has (kNear of it: the
    // front of a tilted view).
    static constexpr float kNear = 0.75f;
    float of(float px) const { return closest > 0 && px >= kNear * closest ? 1e30f : px * pixels * detail; }
};

// What every object was drawn as in the last frames: in the picture, in the shadow map, in the camera's depth.
class LevelMemory {
public:
    enum Pass { Picture, Shadow, Depth };
    template <class Size> int pick(std::uint64_t key, Pass pass, int count, Size&& size, float px) {
        Seen& s = seen_[key];
        s.frame = frame_;
        return s.level[pass] = std::int8_t(pickLevel(count, size, px, s.level[pass]));
    }
    void nextFrame() {
        if (++frame_ % 64 == 0) std::erase_if(seen_, [&](const auto& e) { return frame_ - e.second.frame > 64; });
    }
    void clear() { seen_.clear(); }
    std::size_t size() const { return seen_.size(); }

private:
    struct Seen {
        std::uint32_t frame = 0;
        std::int8_t level[3] = {-1, -1, -1};
    };
    std::unordered_map<std::uint64_t, Seen> seen_;
    std::uint32_t frame_ = 0;
};

}  // namespace d2k::render3d
