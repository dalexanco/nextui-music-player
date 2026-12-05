#include "ui/view/check_icon.hpp"

#include <algorithm>
#include <cmath>

#include "ui_theme.h"

// The NextUI headers declare C functions and have no guard of their own
extern "C" {
#include "defines.h"
#include "api.h"
}

namespace {

/** The side of the surface, in units of the screen: the side of the icon of a row */
constexpr int kUnits = 24;
/** Half the width of the stroke, as a part of the side */
constexpr float kHalfStroke = 0.0475f;

/** The distance of the point (x, y) to the segment from (ax, ay) to (bx, by) */
float distanceToSegment(float x, float y, float ax, float ay, float bx, float by) {
    const float dx     = bx - ax;
    const float dy     = by - ay;
    const float length = dx * dx + dy * dy;
    const float along  = length > 0 ? std::clamp(((x - ax) * dx + (y - ay) * dy) / length, 0.0f, 1.0f) : 0.0f;
    return std::hypot(x - (ax + along * dx), y - (ay + along * dy));
}

SDL_Surface* drawCheck(SDL_Color color) {
    // The final size on the screen, thus the row blits the surface with no scale
    const int side       = SCALE1(kUnits);
    SDL_Surface* surface = SDL_CreateRGBSurfaceWithFormat(0, side, side, 32, SDL_PIXELFORMAT_ARGB8888);
    if (!surface) return nullptr;
    auto* pixels    = static_cast<Uint32*>(surface->pixels);
    const int pitch = surface->pitch / static_cast<int>(sizeof(Uint32));
    const auto size = static_cast<float>(side);
    for (int y = 0; y < side; y++) {
        for (int x = 0; x < side; x++) {
            const float px = static_cast<float>(x) + 0.5f;
            const float py = static_cast<float>(y) + 0.5f;
            // A short stroke down to the foot, then a long stroke up. The mark is as wide as the star.
            const float d = std::min(distanceToSegment(px, py, size * 0.24f, size * 0.52f, size * 0.41f, size * 0.69f),
                                     distanceToSegment(px, py, size * 0.41f, size * 0.69f, size * 0.76f, size * 0.32f));
            // The alpha ramps over one pixel at the edge of the stroke
            const float alpha     = std::clamp(0.5f + size * kHalfStroke - d, 0.0f, 1.0f);
            pixels[y * pitch + x] =
                SDL_MapRGBA(surface->format, color.r, color.g, color.b, static_cast<Uint8>(alpha * color.a + 0.5f));
        }
    }
    return surface;
}

}  // namespace

SDL_Surface* getCheckIcon(bool selected) {
    struct Slot {
        SDL_Surface* surface = nullptr;
        SDL_Color color{};
    };
    static Slot slots[2];
    const SDL_Color wanted = Theme_getColor(THEME_ROLE_PRIMARY, selected);
    Slot& slot             = slots[selected ? 1 : 0];
    if (slot.surface && slot.color.r == wanted.r && slot.color.g == wanted.g && slot.color.b == wanted.b) {
        return slot.surface;
    }
    // An older surface can sit in a row view, thus it stays alive: the program frees it at the end
    slot.color   = wanted;
    slot.surface = drawCheck(wanted);
    return slot.surface;
}
