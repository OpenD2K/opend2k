#include "platform/platform_info.hpp"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cstdlib>
#include <cstring>

#if defined(__APPLE__)
#include <sys/sysctl.h>
#include <sys/types.h>
#endif
#if defined(__ANDROID__)
#include <sys/system_properties.h>
#endif

namespace d2k::platform {

std::string deviceModel() {
    if (const char* sim = std::getenv("SIMULATOR_MODEL_IDENTIFIER"); sim && *sim) return sim;
#if defined(__APPLE__)
    char buf[64] = {};
    std::size_t n = sizeof buf - 1;
    if (sysctlbyname("hw.machine", buf, &n, nullptr, 0) == 0) return std::string(buf);
#endif
#if defined(__ANDROID__)
    char man[PROP_VALUE_MAX] = {}, mod[PROP_VALUE_MAX] = {};
    __system_property_get("ro.product.manufacturer", man);
    __system_property_get("ro.product.model", mod);
    if (*mod) return *man ? std::string(man) + " " + mod : std::string(mod);
#endif
    return {};
}

namespace {
std::string& gpuName() {
    static std::string n;
    return n;
}
}  // namespace

void setDeviceGpu(const std::string& name) { gpuName() = name; }

bool testDevice() {
    const char* e = std::getenv("D2K_TEST_DEVICE_GPU");
    return e && *e;
}

DeviceTier deviceTier() {
    if (testDevice()) return classifyDevice({true, "test", std::getenv("D2K_TEST_DEVICE_GPU"), 8000});
    return classifyDevice({kDevicePlatform, deviceModel(), gpuName(), SDL_GetSystemRAM()});
}

bool isPhoneDevice() {
#if defined(__ANDROID__)
    // Android: a phone = the screen's short side under 600 dp (the platform's phone / tablet line);
    // SDL reports the display in pixels and the density as the content scale.
    static const bool phone = [] {
        // Android TV is never a phone: a 1080p TV reports density 2.0 = 540 dp, under the line (owner's TCL TV got the
        // phone layout). TVs use the normal layout with TV mode (docs/gamepad.md).
        if (SDL_IsTV()) {
            SDL_Log("Android TV: the TV layout (not the phone layout)");
            return false;
        }
        const SDL_DisplayID d = SDL_GetPrimaryDisplay();
        const SDL_DisplayMode* m = d ? SDL_GetDesktopDisplayMode(d) : nullptr;
        const float s = d ? SDL_GetDisplayContentScale(d) : 0.0f;
        if (!m || s <= 0.0f) return true;
        const float dp = float(std::min(m->w, m->h)) / s;
        SDL_Log("Android display: %dx%d px, density %.2f -> short side %.0f dp (%s)", m->w, m->h, double(s), double(dp),
                dp < 600 ? "phone layout" : "tablet layout");
        return dp < 600.0f;
    }();
    return phone;
#else
    static const bool phone = deviceModel().rfind("iPhone", 0) == 0 || deviceModel().rfind("iPod", 0) == 0;
    return phone;
#endif
}

}  // namespace d2k::platform
