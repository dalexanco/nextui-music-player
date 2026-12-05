#include "ui/view/downloaded_icon.hpp"

#include <algorithm>
#include <cmath>

#include "ui_theme.h"

namespace {

/** The side of the surface, in pixels. The row blits it scaled down, which keeps the edges smooth. */
constexpr int kSide = 96;

/** The distance of the point (x, y) to the segment from (ax, ay) to (bx, by) */
float distanceToSegment(float x, float y, float ax, float ay, float bx, float by) {
    const float dx     = bx - ax;
    const float dy     = by - ay;
    const float length = dx * dx + dy * dy;
    const float along  = length > 0 ? std::clamp(((x - ax) * dx + (y - ay) * dy) / length, 0.0f, 1.0f) : 0.0f;
    return std::hypot(x - (ax + along * dx), y - (ay + along * dy));
}

/** The part of a pixel that a shape covers, from the signed distance of its center */
float coverage(float distance) {
    return std::clamp(0.5f - distance, 0.0f, 1.0f);
}

SDL_Surface* drawDownloaded(SDL_Color color) {
    SDL_Surface* surface = SDL_CreateRGBSurfaceWithFormat(0, kSide, kSide, 32, SDL_PIXELFORMAT_ARGB8888);
    if (!surface) return nullptr;
    auto* pixels             = static_cast<Uint32*>(surface->pixels);
    const int pitch          = surface->pitch / static_cast<int>(sizeof(Uint32));
    constexpr float center   = kSide * 0.5f;
    constexpr float radius   = kSide * 0.48f;
    constexpr float halfLine = kSide * 0.065f;
    for (int y = 0; y < kSide; y++) {
        for (int x = 0; x < kSide; x++) {
            const float px    = static_cast<float>(x) + 0.5f;
            const float py    = static_cast<float>(y) + 0.5f;
            const float disc  = std::hypot(px - center, py - center) - radius;
            const float check = std::min(distanceToSegment(px, py, kSide * 0.27f, kSide * 0.52f, kSide * 0.43f, kSide * 0.68f),
                                         distanceToSegment(px, py, kSide * 0.43f, kSide * 0.68f, kSide * 0.73f, kSide * 0.35f)) -
                                halfLine;
            const float alpha = coverage(disc) * (1.0f - coverage(check));
            pixels[y * pitch + x] =
                SDL_MapRGBA(surface->format, color.r, color.g, color.b, static_cast<Uint8>(alpha * color.a + 0.5f));
        }
    }
    return surface;
}

}  // namespace

SDL_Surface* getDownloadedIcon(bool selected) {
    struct Slot {
        SDL_Surface* surface = nullptr;
        SDL_Color color{};
    };
    static Slot slots[2];
    const SDL_Color wanted = Theme_getColor(selected ? THEME_ROLE_PRIMARY : THEME_ROLE_SECONDARY, selected);
    Slot& slot             = slots[selected ? 1 : 0];
    if (slot.surface && slot.color.r == wanted.r && slot.color.g == wanted.g && slot.color.b == wanted.b) {
        return slot.surface;
    }
    // An older surface can sit in a row view, thus it stays alive: the program frees it at the end
    slot.color   = wanted;
    slot.surface = drawDownloaded(wanted);
    return slot.surface;
}
