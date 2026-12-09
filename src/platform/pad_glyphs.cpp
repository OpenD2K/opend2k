#include "platform/pad_glyphs.hpp"

#include "platform/gamepad_bindings.hpp"
#include "platform/ui.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

namespace d2k::platform {
namespace {

enum class Family { Xbox, PlayStation, Nintendo };

Family familyOf(SDL_GamepadType t) {
    switch (t) {
    case SDL_GAMEPAD_TYPE_PS3:
    case SDL_GAMEPAD_TYPE_PS4:
    case SDL_GAMEPAD_TYPE_PS5: return Family::PlayStation;
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_PRO:
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_LEFT:
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_RIGHT:
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_PAIR: return Family::Nintendo;
    default: return Family::Xbox;
    }
}

SDL_FColor fcol(Colour c) { return {c.r / 255.0f, c.g / 255.0f, c.b / 255.0f, c.a / 255.0f}; }

void disc(SDL_Renderer* r, float cx, float cy, float rad, Colour c) {
    const int n = 20;
    std::vector<SDL_Vertex> v;
    std::vector<int> idx;
    v.push_back({{cx, cy}, fcol(c), {0, 0}});
    for (int i = 0; i <= n; ++i) {
        const float a = float(i) * 6.2831853f / float(n);
        v.push_back({{cx + std::cos(a) * rad, cy + std::sin(a) * rad}, fcol(c), {0, 0}});
    }
    for (int i = 1; i <= n; ++i) {
        idx.push_back(0);
        idx.push_back(i);
        idx.push_back(i + 1);
    }
    SDL_RenderGeometry(r, nullptr, v.data(), int(v.size()), idx.data(), int(idx.size()));
}

// A thick line as a quad.
void line(SDL_Renderer* r, float x0, float y0, float x1, float y1, float w, Colour c) {
    const float dx = x1 - x0, dy = y1 - y0, l = std::max(0.001f, std::sqrt(dx * dx + dy * dy));
    const float nx = -dy / l * w / 2, ny = dx / l * w / 2;
    const SDL_FColor f = fcol(c);
    const SDL_Vertex v[4] = {{{x0 + nx, y0 + ny}, f, {0, 0}}, {{x1 + nx, y1 + ny}, f, {0, 0}},
                             {{x1 - nx, y1 - ny}, f, {0, 0}}, {{x0 - nx, y0 - ny}, f, {0, 0}}};
    const int idx[6] = {0, 1, 2, 0, 2, 3};
    SDL_RenderGeometry(r, nullptr, v, 4, idx, 6);
}

void ring(SDL_Renderer* r, float cx, float cy, float rad, float w, Colour c) {
    const int n = 20;
    for (int i = 0; i < n; ++i) {
        const float a0 = float(i) * 6.2831853f / n, a1 = float(i + 1) * 6.2831853f / n;
        line(r, cx + std::cos(a0) * rad, cy + std::sin(a0) * rad, cx + std::cos(a1) * rad, cy + std::sin(a1) * rad, w, c);
    }
}

bool isFace(int b) { return b >= SDL_GAMEPAD_BUTTON_SOUTH && b <= SDL_GAMEPAD_BUTTON_NORTH; }

}  // namespace

std::string padGlyphName(int b, SDL_GamepadType type) {
    const Family f = familyOf(type);
    if (isFace(b)) {
        switch (SDL_GetGamepadButtonLabelForType(type, SDL_GamepadButton(b))) {
        case SDL_GAMEPAD_BUTTON_LABEL_A: return "A";
        case SDL_GAMEPAD_BUTTON_LABEL_B: return "B";
        case SDL_GAMEPAD_BUTTON_LABEL_X: return "X";
        case SDL_GAMEPAD_BUTTON_LABEL_Y: return "Y";
        case SDL_GAMEPAD_BUTTON_LABEL_CROSS: return "Cross";
        case SDL_GAMEPAD_BUTTON_LABEL_CIRCLE: return "Circle";
        case SDL_GAMEPAD_BUTTON_LABEL_SQUARE: return "Square";
        case SDL_GAMEPAD_BUTTON_LABEL_TRIANGLE: return "Triangle";
        default: return padButtonName(b);
        }
    }
    const bool ps = f == Family::PlayStation, nin = f == Family::Nintendo;
    switch (b) {
    case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER: return ps ? "L1" : nin ? "L" : "LB";
    case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER: return ps ? "R1" : nin ? "R" : "RB";
    case kPadLT: return ps ? "L2" : nin ? "ZL" : "LT";
    case kPadRT: return ps ? "R2" : nin ? "ZR" : "RT";
    case SDL_GAMEPAD_BUTTON_START: return ps ? (type == SDL_GAMEPAD_TYPE_PS3 ? "Start" : "Options") : nin ? "+" : "Menu";
    case SDL_GAMEPAD_BUTTON_BACK: return ps ? (type == SDL_GAMEPAD_TYPE_PS3 ? "Select" : "Share") : nin ? "-" : "View";
    case SDL_GAMEPAD_BUTTON_LEFT_STICK: return ps ? "L3" : "LS";
    case SDL_GAMEPAD_BUTTON_RIGHT_STICK: return ps ? "R3" : "RS";
    default: return padButtonName(b);
    }
}

float padGlyphWidth(Ui& ui, int b, SDL_GamepadType type, float size) {
    if (isFace(b) || (b >= SDL_GAMEPAD_BUTTON_DPAD_UP && b <= SDL_GAMEPAD_BUTTON_DPAD_RIGHT)) return size;
    const std::string n = padGlyphName(b, type);
    const float ts = size * 0.55f / std::max(1.0f, ui.textHeight(1));
    return std::max(size, ui.textWidth(n, ts) + size * 0.6f);
}

float drawPadGlyph(Ui& ui, int b, SDL_GamepadType type, float cx, float cy, float size) {
    SDL_Renderer* r = ui.renderer();
    const Family f = familyOf(type);
    const float rad = size / 2;
    const Colour cap{24, 22, 20, 235}, edge{210, 200, 180, 255}, ink{245, 240, 230, 255};
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    const float ts = size * 0.55f / std::max(1.0f, ui.textHeight(1));
    if (isFace(b)) {
        disc(r, cx, cy, rad, edge);
        disc(r, cx, cy, rad - std::max(1.0f, size * 0.08f), cap);
        const SDL_GamepadButtonLabel lab = SDL_GetGamepadButtonLabelForType(type, SDL_GamepadButton(b));
        const float s = size * 0.24f, w = std::max(1.5f, size * 0.1f);
        switch (lab) {
        case SDL_GAMEPAD_BUTTON_LABEL_CROSS: {
            const Colour c{120, 160, 240, 255};
            line(r, cx - s, cy - s, cx + s, cy + s, w, c);
            line(r, cx - s, cy + s, cx + s, cy - s, w, c);
            return size;
        }
        case SDL_GAMEPAD_BUTTON_LABEL_CIRCLE: ring(r, cx, cy, s, w, Colour{240, 100, 100, 255}); return size;
        case SDL_GAMEPAD_BUTTON_LABEL_SQUARE: {
            const Colour c{230, 130, 200, 255};
            line(r, cx - s, cy - s, cx + s, cy - s, w, c);
            line(r, cx + s, cy - s, cx + s, cy + s, w, c);
            line(r, cx + s, cy + s, cx - s, cy + s, w, c);
            line(r, cx - s, cy + s, cx - s, cy - s, w, c);
            return size;
        }
        case SDL_GAMEPAD_BUTTON_LABEL_TRIANGLE: {
            const Colour c{110, 210, 170, 255};
            const float t = s * 1.15f;
            line(r, cx, cy - t, cx + t, cy + t * 0.7f, w, c);
            line(r, cx + t, cy + t * 0.7f, cx - t, cy + t * 0.7f, w, c);
            line(r, cx - t, cy + t * 0.7f, cx, cy - t, w, c);
            return size;
        }
        default: break;
        }
        const std::string n = padGlyphName(b, type);
        Colour c = ink;
        if (f == Family::Xbox) {  // the familiar letter colours (Nintendo / generic: plain)
            if (n == "A") c = {120, 210, 90, 255};
            else if (n == "B") c = {235, 90, 80, 255};
            else if (n == "X") c = {90, 150, 240, 255};
            else if (n == "Y") c = {240, 200, 70, 255};
        }
        ui.text(n, cx, cy - ui.textHeight(ts) / 2, c, ts, Align::Centre, false);
        return size;
    }
    if (b >= SDL_GAMEPAD_BUTTON_DPAD_UP && b <= SDL_GAMEPAD_BUTTON_DPAD_RIGHT) {
        const float arm = size * 0.30f, thick = size * 0.30f;
        ui.fill({cx - thick / 2 - 1, cy - rad, thick + 2, size}, edge);
        ui.fill({cx - rad, cy - thick / 2 - 1, size, thick + 2}, edge);
        ui.fill({cx - thick / 2, cy - rad + 1, thick, size - 2}, cap);
        ui.fill({cx - rad + 1, cy - thick / 2, size - 2, thick}, cap);
        const Colour lit{240, 180, 84, 255};
        SDL_FRect a{};
        switch (b) {
        case SDL_GAMEPAD_BUTTON_DPAD_UP: a = {cx - thick / 2 + 1, cy - rad + 2, thick - 2, arm}; break;
        case SDL_GAMEPAD_BUTTON_DPAD_DOWN: a = {cx - thick / 2 + 1, cy + rad - 2 - arm, thick - 2, arm}; break;
        case SDL_GAMEPAD_BUTTON_DPAD_LEFT: a = {cx - rad + 2, cy - thick / 2 + 1, arm, thick - 2}; break;
        default: a = {cx + rad - 2 - arm, cy - thick / 2 + 1, arm, thick - 2}; break;
        }
        ui.fill(a, lit);
        return size;
    }
    // Labelled caps: shoulders and triggers as rounded plates, the rest as small pills.
    const std::string n = padGlyphName(b, type);
    const float w = padGlyphWidth(ui, b, type, size);
    const SDL_FRect box{std::round(cx - w / 2), std::round(cy - rad), std::round(w), std::round(size)};
    ui.fill(box, edge);
    ui.fill({box.x + 1, box.y + 1, box.w - 2, box.h - 2}, cap);
    if (b == kPadLT || b == kPadRT) ui.fill({box.x + 1, box.y + 1, box.w - 2, std::max(1.0f, size * 0.12f)}, edge);
    ui.text(n, cx, cy - ui.textHeight(ts) / 2, ink, ts, Align::Centre, false);
    return w;
}

}  // namespace d2k::platform
