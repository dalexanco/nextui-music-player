#include "ui/podcast_tabs_view.hpp"

#include <string>

#include "ui_fonts.h"
#include "ui_theme.h"

// The NextUI headers declare C functions and have no guard of their own
extern "C" {
#include "defines.h"
#include "api.h"
}

PodcastTabsView::Chip::Chip() : text(Fonts_getSmall(), false) {}

PodcastTabsView::PodcastTabsView() = default;

void PodcastTabsView::setTabs(int all, int onDevice, EpisodeTab selected) {
    const std::array<std::string, kEpisodeTabCount> labels = {
        "ALL " + std::to_string(all),
        "ON DEVICE " + std::to_string(onDevice),
        "ONLINE " + std::to_string(all - onDevice),
    };
    // Fully transparent: no edge
    //noinspection HardcodedColor
    const SDL_Color none = {0, 0, 0, 0};
    // The translucent pill of ChipView: the primary color at 14 %
    SDL_Color quiet = Theme_getColor(THEME_ROLE_PRIMARY, false);
    quiet.a         = 36;
    for (int index = 0; index < kEpisodeTabCount; index++) {
        const bool here = index == static_cast<int>(selected);
        Chip& chip      = chips[static_cast<size_t>(index)];
        chip.text.setText(labels[static_cast<size_t>(index)]);
        chip.text.setColor(Theme_getColor(here ? THEME_ROLE_PRIMARY : THEME_ROLE_SECONDARY, false));
        chip.shape.setStyle(RoundedRectStyle{here ? Theme_getAccent(THEME_SOURCE_PODCAST) : quiet, none, 0, 0});
    }
}

void PodcastTabsView::layout(UiLayoutContext& context) {
    const int height  = SCALE1(PILL_SIZE) / 2;
    const int padding = SCALE1(9);
    int x             = 0;
    for (Chip& chip : chips) {
        UiLayoutContext measuring = context.createMeasuringContext();
        const UiSize text         = measuring.layoutChild(chip.text, SDL_Rect{0, 0, context.getMaxSize().w, height}).getSize();
        const int width           = text.w + 2 * padding;
        context.layoutChild(chip.shape, SDL_Rect{x, 0, width, height});
        context.layoutChild(chip.text, SDL_Rect{x + padding, (height - text.h) / 2, text.w, text.h});
        x += width + SCALE1(6);
    }
    context.setSize(UiSize{context.getMaxSize().w, height});
}
