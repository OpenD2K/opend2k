#pragma once
// Small immediate-mode UI toolkit for the menus and the pause screen, drawn with SDL shapes and
// the original FONT.FNT (via render::TextRenderer) — or SDL's built-in debug font before any
// game data is available. The modern (Enhanced) pages switch it to the embedded TrueType UI font
// (Play, render/ttf_font.hpp: UTF-8 + Cyrillic, like the in-game panel) with a ModernScope; the
// original .uil pages keep the bitmap font. Mouse and keyboard: Up/Down/Tab move the focus, Left/Right change
// choices and sliders (or move the focus), Enter/Space activate, Esc is reported to the page.
// Touch (SDL's mouse events with which == SDL_TOUCH_MOUSEID: the iPad's menus): a tap is a click;
// a vertical drag past a few points scrolls the list / scroll area / grid it started in (with
// momentum after the finger lifts) and cancels the press, so nothing gets selected or activated;
// a horizontal drag moves a slider. List rows are selected when a touch is released, not pressed.

#include "render/text.hpp"

#include <initializer_list>
#include <memory>
#include <string>
#include <vector>

#include <SDL3/SDL.h>

namespace d2k::render {
class TtfFont;
}

namespace d2k::platform {

using render::Colour;

// Dune 2000 palette shared with the in-game skin (render/ui_skin.*): warm dark browns / leather,
// bronze-copper metal, sand-amber highlights.
namespace theme {
inline constexpr Colour kText{238, 224, 196, 255};
inline constexpr Colour kDim{176, 156, 124, 255};
inline constexpr Colour kAccent{240, 180, 84, 255};
inline constexpr Colour kTitle{255, 214, 140, 255};
inline constexpr Colour kDisabled{118, 104, 88, 255};
inline constexpr Colour kPanel{30, 20, 13, 214};
inline constexpr Colour kEdge{150, 102, 52, 255};
inline constexpr Colour kBad{240, 110, 90, 255};
}  // namespace theme

enum class Align { Left, Centre, Right };
enum class ButtonStyle { Normal, Primary, Subtle };

struct ListRow {
    std::string text;
    std::string detail;  // right-aligned, dimmer
    bool enabled = true;
};

struct LineEdit;

// Width of the part of a row (from its left edge) where hovering shows the row's description: the label half (55 %),
// cut short where the value widget starts (`valueLeftOffset` from the row's left edge), so the tip never covers a
// choice's arrows / value or a slider's track.
inline float describeZoneWidth(float rowW, float valueLeftOffset) {
    const float w = rowW * 0.55f;
    return valueLeftOffset < w ? (valueLeftOffset > 0 ? valueLeftOffset : 0.f) : w;
}

// Options use one row per setting. The ends of a slider line up with the
// outside edges of both arrows, even when the number of digits changes.
struct OptionColumns {
    SDL_FRect row;
    float scale;

    constexpr float label() const { return row.x + 10 * scale; }
    constexpr float left() const { return row.x + row.w * 0.48f; }
    constexpr float right() const { return row.x + row.w - 10 * scale; }
    constexpr float center() const { return (left() + right()) / 2; }
    constexpr float width() const { return right() - left(); }
    constexpr float switchWidth() const { return 44 * scale; }
    constexpr float switchLeft() const { return center() - switchWidth() / 2; }
};

class Ui {
public:
    explicit Ui(SDL_Renderer* r);
    ~Ui();
    SDL_Renderer* renderer() const { return r_; }

    // Font for all text; null = SDL's 8x8 debug font.
    void setFont(render::TextRenderer* t) { font_ = t; }
    bool hasFont() const { return font_ != nullptr || modernOn(); }

