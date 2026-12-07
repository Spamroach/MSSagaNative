#pragma once
#include "assets.h"
#include <SDL3/SDL.h>

namespace menu {
constexpr float width = 480.f * 16 / 9;
constexpr float inset = (width - 640.f) / 2;
constexpr int margin = 86;
constexpr float extra = inset / 1.25f;
constexpr SDL_FRect backgroundSource{margin - extra, 0, 512 + 2 * extra, 448};
constexpr SDL_FRect canvas{0, 0, width, 480};
Atlas extend(const Atlas& image, bool title);
}
