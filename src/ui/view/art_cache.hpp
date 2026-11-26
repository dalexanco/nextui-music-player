#ifndef __UI_VIEW_ART_CACHE_HPP__
#define __UI_VIEW_ART_CACHE_HPP__

#include <SDL2/SDL.h>

/**
 * The longer side, in pixels, that a cached image keeps. The art of a detail panel is about a third
 * of the screen wide, thus a larger image would only cost memory and time to scale.
 */
constexpr int kArtCacheSide = 360;

/**
 * Returns a copy of the image in the file at `path`, ARGB8888 with straight alpha, scaled down to fit
 * `kArtCacheSide` (a smaller image keeps its size). The caller owns the copy. The first load of a
 * file decodes it, which takes long for a large cover, and the next ones copy a small surface. A file
 * that changed on the disk is decoded again.
 * Returns: nullptr when the file does not load
 */
SDL_Surface* loadCachedArt(const char* path);

/** Decodes the file at `path` into the cache, with no copy, so that its next `loadCachedArt()` is fast. */
void prefetchArt(const char* path);

/** Scales `source` down so that its longer side is `side` at most, averaging the pixels it covers. Mostly for tests. */
SDL_Surface* scaleArtDown(SDL_Surface* source, int side);

#endif