    // Modern pages: text in the embedded TrueType font (Play) while a ModernScope is alive.
    // Strings are UTF-8 (our tr() labels) or game strings in the active code page (both draw).
    struct ModernScope {
        Ui& ui;
        bool prev;
        explicit ModernScope(Ui& u, bool on = true) : ui(u), prev(u.modern_) { u.modern_ = on; }
        ~ModernScope() { ui.modern_ = prev; }
        ModernScope(const ModernScope&) = delete;
        ModernScope& operator=(const ModernScope&) = delete;
    };
    bool modern() const { return modern_; }
    bool optionRows() const { return options_; }
    // Keep the flexible widget layout in lobbies, editors and live gameplay.
    struct OptionsScope {
        Ui& ui;
        bool prev;
        explicit OptionsScope(Ui& u) : ui(u), prev(u.options_) { u.options_ = true; }
        ~OptionsScope() { ui.options_ = prev; }
        OptionsScope(const OptionsScope&) = delete;
        OptionsScope& operator=(const OptionsScope&) = delete;
    };
    // Bold text (TrueType only) while alive: titles, primary buttons.
    struct BoldScope {
        Ui& ui;
        bool prev;
        explicit BoldScope(Ui& u, bool on = true) : ui(u), prev(u.bold_) { u.bold_ = on; }
        ~BoldScope() { ui.bold_ = prev; }
        BoldScope(const BoldScope&) = delete;
        BoldScope& operator=(const BoldScope&) = delete;
    };

    // Input: feed every SDL event, then per frame beginFrame() .. widgets .. endFrame().
    void handleEvent(const SDL_Event& e);
    void beginFrame();
    void endFrame();
    void resetFocus(int id = 0) { focus_ = id; skipClamp_ = 2; }
    int focus() const { return focus_; }
    int takePage() { const int d = page_; page_ = 0; return d; }  // Page Up/Down, gamepad shoulders
    bool padShoulderHints() const { return padDesc_ && padHoldButton_; }
    SDL_GamepadType padType() const { return padType_; }
    // Widget ids handed out so far this frame (the next widget gets this id), and the choice / toggle
    // under the mouse this frame (-1 none) with the step a click there would make (-1 the left arrow,
    // +1 the value or right arrow): the Graphics page previews the row being pointed at.
    int widgetCount() const { return count_; }
    int hoverId() const { return hoverId_; }
    int hoverDir() const { return hoverDir_; }
    // Keys the page handles itself (consumed when read).
    bool takeBack() { bool b = back_; back_ = false; return b; }
    bool takeActivate() { bool b = activate_; activate_ = false; return b; }
    // Any left click released this frame (not the end of a touch scroll).
    bool clicked() const { return mouseReleased_ && !touchScrolled_; }
    // Widget activations since the last call: the original UI plays "BUTTON" for each
    // (FUN_00437600 -> FUN_004762f0).
    int takeClickSounds() { int n = clicks_; clicks_ = 0; return n; }
    bool anyKeyOrClick() const { return mouseReleased_ || anyKey_; }
    // Raw mouse state for pages that draw their own controls (the original .uil pages).
    bool mouseDown() const { return mouseDown_; }
    bool mousePressed() const { return mousePressed_; }  // left button went down this frame
    void addClickSound() { ++clicks_; }
    // Shared field for menus and the editor. The menu owns the network
    // encoding limits. The editor uses a movable UTF-8 caret and selection.
    bool overField(const SDL_FRect& r) const { return hovered(r); }
    void startText(SDL_Window* window);
    void textField(const SDL_FRect& r, const std::string& label, const std::string& value, bool editing, bool placeholder,
                   LineEdit* edit = nullptr, float scale = 0);
    enum class TextResult { None, Handled, Submit, Cancel };
    TextResult editLine(LineEdit& edit, const SDL_Event& event);
    // Typed text since the last call (SDL text input events) and Backspace presses; only
    // delivered while SDL text input is started (SDL_StartTextInput) by the page.
    std::string takeTextInput(bool utf8 = false);
    int takeBackspaces() { int n = backspaces_; backspaces_ = 0; return n; }
    // The physical key pressed this frame (not repeats) with its modifiers, consumed (the key rebinding page).
    bool takeKeyPress(SDL_Scancode& sc, SDL_Keymod& mod) {
        if (keySc_ == SDL_SCANCODE_UNKNOWN) return false;
        sc = keySc_;
        mod = keyMod_;
        keySc_ = SDL_SCANCODE_UNKNOWN;
        return true;
    }
    // Mouse wheel steps this frame (consumed) and Up/Down presses (not consumed), for the
    // original pages' list boxes.
    float takeWheel() { float w = wheel_; wheel_ = 0; return w; }
    // Hides this frame's input from the widgets drawn until restoreInput() (a modal box drawn above
    // them gets it back).
    void holdInput() {
        held_ = {mx_, my_, wheel_, touchPx_, mouseMoved_, mousePressed_, mouseReleased_, mouseDown_, activate_, back_, anyKey_,
                 vert_, horiz_, tab_, page_};
        mx_ = my_ = -1e6f;
        wheel_ = touchPx_ = 0;
        mouseMoved_ = mousePressed_ = mouseReleased_ = mouseDown_ = activate_ = back_ = anyKey_ = false;
        vert_ = horiz_ = tab_ = page_ = 0;
    }
    void restoreInput() {
        mx_ = held_.mx; my_ = held_.my; wheel_ = held_.wheel; touchPx_ = held_.touchPx;
        mouseMoved_ = held_.moved; mousePressed_ = held_.pressed; mouseReleased_ = held_.released; mouseDown_ = held_.down;
        activate_ = held_.activate; back_ = held_.back; anyKey_ = held_.anyKey;
        vert_ = held_.vert; horiz_ = held_.horiz; tab_ = held_.tab; page_ = held_.page;
    }
    int vertical() const { return vert_; }
    // Touch scrolling for widgets that scroll by themselves (cheat grids, the original pages'
    // list boxes): the finger's vertical travel this frame in window points (positive = finger
    // moved down = content follows it down, so `scroll -= touchScroll(r)`), when the drag (or its
    // momentum) started inside `r`; consumed by the first caller (inner widgets come first).
    float touchScroll(const SDL_FRect& r);
    bool touchActive() const { return touchDown_; }  // a touch is pressing right now
    float mouseX() const { return mx_; }
    float mouseY() const { return my_; }

