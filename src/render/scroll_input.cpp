#include "render/scroll_input.hpp"

#include <algorithm>
#include <cmath>

namespace d2k::render {

namespace {
bool fractional(float v) { return std::fabs(v - std::round(v)) > 1e-3f; }
constexpr double kStreamGap = 0.06;  // s: events closer than this belong to one trackpad gesture / momentum
}  // namespace

void ScrollClassifier::settle() {
    score_ = std::clamp(score_, -3, 3);
    if (score_ >= 2) kind_ = ScrollKind::Trackpad;
    else if (score_ <= -2) kind_ = ScrollKind::Mouse;
}

ScrollKind ScrollClassifier::wheel(float x, float y, double t) {
    const double gap = t - lastT_;
    lastT_ = t;
    if (fractional(x) || fractional(y)) score_ += 2;
    else if (x != 0.0f) score_ += 1;
    else if (!(kind_ == ScrollKind::Trackpad && gap < kStreamGap)) score_ -= 2;
    settle();
    return kind_;
}

ScrollKind ScrollClassifier::pinch(double t) {
    lastT_ = t;
    score_ = 3;
    settle();
    return kind_;
}

}  // namespace d2k::render
