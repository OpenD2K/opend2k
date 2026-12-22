#pragma once
// Progress is per visit. Only the version the player finished or skipped is stored.
#include "formats/release_info.hpp"
#include <array>
#include <cstddef>
#include <string>

namespace d2k::platform {
enum class SetupEntry { None, Install, Update, Options };
enum class SetupStep {
    News,
    Preset,
    Controls,
    General,
    Effects,
    Interface,
    ThreeD,
    Display,
    Rules,
    Mods,
    Sound,
    Language,
    Movies,
    Art,
    Models,
    Voices,
    Count
};

inline SetupEntry setupDue(bool persistent, bool welcomed, const std::string& seen, const std::string& current) {
    if (!persistent) return SetupEntry::None;
    if (!welcomed) return SetupEntry::Install;
    if (current == seen) return SetupEntry::None;
    return seen.empty() || formats::compareSemver(current, seen) > 0 ? SetupEntry::Update : SetupEntry::None;
}

struct SetupGuide {
    using Step = SetupStep;
    SetupEntry entry = SetupEntry::None;
    Step current = Step::Preset;
    std::array<bool, std::size_t(Step::Count)> visited{};
    bool brief = false;

    bool choosingModels() const { return entry != SetupEntry::None && current == Step::Models; }
    bool seen(Step s) const { return s != Step::Count && visited[std::size_t(s)]; }
    bool visible(Step s) const {
        if (s == Step::News) return entry == SetupEntry::Update;
        if (s == Step::Count) return false;
        return !brief || s == Step::Preset || s == Step::Controls || s == Step::Sound || s == Step::Language || s == Step::Movies;
    }
    bool go(Step s) {
        if (!visible(s)) return false;
        current = s;
        visited[std::size_t(s)] = true;
        return true;
    }
    void begin(SetupEntry why, bool original) {
        entry = why;
        brief = original;
        visited.fill(false);
        go(why == SetupEntry::Update ? Step::News : Step::Preset);
    }
    void setOriginal(bool original) {
        brief = original;
        if (!visible(current)) go(Step::Preset);
    }
    void showAll() { brief = false; }
    Step adjacent(int direction) const {
        const int delta = direction > 0 ? 1 : -1;
        for (int i = int(current) + delta; i >= 0 && i < int(Step::Count); i += delta)
            if (visible(Step(i))) return Step(i);
        return Step::Count;
    }
    bool move(int direction) { return go(adjacent(direction)); }
};
}  // namespace d2k::platform
