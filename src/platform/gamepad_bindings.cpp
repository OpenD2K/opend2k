#include "platform/gamepad_bindings.hpp"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cctype>
#include <ostream>

namespace d2k::platform {
namespace {
using P = PadAction;
constexpr PadActionInfo kPadInfo[] = {
    {P::Confirm, "confirm", "Select / order / build (A)"},
    {P::Cancel, "cancel", "Deselect / cancel"},
    {P::CursorMode, "cursorMode", "Cursor mode: repair / sell"},
    {P::Panel, "panel", "Build panel"},
    {P::Ring, "ring", "Command ring (hold)"},
    {P::BuildRing, "buildRing", "Build ring (hold)"},
    {P::Precision, "precision", "Precision cursor (hold)"},
    {P::ZoomOut, "zoomOut", "Zoom out"},
    {P::ZoomIn, "zoomIn", "Zoom in"},
    {P::PanelToggle, "panelToggle", "Sidebar solid / translucent"},
    {P::RepeatBuild, "repeatBuild", "Repeat the last build"},
    {P::FastScroll, "fastScroll", "Fast scroll (hold)"},
};

constexpr const char* kNames[] = {"A",     "B",       "X",      "Y",       "Back",    "Guide",   "Start",
                                  "L3",    "R3",      "LB",     "RB",      "Up",      "Down",    "Left",
                                  "Right", "Misc",    "RPaddle1", "LPaddle1", "RPaddle2", "LPaddle2", "Touchpad",
                                  "Misc2", "Misc3",   "Misc4",  "Misc5",   "Misc6"};
constexpr int kNamedButtons = int(sizeof kNames / sizeof kNames[0]);

PadChord ch(int b, int mod = kPadNone) { return {b, mod}; }

bool ieq(std::string_view a, std::string_view b) {
    if (a.size() != b.size()) return false;
    for (std::size_t i = 0; i < a.size(); ++i)
        if (std::tolower(static_cast<unsigned char>(a[i])) != std::tolower(static_cast<unsigned char>(b[i]))) return false;
    return true;
}
}  // namespace

std::span<const PadActionInfo> padActions() { return kPadInfo; }

const PadActionInfo& padActionInfo(PadAction a) {
    for (const auto& i : kPadInfo)
        if (i.action == a) return i;
    return kPadInfo[0];
}

PadMap padPreset(PadPreset p) {
    PadMap m;
    m[P::Confirm] = ch(SDL_GAMEPAD_BUTTON_SOUTH);
    m[P::Cancel] = ch(SDL_GAMEPAD_BUTTON_EAST);
    m[P::CursorMode] = ch(SDL_GAMEPAD_BUTTON_WEST);
    m[P::Panel] = ch(SDL_GAMEPAD_BUTTON_NORTH);
    m[P::RepeatBuild] = ch(SDL_GAMEPAD_BUTTON_RIGHT_STICK);
    m[P::FastScroll] = ch(SDL_GAMEPAD_BUTTON_LEFT_STICK);
    m[KeyAction::PauseMenu] = ch(SDL_GAMEPAD_BUTTON_START);
    if (p == PadPreset::Ps1) {
        // PS1 (docs/ps1-assets.md "Map-mode actions"): R2 scatter, R1 + R2 guard (here: L2 alone - no chords of two
        // shoulders), L1 + face = select team 1-4 (X, Square, Triangle, Circle), L2 + face = create team, Select = the
        // ring (the PS1's R1 + L1 / L2 force fire / move live there). The D-pad moves the cursor (digital pad).
        m[KeyAction::Scatter] = ch(kPadRT);
        m[P::Precision] = ch(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER);  // R1: the slow cursor, as on the PlayStation
        // L3: the build ring (owner 2026-12-06); the PS1 had no fast scroll, so L3 is free of it here.
        m[P::BuildRing] = ch(SDL_GAMEPAD_BUTTON_LEFT_STICK);
        m[P::FastScroll] = {};
        m[P::Ring] = ch(SDL_GAMEPAD_BUTTON_BACK);
        const int face[4] = {SDL_GAMEPAD_BUTTON_SOUTH, SDL_GAMEPAD_BUTTON_WEST, SDL_GAMEPAD_BUTTON_NORTH, SDL_GAMEPAD_BUTTON_EAST};
        for (int g = 0; g < 4; ++g) m.key[std::size_t(int(KeyAction::Group1) + g)] = ch(face[g], SDL_GAMEPAD_BUTTON_LEFT_SHOULDER);
        m[KeyAction::Guard] = ch(kPadLT);
        return m;
    }
    m[P::Ring] = ch(SDL_GAMEPAD_BUTTON_LEFT_SHOULDER);
    m[P::BuildRing] = ch(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER);
    m[P::ZoomOut] = ch(kPadLT);
    m[P::ZoomIn] = ch(kPadRT);
    m[P::PanelToggle] = ch(SDL_GAMEPAD_BUTTON_BACK);
    m[KeyAction::Group1] = ch(SDL_GAMEPAD_BUTTON_DPAD_UP);
    m[KeyAction::Group2] = ch(SDL_GAMEPAD_BUTTON_DPAD_RIGHT);
    m[KeyAction::Group3] = ch(SDL_GAMEPAD_BUTTON_DPAD_DOWN);
    m[KeyAction::Group4] = ch(SDL_GAMEPAD_BUTTON_DPAD_LEFT);
    return m;
}

PadPreset activePadPreset(const PadMap& m) {
    if (m == padPreset(PadPreset::Default)) return PadPreset::Default;
    if (m == padPreset(PadPreset::Ps1)) return PadPreset::Ps1;
    return PadPreset::Custom;
}

const char* padPresetName(PadPreset p) {
    switch (p) {
    case PadPreset::Default: return "Default";
    case PadPreset::Ps1: return "PS1-style";
    default: return "Custom";
    }
}

PadResolved resolvePad(const PadMap& m, int button, std::span<const bool> held) {
    auto isHeld = [&](int b) { return b >= 0 && b < int(held.size()) && held[std::size_t(b)]; };
    PadResolved plain, chord;
    for (int i = 0; i < kKeyActionCount; ++i) {
        const PadChord& c = m.key[std::size_t(i)];
        if (c.button != button) continue;
        if (c.mod == kPadNone && !plain.any()) plain = {KeyAction(i), PadAction::None, c};
        else if (c.mod != kPadNone && isHeld(c.mod) && !chord.any()) chord = {KeyAction(i), PadAction::None, c};
    }
    for (int i = 0; i < kPadActionCount; ++i) {
        const PadChord& c = m.pad[std::size_t(i)];
        if (c.button != button) continue;
        if (c.mod == kPadNone && !plain.any()) plain = {KeyAction::None, PadAction(i), c};
        else if (c.mod != kPadNone && isHeld(c.mod) && !chord.any()) chord = {KeyAction::None, PadAction(i), c};
    }
    return chord.any() ? chord : plain;
}

bool padIsModifier(const PadMap& m, int button) {
    for (const auto& c : m.key)
        if (c.mod == button && c.valid()) return true;
    for (const auto& c : m.pad)
        if (c.mod == button && c.valid()) return true;
    return false;
}

PadChord padChordOf(const PadMap& m, PadAction a) { return m[a]; }
PadChord padChordOf(const PadMap& m, KeyAction a) { return m[a]; }

std::string padButtonName(int b) {
    if (b == kPadLT) return "LT";
    if (b == kPadRT) return "RT";
    if (b >= 0 && b < kNamedButtons) return kNames[b];
    return b < 0 ? std::string() : "#" + std::to_string(b);
}

int padButtonFromName(std::string_view n) {
    if (ieq(n, "LT")) return kPadLT;
    if (ieq(n, "RT")) return kPadRT;
    for (int i = 0; i < kNamedButtons; ++i)
        if (ieq(n, kNames[i])) return i;
    if (n.size() > 1 && n[0] == '#') {
        int v = 0;
        for (char c : n.substr(1)) {
            if (c < '0' || c > '9') return kPadNone;
            v = v * 10 + (c - '0');
        }
        return v < SDL_GAMEPAD_BUTTON_COUNT ? v : kPadNone;
    }
    return kPadNone;
}

std::string padChordName(PadChord c) {
    if (!c.valid()) return {};
    return c.mod == kPadNone ? padButtonName(c.button) : padButtonName(c.mod) + "+" + padButtonName(c.button);
}

PadChord padChordFromName(std::string_view n) {
    const auto plus = n.find('+');
    if (plus == std::string_view::npos) return {padButtonFromName(n), kPadNone};
    PadChord c{padButtonFromName(n.substr(plus + 1)), padButtonFromName(n.substr(0, plus))};
    if (c.button == kPadNone || c.mod == kPadNone) return {};
    return c;
}

bool parsePadSetting(PadMap& m, std::string_view key, std::string_view value) {
    if (key == "pad.preset") {
        m = padPreset(value == "ps1" ? PadPreset::Ps1 : PadPreset::Default);
        return true;
    }
    if (key.substr(0, 4) != "pad.") return false;
    const std::string_view id = key.substr(4);
    const PadChord c = padChordFromName(value);  // (empty = no button)
    for (const auto& i : kPadInfo)
        if (id == i.id) {
            m[i.action] = c;
            return true;
        }
    for (const auto& i : keyActions())
        if (id == i.id) {
            m[i.action] = c;
            return true;
        }
    return true;  // an unknown id (a newer version's): skipped
}

void writePadSettings(const PadMap& m, std::ostream& out) {
    // The base preset: PS1-style when that is closer (fewer lines), else Default.
    auto diffs = [&](const PadMap& base) {
        int n = 0;
        for (std::size_t i = 0; i < m.key.size(); ++i) n += !(m.key[i] == base.key[i]);
        for (std::size_t i = 0; i < m.pad.size(); ++i) n += !(m.pad[i] == base.pad[i]);
        return n;
    };
    const PadMap def = padPreset(PadPreset::Default), ps1 = padPreset(PadPreset::Ps1);
    const bool usePs1 = diffs(ps1) < diffs(def);
    const PadMap& base = usePs1 ? ps1 : def;
    out << "pad.preset=" << (usePs1 ? "ps1" : "default") << "\n";
    for (const auto& i : kPadInfo)
        if (!(m[i.action] == base[i.action])) out << "pad." << i.id << "=" << padChordName(m[i.action]) << "\n";
    for (const auto& i : keyActions())
        if (!(m[i.action] == base[i.action])) out << "pad." << i.id << "=" << padChordName(m[i.action]) << "\n";
}

PadCapture& padCapture() {
    static PadCapture c;
    return c;
}

std::vector<PadConflict> findPadConflicts(const PadMap& m) {
    struct Row {
        std::string label;
        PadChord c;
    };
    std::vector<Row> rows;
    for (const auto& i : kPadInfo)
        if (m[i.action].valid()) rows.push_back({i.label, m[i.action]});
    for (const auto& i : keyActions())
        if (m[i.action].valid()) rows.push_back({i.label, m[i.action]});
    std::vector<PadConflict> out;
    for (std::size_t a = 0; a < rows.size(); ++a)
        for (std::size_t b = a + 1; b < rows.size(); ++b)
            if (rows[a].c == rows[b].c) out.push_back({rows[a].label, rows[b].label, rows[a].c});
    return out;
}

}  // namespace d2k::platform
