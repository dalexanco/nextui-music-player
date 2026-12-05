#include "ui/podcast_episodes_page.hpp"

#include <memory>
#include <set>
#include <string>
#include <vector>

#include <algorithm>
#include <functional>
#include "podcast.h"
#include "toast.h"
#include "ui/podcast_on_device.hpp"
#include "ui/podcast_playing_page.hpp"
#include "ui/podcast_tabs_view.hpp"
#include "ui/wifi_dialog_page.hpp"
#include "wifi.h"

namespace {

/** The most episodes of one feed that the list holds */
constexpr int kMaxEpisodes = 2000;

/**
 * The episodes of a subscription, read once into briefs: the rows must not read the file again. The
 * rows are the episodes of the selected tab: a row index is not the index of its episode.
 */
class PodcastEpisodesSource final : public SubListSource {
public:
    PodcastEpisodesSource(int feedIndex, std::function<void(int)> onPick)
        : feedIndex(feedIndex), onPick(std::move(onPick)), tab(getOpeningTab(Wifi_isConnected())), briefs(kMaxEpisodes) {
        read();
    }

    int getCount() const override { return static_cast<int>(shown.size()); }

    std::string getRowText(int index) const override {
        const int episode = getEpisodeAt(index);
        return episode >= 0 ? briefs[static_cast<size_t>(episode)].title : std::string();
    }

    UiView* getTabsView() override { return &tabsView; }

    void stepTab(int step) override {
        tab = stepEpisodeTab(tab, step);
        filter();
    }

    /** A download that runs, waits or failed. The duration is not a value of the rows. */
    std::string getRowValue(int index) const override {
        int progress = 0;
        switch (getDownloadStatus(getEpisodeAt(index), progress)) {
            case PODCAST_DOWNLOAD_DOWNLOADING: return std::to_string(progress) + " %";
            case PODCAST_DOWNLOAD_PENDING:     return "Queued";
            case PODCAST_DOWNLOAD_FAILED:      return "Failed";
            default:                           return {};
        }
    }

    SubListMark getRowMark(int index) const override {
        const int episode = getEpisodeAt(index);
        if (episode < 0) return SubListMark::None;
        const PodcastEpisodeBrief& brief = briefs[static_cast<size_t>(episode)];
        if (brief.is_new) return SubListMark::New;
        return brief.progress_sec == -1 ? SubListMark::Done : SubListMark::None;
    }

    bool isPlaying(int index) const override {
        const int episode = getEpisodeAt(index);
        return episode >= 0 && Podcast_isActive() && Podcast_getCurrentFeedIndex() == feedIndex &&
               Podcast_getCurrentEpisodeIndex() == episode;
    }

    int getInitialIndex() const override {
        for (int index = 0; index < getCount(); index++) {
            if (isPlaying(index)) return index;
        }
        return 0;
    }

    std::string getEmptyMessage() const override {
        switch (tab) {
            case EpisodeTab::OnDevice: return "No episodes on the device";
            case EpisodeTab::Online:   return "No episodes online";
            case EpisodeTab::All:      break;
        }
        return "No episodes available";
    }

    std::string getVerb(int index) const override {
        int progress      = 0;
        const int episode = getEpisodeAt(index);
        const int status  = getDownloadStatus(episode, progress);
        if (status == PODCAST_DOWNLOAD_DOWNLOADING || status == PODCAST_DOWNLOAD_PENDING) return "CANCEL";
        const PodcastFeed* feed = Podcast_getSubscription(feedIndex);
        if (!feed || episode < 0 || !Podcast_episodeFileExists(const_cast<PodcastFeed*>(feed), episode)) return "DOWNLOAD";
        return briefs[static_cast<size_t>(episode)].progress_sec > 0 ? "RESUME" : "PLAY";
    }

    long getVersion() const override {
        // The downloads of this feed: their state moves the rows and the label of A
        long version = localVersion * 1000003L;
        int queueCount = 0;
        const PodcastDownloadItem* queue = Podcast_getDownloadQueue(&queueCount);
        const PodcastFeed* feed          = Podcast_getSubscription(feedIndex);
        for (int index = 0; feed && index < queueCount; index++) {
            if (std::string(queue[index].feed_url) != feed->feed_url) continue;
            version = version * 31 + queue[index].status * 101 + queue[index].progress_percent / 10;
        }
        return version;
    }

    std::vector<SubListKey> getKeys() const override {
        return {SubListKey{input::Button::Y, "Refresh the episodes"}, SubListKey{input::Button::X, "Mark as played"}};
    }

    std::string getKeyLabel(const SubListKey& key, int index) const override {
        if (key.button != input::Button::X) return key.label;
        // The row that is listened to goes back to new
        const int episode = getEpisodeAt(index);
        return episode >= 0 && briefs[static_cast<size_t>(episode)].progress_sec == -1 ? "Mark as new" : key.label;
    }

    void onTick() override {
        Podcast_update();
        if (!Podcast_checkRefreshCompleted()) return;
        Podcast_invalidateEpisodeCache();
        const PodcastFeed* feed = Podcast_getSubscription(feedIndex);
        if (feed && feed->new_episode_count > 0) {
            const std::string text = std::to_string(feed->new_episode_count) + (feed->new_episode_count > 1 ? " new episodes found!" : " new episode found!");
            Toast_show(text.c_str(), TOAST_DURATION);
        } else {
            Toast_show("Already up to date", TOAST_DURATION);
        }
        Podcast_saveSubscriptions();
        localVersion++;
    }

    void onReload() override { read(); }

