#pragma once
// The frame times of a battle for opend2k.log: a line after 5, 10, 20, 30 and 60 s of play, then one a minute, so a player's
// log shows how fast the game ran and whether it was slow only at the start. Pure logic (no SDL): game_test checks it.

#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>

namespace d2k::platform {

class FrameReport {
public:
    // One frame: its whole time, the processor's part (update and drawing) and the present (waiting for the graphics chip
    // and the display). True: a line is due, see line().
    bool add(double frameMs, double cpuMs, double presentMs) {
        if (frameMs <= 0 || frameMs > 5000) return false;  // (the app was in the background)
        frames_.push_back(float(frameMs));
        cpu_ += cpuMs;
        cpuMax_ = std::max(cpuMax_, cpuMs);
        present_ += presentMs;
        const double before = ms_;
        ms_ += frameMs;
        for (const double at : {5e3, 10e3, 20e3, 30e3})
            if (before < at && ms_ >= at) return true;
        return int(before / 60e3) != int(ms_ / 60e3);
    }
    // The frames since the last line; starts the next stretch.
    std::string line() {
        const std::size_t n = frames_.size();
        if (!n) return {};
        double sum = 0;
        for (const float f : frames_) sum += f;
        std::sort(frames_.begin(), frames_.end());
        char out[240];
        std::snprintf(out, sizeof out, "%.0f to %.0f s: %.1f fps, frame %.1f ms (95 %% under %.1f, longest %.0f), CPU %.1f ms (longest %.0f), present %.1f ms",
                      std::max(0.0, (ms_ - sum) / 1000), ms_ / 1000, 1000 * double(n) / sum, sum / double(n), double(frames_[std::min(n - 1, n * 95 / 100)]),
                      double(frames_.back()), cpu_ / double(n), cpuMax_, present_ / double(n));
        frames_.clear();
        cpu_ = cpuMax_ = present_ = 0;
        return out;
    }
    std::size_t frames() const { return frames_.size(); }
    void restart() { *this = FrameReport{}; }

private:
    std::vector<float> frames_;
    double ms_ = 0, cpu_ = 0, cpuMax_ = 0, present_ = 0;
};

}  // namespace d2k::platform
