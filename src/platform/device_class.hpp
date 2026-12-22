#pragma once
// How strong a phone, tablet or TV is, from what it says about itself (docs/performance.md "Weak phones and TVs").
// Pure logic (no SDL): game_test checks it. Computers are always Standard: their players choose for themselves.
//
//   Low ("lite")      under 3.5 GB of memory, and the A10 / A12 iPads: Settings::applyLiteProfile
//   Basic ("basic")   enough memory but a small graphics chip (Adreno 619, Mali-G57 MC2, ...): Settings::moveToBasicProfile
//   Standard          everything else, and every chip this list does not know

#include <cctype>
#include <cstdlib>
#include <string>

namespace d2k::platform {

enum class DeviceTier { Low, Basic, Standard };

struct DeviceFacts {
    bool devicePlatform = false;  // a phone, tablet or TV
    std::string model;            // deviceModel(): "iPad7,11", "motorola moto g84 5G"
    std::string gpu;              // SDL_PROP_GPU_DEVICE_NAME_STRING: "Adreno (TM) 619"; empty = not known yet
    int ramMb = 0;                // 0 = unknown
};

// A graphics chip that cannot fill a full phone screen several times per picture at 30 pictures a second. About the class of
// an Adreno 619: measured there (Tempgame, Discord), the rest by the makers' own series and core counts.
inline bool smallMobileGpu(const std::string& name) {
    std::string n;
    for (const char c : name) n += char(std::tolower(static_cast<unsigned char>(c)));
    const auto has = [&](const char* s) { return n.find(s) != std::string::npos; };
    // The first number at or after `from`; -1 = none.
    const auto number = [&](std::size_t from) {
        while (from < n.size() && !std::isdigit(static_cast<unsigned char>(n[from]))) ++from;
        return from < n.size() ? std::atoi(n.c_str() + from) : -1;
    };
    if (const auto a = n.find("adreno"); a != std::string::npos) {
        const int v = number(a);
        if (v < 0) return false;
        return v < 630 || (v >= 700 && v <= 710);  // 3xx to 620; the small ones of the 700 series: 702, 710
    }
    if (const auto m = n.find("mali-"); m != std::string::npos) {
        if (n.compare(m + 5, 1, "g") != 0) return true;  // Mali-400 and the T series
        const int v = number(m + 6);
        if (v < 0) return false;
        const auto mc = n.find(" mc", m) != std::string::npos ? n.find(" mc", m) : n.find(" mp", m);
        const int cores = mc != std::string::npos ? number(mc) : 0;
        if (cores > 0 && cores <= 2) return true;
        return v == 31 || v == 51 || v == 52 || v == 57 || v == 68 || v == 71 || v == 72 || v == 310 || v == 510;
    }
    if (has("powervr")) return !has("dxt");  // (the D series of 2025 is a large one)
    return has("videocore") || has("vivante") || has("llvmpipe") || has("swiftshader");
}

inline DeviceTier classifyDevice(const DeviceFacts& f) {
    // "iPadN,M": N = the SoC generation. 1..7: A4..A10X; 11: A12 (mini 5, Air 3, iPad 8); 8: A12X/Z Pro 2018/2020,
    // 12: A13 (iPad 9), 13+: A14 / M1 and later.
    if (f.model.rfind("iPad", 0) == 0) {
        const int major = std::atoi(f.model.c_str() + 4);
        if (major > 0) return major <= 7 || major == 11 ? DeviceTier::Low : DeviceTier::Standard;
    }
    if (!f.devicePlatform) return DeviceTier::Standard;
    if (f.ramMb > 0 && f.ramMb < 3500) return DeviceTier::Low;
    return smallMobileGpu(f.gpu) ? DeviceTier::Basic : DeviceTier::Standard;
}

inline const char* deviceTierName(DeviceTier t) {
    return t == DeviceTier::Low ? "lite" : t == DeviceTier::Basic ? "basic" : "standard";
}

}  // namespace d2k::platform
