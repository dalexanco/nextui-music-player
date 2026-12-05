#ifndef __UI_PODCAST_TABS_VIEW_HPP__
#define __UI_PODCAST_TABS_VIEW_HPP__

#include <array>

#include "ui/podcast_on_device.hpp"
#include "ui/view/rounded_rect_view.hpp"
#include "ui/view/text_view.hpp"
#include "ui/view/ui_layout.hpp"

/**
 * The tabs of the episode list, as a row of chips with their counts: the selected one is filled with
 * the accent of the podcasts, the others are translucent. L1 and R1 switch them.
 */
class PodcastTabsView final : public UiLayout {
public:
    PodcastTabsView();

    void setTabs(int all, int onDevice, EpisodeTab selected);

    void layout(UiLayoutContext& context) override;

private:
    struct Chip {
        RoundedRectView shape;
        TextView text;
        Chip();
    };

    std::array<Chip, kEpisodeTabCount> chips;
};

#endif
