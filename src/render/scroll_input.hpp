// Scroll wheel vs trackpad (issue #9): a two-finger scroll on a trackpad must pan the map, a mouse wheel
// zooms it. Pure (no SDL; tested by game_test): feed it the wheel events, it tells which device kind they
// look like. Presentation / input only.
#pragma once

namespace d2k::render {

enum class ScrollKind { Mouse, Trackpad };

// "Auto" classifier with hysteresis. Evidence per wheel event:
//  - a fractional x or y (macOS trackpads report precise deltas) is strong trackpad evidence (+2);
//  - a horizontal component is weak trackpad evidence (+1);  (start: a mouse, score 0)
//  - whole-number steps arriving apart (a mouse notch) are strong mouse evidence (-2), unless they
//    continue a stream of events that is already trackpad (momentum can hit whole numbers: neutral).
// The score is clamped to [-3, 3]; the kind only changes at +2 / -2, so one odd event never flips it.
// Pinch events are always a trackpad.
class ScrollClassifier {
public:
    ScrollKind kind() const { return kind_; }
    // x / y as SDL reports them, t in seconds. Returns the kind AFTER this event.
    ScrollKind wheel(float x, float y, double t);
    ScrollKind pinch(double t);
    void reset() { *this = ScrollClassifier{}; }
    int score() const { return score_; }

private:
    void settle();
    ScrollKind kind_ = ScrollKind::Mouse;
    int score_ = 0;
    double lastT_ = -1000.0;
};

}  // namespace d2k::render