    // Text (scale multiplies the font's native size).
    float textWidth(const std::string& s, float scale = 1) const;
    float textHeight(float scale = 1) const;
    std::vector<std::string> textLines(const std::string& s, float width, float scale = 1) const;
    float text(const std::string& s, float x, float y, Colour c = theme::kText, float scale = 1, Align a = Align::Left,
               bool shadow = true);
    // Word-wrapped text inside r (clipped); returns the total text height (for scrolling).
    float wrapped(const std::string& s, const SDL_FRect& r, Colour c, float scale, float scrollY = 0, bool draw = true);
    // The largest of `scales` (descending) at which `s` fits into r, else the last one.
    float fitScale(const std::string& s, const SDL_FRect& r, std::initializer_list<float> scales);
    // Text shortened with "..." to fit `maxW`.
    std::string ellipsize(const std::string& s, float maxW, float scale) const;

    // Inline help for Setup. A focused row on a gamepad or a hovered row on
    // desktop uses the same descriptions and clips without covering any controls.
    struct InlineHelp {
        std::string text, clip;
        bool underPointer = false;
    };
    void beginInlineHelp() { inlineHelp_ = true; activeHelp_ = {}; }
    InlineHelp endInlineHelp() { inlineHelp_ = false; return activeHelp_; }

    // Hover description (generic): call after the row's widget with its rect and a (translated) sentence; while the
    // mouse is over the label half of `r` (or the row's (i) mark), endFrame() draws the sentence in a small panel under the pointer, above
    // everything else. Used by the per-game rule rows so far (Starport retries, Build on the top row); any row can
    // get one the same way.
    // `clip`: the key of a short looping clip shown above the text (platform/option_clips.hpp; none = text only).
    // Every choice / toggle / slider whose label has an entry in the option help table (render/ui_text.hpp
    // optionHelp, ui_text_option_help.inc) describes itself the same way; an explicit call after the widget wins.
    void describe(const SDL_FRect& r, const std::string& description, const char* clip = nullptr);
    // A small dim note after the label of a row drawn with `label` (e.g. "(pack not installed)"); nothing when it
    // does not fit before the row's value. Call after the widget.
    void rowNote(const SDL_FRect& r, const std::string& label, const std::string& note);
    // The next toggle() shows `note` (small, dim) in place of its "On"/"Off" word - the switch still shows the state.
    void setNextToggleNote(const std::string& note) { nextToggleNote_ = note; }
    void setNextLabelTag(const std::string& tag) { nextLabelTag_ = tag; }
    // One more sentence for the hover description of row `r` (when that row is the one described this frame).
    void extendDescription(const SDL_FRect& r, const std::string& extra);
    // Gamepad / TV remote (owner 2026-12-06: the hover panel covered the page on a TV): while a gamepad is the active
    // device the descriptions follow the FOCUSED row instead of the (hidden) pointer and show only while `held` (the
    // gamepad's top face button: Y / Triangle); otherwise a small hint at the bottom ("Hold [Y]: description") says
    // one is there. Set by Gamepad::updateMenu every frame before the page is drawn; off = the mouse behaviour.
    // A controller without that button (the Siri Remote: `holdButton` false) gets the focused row's description as a
    // short text line at the bottom instead (no panel, no clip).
    void setPadDescriptions(bool on, bool held, SDL_GamepadType type, bool holdButton = true) {
        padDesc_ = on, padHeld_ = held, padType_ = type, padHoldButton_ = holdButton;
    }

