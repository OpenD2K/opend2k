#pragma once
// Detects an audio device that stopped consuming (Android: audio focus lost, AAudio stream disconnected, a Bluetooth
// sink gone): the bytes queued in the channel streams stay the same for a while although the device is not paused.
// Without it every channel looks "busy" for ever (SoundOutput::busy = queued > 0), the speech queue never advances
// and all sound is gone until the app restarts. Pure (no SDL): tested by game_test.

#include <cstdint>

namespace d2k::game {

class AudioStallWatch {
public:
    explicit AudioStallWatch(std::uint32_t timeoutMs = 2500) : timeoutMs_(timeoutMs) {}
    // Call once per frame. `queuedBytes` = everything queued over all streams, `paused` = the device is paused on
    // purpose (background). Returns true once when the queue has not moved for the timeout.
    bool update(std::uint64_t nowMs, std::int64_t queuedBytes, bool paused) {
        if (paused || queuedBytes <= 0 || queuedBytes != last_) {
            last_ = queuedBytes;
            since_ = nowMs;
            return false;
        }
        if (nowMs - since_ < timeoutMs_) return false;
        since_ = nowMs;  // report again only after another timeout (the caller reopens the device meanwhile)
        return true;
    }
    void reset() { last_ = -1; }

private:
    std::uint32_t timeoutMs_;
    std::int64_t last_ = -1;
    std::uint64_t since_ = 0;
};

}  // namespace d2k::game
