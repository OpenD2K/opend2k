#pragma once
// Short looping clips in the hover description of an option row (Ui::describe(rect, text, clip)).
//
// A clip is a JPEG sprite sheet assets/option-clips/<key>.jpg (frames left-to-right, top-to-bottom) with a tiny
// sidecar assets/option-clips/<key>.txt: "frames=60 cols=8 w=360 h=225 fps=10". The files ship like the Graphics
// previews (assets/previews: next to the program, in the macOS / iOS bundle, in the Android APK). A missing or
// unreadable clip is simply "no clip" (the popover shows the text only). Textures are loaded on the first hover and
// cached (the last few hovered only: a sheet is large); release() frees them (Options closes). Not thread safe: UI
// thread only.

#include <SDL3/SDL.h>

#include <string>

namespace d2k::platform {

struct OptionClipFrame {
    SDL_Texture* texture = nullptr;  // null: this clip does not exist
    SDL_FRect src{};                 // the frame to draw now
    float aspect = 1;                // frame width / height
    float width = 0;                 // the frame's width in the sheet (pixels)
};

class OptionClips {
public:
    // The frame of clip `key` to show at `nowNs` (SDL_GetTicksNS), loading the sheet on first use.
    static OptionClipFrame frame(SDL_Renderer* renderer, const std::string& key, Uint64 nowNs);
    // Frees every cached texture (leaving Options). The next hover loads again.
    static void release();
    // Tests / screenshots: a folder to look in first (instead of the shipped one); empty = default search.
    static void setDirectory(const std::string& dir);
    // Parses the sidecar text; false when it is not usable. (Public for tests.)
    struct Meta {
        int frames = 0, cols = 0, w = 0, h = 0, fps = 10;
    };
    static bool parseMeta(const std::string& text, Meta& out);
};

}  // namespace d2k::platform
