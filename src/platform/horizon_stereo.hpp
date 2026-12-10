#pragma once
// Meta Horizon OS stereo surface composition (Meta Quest; docs/horizon-os.md): the system shows the left half of the
// window to the left eye and the right half to the right eye, so a Full SBS frame (platform/stereo.hpp) is real stereo
// in the headset. Java side: android/app/src/main/java/org/opend2k/HorizonStereo.java. Elsewhere available() is false.

namespace d2k::platform::horizon {

enum class State { Mono, Pending, Active, Failed };

struct Status {
    State state = State::Mono;
    bool sbs = false;  // SBS is the composition set on the current surface
};

#if defined(__ANDROID__)
bool available();          // cached after the first call (SDL's thread)
void request(bool sbs);    // the composition to apply (asynchronously, on Android's UI thread; SDL's thread)
Status status();           // the last pushed, as one snapshot (no JNI)
#else
inline bool available() { return false; }
inline void request(bool) {}
inline Status status() { return {}; }
#endif

}  // namespace d2k::platform::horizon
