#pragma once
#include "platform/achievements.hpp"
#include <SDL3/SDL_rect.h>

namespace d2k::platform {
class Ui;
namespace awards {
void drawBadge(Ui& ui, SDL_FRect box, Award id, bool earned);
}
} // namespace d2k::platform