    // Shapes.
    void fill(const SDL_FRect& r, Colour c);
    void outline(const SDL_FRect& r, Colour c, float t = 1);
    void gradient(const SDL_FRect& r, Colour top, Colour bottom);
    void panel(const SDL_FRect& r, Colour bg = theme::kPanel);
    void image(SDL_Texture* t, const SDL_FRect& dst, float alpha = 1);

    // Focusable widgets; each returns true when activated / changed.
    bool button(const SDL_FRect& r, const std::string& label, ButtonStyle style = ButtonStyle::Normal, bool enabled = true,
                float textScale = 1);
    // Invisible focusable region with a highlight frame (e.g. house emblems); `hot` = hovered/focused.
    bool hotspot(const SDL_FRect& r, bool* hot = nullptr, bool drawRing = true);
    bool toggle(const SDL_FRect& r, const std::string& label, bool& value);
    bool slider(const SDL_FRect& r, const std::string& label, float& value);
    // Integer slider lo..hi (Left/Right step by 1); `valueText` is shown on the right.
    bool slider(const SDL_FRect& r, const std::string& label, int& value, int lo, int hi, const std::string& valueText);
    bool choice(const SDL_FRect& r, const std::string& label, int& index, const std::vector<std::string>& options);
    // Set the scroll offset to this once to reveal a restored selection.
    static constexpr float kShowSelected = -1.f;
    // Scrollable list; Up/Down change the selection while it has the focus. Returns the row
    // activated by double-click or Enter, else -1.
    int list(const SDL_FRect& r, const std::vector<ListRow>& rows, int& selected, float& scroll, float textScale = 1);

    // Scrollable region: widgets drawn between beginScroll() and endScroll() are clipped to
    // `view` and only react to the mouse inside it. The page lays its content out from the
    // returned y (view.y - scroll); `contentH` is the full content height. The mouse wheel
    // over the view scrolls, a scroll bar is drawn in the `barW` pixels right of the view (it
    // can be dragged), and a widget that gets the keyboard focus is scrolled into view.
    float beginScroll(const SDL_FRect& view, float& scroll, float contentH, float barW = 6);
    void endScroll(float measuredHeight = -1.f);  // optional actual content height after conditional rows

    float textScale = 1;  // scale for buttons and widget labels (set by the page from the window size)
    float bodyScale = 1;  // scale for list rows and running text
    float minRowH = 0;    // list rows at least this tall (output pixels; phones: a touch target)

    // Integer text scales for a window of w x h pixels (the font is a 14 px bitmap font).
    static float labelScaleFor(int w, int h);
    static float bodyScaleFor(int w, int h);

    SDL_FRect infoRect(const SDL_FRect& r, const std::string& label) const;  // the (i) mark after the label
private:
    int nextId() { return count_++; }
    bool modernOn() const;
    render::TtfFont* ttf() const;
    float ttfPx(float scale) const;
    bool hovered(const SDL_FRect& r) const;
    void noteFocus(int id, const SDL_FRect& r);  // scroll areas: remember the focused widget's rect
    bool pressAndRelease(int id, bool hover);
    void focusRing(const SDL_FRect& r);
    bool sliderImpl(const SDL_FRect& r, const std::string& label, float& value, float keyStep, const std::string& valueText);
    void widgetLabel(const SDL_FRect& r, const std::string& label, float end);
    float optionTextScale(const std::string& text, float width) const;

