#include "platform/pad_script.hpp"

#include "platform/gamepad_bindings.hpp"

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <sstream>

namespace d2k::platform {

PadScript::~PadScript() { unplug(); }

void PadScript::plug() {
    if (joy_) return;
    SDL_VirtualJoystickDesc d;
    SDL_INIT_INTERFACE(&d);
    d.type = SDL_JOYSTICK_TYPE_GAMEPAD;
    d.naxes = SDL_GAMEPAD_AXIS_COUNT;
    d.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
    d.button_mask = (1u << SDL_GAMEPAD_BUTTON_COUNT) - 1;
    d.axis_mask = (1u << SDL_GAMEPAD_AXIS_COUNT) - 1;
    d.name = "OpenD2K script gamepad";
    joy_ = SDL_AttachVirtualJoystick(&d);
    if (!joy_) {
        SDL_Log("Gamepad script: no virtual joystick: %s", SDL_GetError());
        lines_.clear();
        return;
    }
    js_ = SDL_OpenJoystick(joy_);
}

void PadScript::unplug() {
    if (js_) SDL_CloseJoystick(js_);
    if (joy_) SDL_DetachVirtualJoystick(joy_);
    js_ = nullptr;
    joy_ = 0;
}

bool PadScript::load(const std::string& path) {
    std::ifstream in(path);
    if (!in) {
        SDL_Log("Gamepad script: cannot read %s", path.c_str());
        return false;
    }
    std::string line;
    while (std::getline(in, line)) {
        if (line.empty() || line[0] == '#') continue;
        std::istringstream ls(line);
        Line l{};
        if (ls >> l.frame >> l.what >> l.value) lines_.push_back(l);
    }
    SDL_Log("Gamepad script: %zu lines from %s", lines_.size(), path.c_str());
    if (!lines_.empty()) plug();
    return true;
}

void PadScript::frame() {
    if (lines_.empty()) return;
    static const bool log = std::getenv("D2K_PAD_LOG") != nullptr;
    for (const Line& l : lines_) {
        if (l.frame != frame_) continue;
        if (log) SDL_Log("Gamepad script frame %d: %s %.2f", frame_, l.what.c_str(), l.value);
        const std::string& w = l.what;
        if (w == "plug" || w == "unplug") {
            if (w == "unplug") unplug();
            else plug();
            if (lines_.empty()) return;  // (no device)
            continue;
        }
        if (!js_) continue;
        auto axis = [&](SDL_GamepadAxis a, float v) {
            SDL_SetJoystickVirtualAxis(js_, a, Sint16(std::clamp(v, -1.0f, 1.0f) * 32767.0f));
        };
        if (w == "leftx") axis(SDL_GAMEPAD_AXIS_LEFTX, l.value);
        else if (w == "lefty") axis(SDL_GAMEPAD_AXIS_LEFTY, l.value);
        else if (w == "rightx") axis(SDL_GAMEPAD_AXIS_RIGHTX, l.value);
        else if (w == "righty") axis(SDL_GAMEPAD_AXIS_RIGHTY, l.value);
        else if (w == "lt" || w == "LT") axis(SDL_GAMEPAD_AXIS_LEFT_TRIGGER, l.value);
        else if (w == "rt" || w == "RT") axis(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, l.value);
        else if (const int b = padButtonFromName(w); b >= 0 && b < SDL_GAMEPAD_BUTTON_COUNT) {
            if (!SDL_SetJoystickVirtualButton(js_, b, l.value > 0.5f)) SDL_Log("Gamepad script: %s", SDL_GetError());
        }
        else SDL_Log("Gamepad script: unknown input '%s'", w.c_str());
    }
    ++frame_;
}

}  // namespace d2k::platform
