#pragma once

#include "formats/aud.hpp"

namespace d2k::platform {

// AUD, WAV or Ogg Vorbis. The mixer takes 16-bit PCM with the original rate and number of channels.
formats::AudClip loadSoundFile(const std::string& path, bool music = false);

}  // namespace d2k::platform
