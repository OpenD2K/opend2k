#pragma once
#include "platform/subtitle_generator.hpp"

#include <functional>
#include <string_view>

namespace d2k::platform::captions {
inline constexpr char kVoice[] = "ggml-silero-v6.2.0.bin";
inline constexpr char kSpeech[] = "ggml-small.bin";
inline constexpr char kTranslation[] = "Qwen3-4B-Instruct-2507-Q4_K_M.gguf";

// The download path receives only a directory and model selection. No
// film identifier, transcript, language code or audio enters a request.
using Transfer = std::function<void(Phase, std::uint64_t, std::uint64_t)>;
Problem verifyModels(const std::filesystem::path& dir, bool translation, bool fetch, const std::atomic<bool>& cancel,
                     const Transfer& progress);
} // namespace d2k::platform::captions
