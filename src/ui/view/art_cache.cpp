#include "ui/view/art_cache.hpp"

#include <sys/stat.h>

#include <SDL2/SDL_image.h>

#include <algorithm>
#include <cstdint>
#include <list>
#include <string>

namespace {

/** How many images the cache keeps. The oldest use goes first. */
constexpr size_t kMaxEntries = 12;

struct Entry {
    std::string path;
    int64_t modified = 0;
    int64_t size     = 0;
    SDL_Surface* image = nullptr;
};

/** The most recent use is at the front */
std::list<Entry>& getEntries() {
    static std::list<Entry> entries;
    return entries;
}

bool getFileStamp(const char* path, int64_t& modified, int64_t& size) {
    struct stat info {};
    if (stat(path, &info) != 0) return false;
    modified = static_cast<int64_t>(info.st_mtime);
    size     = static_cast<int64_t>(info.st_size);
    return true;
}

/** Returns the cached image of `path`, decoding it when it is not there or changed. */
SDL_Surface* findOrDecode(const char* path) {
    int64_t modified = 0;
    int64_t size     = 0;
    if (!path || !getFileStamp(path, modified, size)) return nullptr;
    auto& entries = getEntries();
    for (auto it = entries.begin(); it != entries.end(); ++it) {
        if (it->path != path) continue;
        if (it->modified == modified && it->size == size) {
            entries.splice(entries.begin(), entries, it);
            return entries.front().image;
        }
        SDL_FreeSurface(it->image);
        entries.erase(it);
        break;
    }
    SDL_Surface* loaded = IMG_Load(path);
    if (!loaded) return nullptr;
    SDL_Surface* converted = SDL_ConvertSurfaceFormat(loaded, SDL_PIXELFORMAT_ARGB8888, 0);
    SDL_FreeSurface(loaded);
    if (!converted) return nullptr;
    SDL_Surface* small = scaleArtDown(converted, kArtCacheSide);
    SDL_FreeSurface(converted);
    if (!small) return nullptr;
    entries.push_front(Entry{path, modified, size, small});
    while (entries.size() > kMaxEntries) {
        SDL_FreeSurface(entries.back().image);
        entries.pop_back();
    }
    return small;
}

}  // namespace

SDL_Surface* scaleArtDown(SDL_Surface* source, int side) {
    if (!source || source->format->format != SDL_PIXELFORMAT_ARGB8888 || side <= 0) return nullptr;
    const int longer = std::max(source->w, source->h);
    const int width  = longer > side ? std::max(1, source->w * side / longer) : source->w;
    const int height = longer > side ? std::max(1, source->h * side / longer) : source->h;
    SDL_Surface* result = SDL_CreateRGBSurfaceWithFormat(0, width, height, 32, SDL_PIXELFORMAT_ARGB8888);
    if (!result) return nullptr;
    const auto* in = static_cast<const uint32_t*>(source->pixels);
    auto* out      = static_cast<uint32_t*>(result->pixels);
    const int inPitch  = source->pitch / 4;
    const int outPitch = result->pitch / 4;
    for (int y = 0; y < height; y++) {
        const int y0 = y * source->h / height;
        const int y1 = std::max(y0 + 1, (y + 1) * source->h / height);
        for (int x = 0; x < width; x++) {
            const int x0 = x * source->w / width;
            const int x1 = std::max(x0 + 1, (x + 1) * source->w / width);
            // The color channels weigh by the alpha of their pixel, since the alpha is straight
            uint64_t a = 0, r = 0, g = 0, b = 0;
            for (int sy = y0; sy < y1; sy++) {
                for (int sx = x0; sx < x1; sx++) {
                    const uint32_t p = in[sy * inPitch + sx];
                    const uint64_t pa = p >> 24;
                    a += pa;
                    r += ((p >> 16) & 0xff) * pa;
                    g += ((p >> 8) & 0xff) * pa;
                    b += (p & 0xff) * pa;
                }
            }
            const uint64_t count = static_cast<uint64_t>(y1 - y0) * static_cast<uint64_t>(x1 - x0);
            if (a == 0) {
                out[y * outPitch + x] = 0;
                continue;
            }
            out[y * outPitch + x] = (static_cast<uint32_t>(a / count) << 24) | (static_cast<uint32_t>(r / a) << 16) |
                                    (static_cast<uint32_t>(g / a) << 8) | static_cast<uint32_t>(b / a);
        }
    }
    return result;
}

SDL_Surface* loadCachedArt(const char* path) {
    SDL_Surface* image = findOrDecode(path);
    return image ? SDL_DuplicateSurface(image) : nullptr;
}

void prefetchArt(const char* path) { findOrDecode(path); }
