#pragma once
#include <SDL3/SDL.h>
#include <string>

namespace d2k::platform {
class Ui;
namespace captions {
// Return the caption's bounds in output pixels. Empty text draws nothing.
SDL_FRect draw(Ui& ui, const std::string& text, SDL_FRect safe = {});
} // namespace captions
} // namespace d2k::platform
