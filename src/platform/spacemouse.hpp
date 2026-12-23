#pragma once

#include "platform/spacemouse_axes.hpp"

#include <cstddef>
#include <cstdint>

#ifdef _WIN32
#include <SDL3/SDL_system.h>
#include <SDL3/SDL_log.h>
#include <windows.h>
#endif

namespace d2k::platform {

// One instance owned by the SDL event loop, on its main thread.
class SpaceMouse {
public:
    SpaceMouse() = default;
    SpaceMouse(const SpaceMouse&) = delete;
    SpaceMouse& operator=(const SpaceMouse&) = delete;
    ~SpaceMouse() { sample(false); }

    SpaceMouseAxes sample(bool active) {
#ifdef _WIN32
        if (active != active_) {
            active_ = active;
            // Generic Desktop / Multi-axis Controller only. Null HWND routes to the
            // focused window. No system-wide hook, exclusive handle or input sink.
            RAWINPUTDEVICE device{1, 8, RIDEV_DEVNOTIFY, nullptr};
            if (active) {
                registered_ = RegisterRawInputDevices(&device, 1, sizeof(device)) != FALSE;
                if (registered_) SDL_SetWindowsMessageHook(onMessage, this);
                else SDL_Log("SpaceMouse: Raw Input registration failed (%lu)", GetLastError());
            } else if (registered_) {
                SDL_SetWindowsMessageHook(nullptr, nullptr);
                device.dwFlags = RIDEV_REMOVE;
                RegisterRawInputDevices(&device, 1, sizeof(device));
                registered_ = false;
                reset();
            }
        }
        if (registered_) return motion_.sample(GetTickCount());
#else
        (void)active;
#endif
        return {};
    }

private:
#ifdef _WIN32
    void reset() {
        source_ = nullptr;
        motion_ = {};
    }

    static bool SDLCALL onMessage(void* context, MSG* msg) {
        auto& self = *static_cast<SpaceMouse*>(context);
        if (msg->message == WM_INPUT && GET_RAWINPUT_CODE_WPARAM(msg->wParam) == RIM_INPUT) {
            self.input(reinterpret_cast<HRAWINPUT>(msg->lParam), msg->time);
        } else if (msg->message == WM_INPUT_DEVICE_CHANGE && msg->wParam == GIDC_REMOVAL &&
                   self.source_ == reinterpret_cast<HANDLE>(msg->lParam)) {
            self.reset();
        }
        return true;  // SDL and DefWindowProc still process the original message.
    }

    static bool supported(HANDLE device) {
        RID_DEVICE_INFO info{};
        UINT size = info.cbSize = sizeof(info);
        if (GetRawInputDeviceInfoW(device, RIDI_DEVICEINFO, &info, &size) == UINT(-1) ||
            info.dwType != RIM_TYPEHID || info.hid.usUsagePage != 1 || info.hid.usUsage != 8) return false;
        // The 3Dconnexion Numpad Pro also advertises usage 1:8. Earlier
        // SpaceNavigator / SpacePilot models use the Logitech vendor ID.
        return (info.hid.dwVendorId == 0x256f && info.hid.dwProductId != 0xc665) ||
               (info.hid.dwVendorId == 0x046d && (info.hid.dwProductId & 0xfff0) == 0xc620);
    }

    void input(HRAWINPUT inputHandle, DWORD time) {
        // WM_INPUT can contain a batch of HID reports. Do not allocate inside the hook.
        alignas(RAWINPUT) std::uint8_t buffer[4096];
        UINT capacity = sizeof(buffer);
        const UINT n = GetRawInputData(inputHandle, RID_INPUT, buffer, &capacity, sizeof(RAWINPUTHEADER));
        constexpr std::size_t offset = offsetof(RAWINPUT, data) + offsetof(RAWHID, bRawData);
        if (n == UINT(-1) || n < offset) return;
        const auto& packet = *reinterpret_cast<const RAWINPUT*>(buffer);
        if (packet.header.dwType != RIM_TYPEHID || !packet.header.hDevice) return;
        const auto& hid = packet.data.hid;
        const auto stride = hid.dwSizeHid;
        if (stride < 7 || hid.dwCount > (n - offset) / stride) return;
        for (DWORD i = 0; i < hid.dwCount; ++i) {
            const auto* report = buffer + offset + i * stride;
            if (report[0] != 1 && report[0] != 2) continue;
            if (source_ != packet.header.hDevice) {
                if (!supported(packet.header.hDevice)) return;
                reset();
                source_ = packet.header.hDevice;
            }
            motion_.report({report, stride}, time);
        }
    }

    bool active_ = false, registered_ = false;
    HANDLE source_ = nullptr;
    spacemouse::Motion motion_;
#endif
};

}  // namespace d2k::platform
