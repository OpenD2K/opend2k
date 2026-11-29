#pragma once
// The free colour picker of the multiplayer lobby (docs/multiplayer.md "Free colours"): a Photoshop-like saturation /
// brightness square + hue strip (mouse and touch drags, sliders for the keyboard), the 16 shades the colour would
// get, the 8 original colours as quick presets, and the lobby's verdict (taken / too close / too dark ...) with
// the nearest colour that is allowed. Immediate mode on top of Ui; the owner draws the title and passes a stage mapper.

#include "formats/colour_ramp.hpp"
#include "platform/ui.hpp"

#include <cstdint>
#include <functional>
#include <string>

namespace d2k::platform {

class ColourPicker {
public:
    ~ColourPicker();
    ColourPicker() = default;
    ColourPicker(const ColourPicker&) = delete;
    ColourPicker& operator=(const ColourPicker&) = delete;

    // `preset` 0..7: one of the original colours is current (the free colour is then its base); -1: a free colour.
    void open(std::uint32_t rgb, int preset);

    // The owner's verdict on what is picked now (a preset: its taken test; a free colour: the distinctness rule).
    struct Verdict {
        bool ok = true;
        std::string note;               // English, translated here ("" when ok)
        std::uint32_t suggestion = 0;   // the nearest colour that is allowed (0 = none)
    };
    using Check = std::function<Verdict(std::uint32_t rgb, int preset)>;
    using Stage = std::function<SDL_FRect(float x, float y, float w, float h)>;
    enum class Result { Open, Apply, Cancel };

    Result draw(Ui& ui, const Stage& st, float textScale, const Check& check);

    std::uint32_t rgb() const { return formats::hsvToRgb(h_, s_, v_); }
    int preset() const { return preset_; }  // -1: a free colour (rgb() is it), else the preset index
    // Headless checks (tests / screenshots).
    void setRgb(std::uint32_t rgb) { setFromRgb(rgb, -1); }

private:
    void setFromRgb(std::uint32_t rgb, int preset);
    void ensureTextures(SDL_Renderer* r);
    float h_ = 220, s_ = 0.7f, v_ = 0.8f;
    int preset_ = -1;
    int drag_ = 0;  // 1: the square, 2: the hue strip
    SDL_Texture* sv_ = nullptr;   // 64 x 64: saturation (x) / brightness (y) at hue svHue_
    SDL_Texture* hue_ = nullptr;  // 1 x 360
    float svHue_ = -1;
};

}  // namespace d2k::platform