    bool onActivate(int index, PageNavigator& navigator) override {
        PodcastFeed* feed = Podcast_getSubscription(feedIndex);
        const int episode = getEpisodeAt(index);
        if (!feed || episode < 0) return false;
        const PodcastEpisodeBrief& brief = briefs[static_cast<size_t>(episode)];
        int progress                     = 0;
        const int status                 = getDownloadStatus(episode, progress);
        if (status == PODCAST_DOWNLOAD_DOWNLOADING || status == PODCAST_DOWNLOAD_PENDING) {
            const bool done = Podcast_cancelEpisodeDownload(feed->feed_url, brief.guid) == 0;
            // The download removes its part of a file a moment later
            if (done) cancelled.insert(brief.guid);
            Toast_show(done ? "Download cancelled" : "Cancel failed", TOAST_DURATION);
            localVersion++;
        } else if (Podcast_episodeFileExists(feed, episode)) {
            if (onPick) {
                // The player that opened the list takes the episode
                if (!isPlaying(index)) onPick(episode);
                return true;
            }
            // An episode that plays already gets its player back
            navigator.open(isPlaying(index) ? PodcastPlayingPage{} : PodcastPlayingPage{feedIndex, episode});
        } else {
            const std::string guid = brief.guid;
            navigator.openForResult(WifiDialogPage{}, [this, guid](const bool& connected) {
                if (!connected) {
                    Toast_show("No network connection", TOAST_DURATION);
                    return;
                }
                PodcastFeed* now = Podcast_getSubscription(feedIndex);
                const int at     = findGuid(guid);
                if (!now || at < 0) return;
                cancelled.erase(guid);
                Toast_show(Podcast_queueDownload(now, at) == 0 ? "Downloading..." : "Download failed", TOAST_DURATION);
                localVersion++;
            });
        }
        return false;
    }

    void onKey(input::Button button, int index, PageNavigator& navigator) override {
        PodcastFeed* feed = Podcast_getSubscription(feedIndex);
        if (!feed) return;
        if (button == input::Button::Y) {
            if (Podcast_isRefreshing()) {
                Toast_show("Already refreshing...", TOAST_DURATION);
                return;
            }
            navigator.openForResult(WifiDialogPage{}, [this](const bool& connected) {
                if (!connected) {
                    Toast_show("No network connection", TOAST_DURATION);
                } else if (Podcast_startRefreshFeed(feedIndex) == 0 || Podcast_isRefreshing()) {
                    Toast_show("Checking for new episodes...", TOAST_DURATION);
                }
            });
            return;
        }
        const int episode = getEpisodeAt(index);
        if (button != input::Button::X || episode < 0) return;
        PodcastEpisode* ep = Podcast_getEpisode(feedIndex, episode);
        if (!ep) return;
        // Toggle the listened state
        if (ep->progress_sec == -1) {
            ep->progress_sec = 0;
            Podcast_saveProgress(feed->feed_url, ep->guid, 0);
            Toast_show("Marked as unplayed", TOAST_DURATION);
        } else {
            ep->progress_sec = -1;
            Podcast_markAsPlayed(feed->feed_url, ep->guid);
            Podcast_removeContinueListening(feed->feed_url, ep->guid);
            Toast_show("Marked as played", TOAST_DURATION);
        }
        Podcast_flushProgress();
    }

private:
    void read() {
        count    = Podcast_getEpisodeBriefs(feedIndex, briefs.data(), kMaxEpisodes);
        onDevice = getEpisodesOnDevice(feedIndex);
        onDevice.resize(static_cast<size_t>(count));
        for (int episode = 0; episode < count; episode++) {
            if (cancelled.count(briefs[static_cast<size_t>(episode)].guid)) onDevice[static_cast<size_t>(episode)] = false;
        }
        filter();
    }

    /** Takes the episodes of the selected tab, and counts those of each tab. */
    void filter() {
        shown = filterEpisodes(onDevice, tab);
        tabsView.setTabs(count, static_cast<int>(std::count(onDevice.begin(), onDevice.end(), true)), tab);
    }

    /** Returns the index of the episode of the row at `index`, or -1 with no such row. */
    int getEpisodeAt(int index) const {
        return index >= 0 && index < getCount() ? shown[static_cast<size_t>(index)] : -1;
    }

    int findGuid(const std::string& guid) const {
        for (int index = 0; index < count; index++) {
            if (guid == briefs[static_cast<size_t>(index)].guid) return index;
        }
        return -1;
    }

    /** Returns the status of the download of the episode at `index` of the feed, or -1 when it is not in the queue. */
    int getDownloadStatus(int index, int& progress) const {
        progress = 0;
        const PodcastFeed* feed = Podcast_getSubscription(feedIndex);
        if (!feed || index < 0 || index >= count) return -1;
        return Podcast_getEpisodeDownloadStatus(feed->feed_url, briefs[static_cast<size_t>(index)].guid, &progress);
    }

    int feedIndex;
    std::function<void(int)> onPick;
    EpisodeTab tab;
    std::vector<PodcastEpisodeBrief> briefs;
    /** For each episode, whether its file is on the device */
    std::vector<bool> onDevice;
    /** The episodes of the rows */
    std::vector<int> shown;
    /** The guids whose download was cancelled on this page */
    std::set<std::string> cancelled;
    PodcastTabsView tabsView;
    int count = 0;
    long localVersion = 0;
};

}  // namespace

SubListPage makePodcastEpisodesPage(int feedIndex, std::function<void(int)> onPick) {
    const PodcastFeed* feed = Podcast_getSubscription(feedIndex);
    return SubListPage(feed ? feed->title : "Episodes", "EPISODES", "PLAY", THEME_SOURCE_PODCAST,
                       std::make_shared<PodcastEpisodesSource>(feedIndex, std::move(onPick)), HELP_PODCAST_EPISODES);
}
