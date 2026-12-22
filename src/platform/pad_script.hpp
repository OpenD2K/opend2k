#pragma once
// A virtual gamepad driven by a file (--gamepad-script FILE; one-frame runs, tests; docs/gamepad.md "For testers"). Lines
// "<frame> <button|axis> <value>", e.g. "3 A 1", "9 A 0", "5 leftx 0.8"; buttons by the settings.ini names (A B X Y LB RB LT
// RT Start Back L3 R3 Up Down Left Right), axes leftx lefty rightx righty (-1..1), triggers lt rt (0..1). "<frame> unplug 1"
// and "<frame> plug 1" take the device away and bring it back with a new SDL id, as a real one.
// Several scripts are several gamepads, the first script the one connected first.

#include <SDL3/SDL.h>

#include <string>
#include <vector>

namespace d2k::platform {

class PadScript {
public:
    PadScript() = default;
    ~PadScript();
    PadScript(const PadScript&) = delete;
    PadScript& operator=(const PadScript&) = delete;

    bool load(const std::string& path);  // reads the file and connects the device
    void frame();                        // this frame's lines: once per frame, before the events

private:
    void plug();
    void unplug();

    struct Line {
        int frame;
        std::string what;
        float value;
    };
    std::vector<Line> lines_;
    SDL_JoystickID joy_ = 0;
    SDL_Joystick* js_ = nullptr;
    int frame_ = 0;
};

}  // namespace d2k::platform