    SDL_Renderer* r_;
    render::TextRenderer* font_ = nullptr;
    std::unique_ptr<render::TtfFont> ttfRegular_, ttfBold_;
    bool modern_ = false, bold_ = false, options_ = false;
    std::string nextLabelTag_;  // pause menu: reserve space for "next game"
    // Persistent state.
    int focus_ = 0, lastCount_ = 0, pressId_ = -1, dragId_ = -1;
    int skipClamp_ = 0;  // frames to keep a freshly set focus unclamped (the page changed)
    Uint64 lastClickTicks_ = 0;
    int lastClickRow_ = -1;
    // Per-frame input.
    float mx_ = 0, my_ = 0, wheel_ = 0;
    bool mouseMoved_ = false, mousePressed_ = false, mouseReleased_ = false, mouseDown_ = false;
    int vert_ = 0, horiz_ = 0, tab_ = 0, page_ = 0;
    bool activate_ = false, back_ = false, anyKey_ = false;
    int clicks_ = 0;
    int hoverId_ = -1, hoverDir_ = 1;
    std::string tip_;  // describe(): this frame's hovered row description
    bool inlineHelp_ = false;
    InlineHelp activeHelp_;
    std::string tipClip_;  // its clip key ("" = none)
    void autoDescribe(const SDL_FRect& r, const std::string& label, float valueLeft = 1e9f);  // the help table's description for a widget label
    bool overDescribed(const SDL_FRect& r, const std::string& label, float valueLeft = 1e9f) const;  // pointer over the label half or the mark
    void infoMark(const SDL_FRect& r, const SDL_FRect& mark);
    void setTip(const SDL_FRect& r, const std::string& description, const char* clip);
    // Gamepad descriptions (setPadDescriptions): whether widget `id` (just drawn) gets its description now.
    bool padDescribes(int id, const SDL_FRect& r);
    bool padDesc_ = false, padHeld_ = false, padTipAvailable_ = false, padHoldButton_ = true, tipFooter_ = false;
    SDL_GamepadType padType_ = SDL_GAMEPAD_TYPE_UNKNOWN;
    float tipRowX_ = -1;  // gamepad: the described row's left edge (the panel goes there, not to the pointer)
    float tipScale_ = 1;
    bool tipModern_ = false;
    float tipRowTop_ = 0, tipRowBottom_ = 0;  // the described row: the tip goes below it, or above when it does not fit
    float tipAreaTop_ = 0, tipAreaBottom_ = 0;  // the scroll area the row was in (0, 0 = the whole output)
    std::string nextToggleNote_;  // setNextToggleNote: for the next toggle() only
    int count_ = 0;
    // Scroll area (beginScroll .. endScroll).
    bool scrolling_ = false, scrollFocusSeen_ = false, keyFocusMoved_ = false, scrollDrag_ = false;
    SDL_FPoint scrollDragOrigin_{};  // only the bar that took the press follows the pointer
    SDL_FRect scrollView_{}, scrollFocus_{};
    float* scrollRef_ = nullptr;
    float scrollContentH_ = 0, scrollBarW_ = 6;
    SDL_Rect scrollOldClip_{};
    bool scrollHadClip_ = false;
    std::string typed_;
    int backspaces_ = 0;
    SDL_Scancode keySc_ = SDL_SCANCODE_UNKNOWN;
    SDL_Keymod keyMod_ = 0;
    // Touch (see the top): the press came from a finger; Pending until it moves a few points,
    // then Scroll (vertical) or Horizontal.
    enum class TouchMode { Pending, Scroll, Horizontal };
    bool touchDown_ = false, touchPress_ = false, touchScrolled_ = false, touchUsed_ = false;
    TouchMode touchMode_ = TouchMode::Pending;
    float tx0_ = 0, ty0_ = 0, tLastY_ = 0, touchAccum_ = 0, touchPx_ = 0, touchVel_ = 0, momentum_ = 0;
    struct HeldInput {
        float mx = 0, my = 0, wheel = 0, touchPx = 0;
        bool moved = false, pressed = false, released = false, down = false, activate = false, back = false, anyKey = false;
        int vert = 0, horiz = 0, tab = 0, page = 0;
    } held_;
    Uint64 tLastMove_ = 0, lastFrameNs_ = 0;
};

}  // namespace d2k::platform
