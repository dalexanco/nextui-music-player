#include "ui/podcast_on_device.hpp"

#include <algorithm>
#include <dirent.h>
#include <unordered_map>

namespace {

/** What is known of the files of one show */
struct ShowFiles {
    std::string title;
    std::string directory;
    /** What `onDevice` was read from */
    std::string signature;
    std::vector<bool> onDevice;
};

/** The directory of the downloads of a show: the one of the file of its first episode. */
std::string getShowDirectory(PodcastFeed* feed) {
    char path[PODCAST_MAX_URL];
    Podcast_getEpisodeLocalPath(feed, 0, path, sizeof(path));
    const std::string file(path);
    const size_t slash = file.rfind('/');
    return slash == std::string::npos ? std::string() : file.substr(0, slash);
}

std::vector<std::string> listFiles(const std::string& directory) {
    std::vector<std::string> names;
    DIR* dir = opendir(directory.c_str());
    if (!dir) return names;
    while (const dirent* entry = readdir(dir)) {
        if (entry->d_name[0] != '.') names.emplace_back(entry->d_name);
    }
    closedir(dir);
    std::sort(names.begin(), names.end());
    return names;
}

std::string makeSignature(const PodcastFeed& feed, const std::vector<std::string>& files) {
    std::string signature = std::to_string(feed.episode_count) + '/' + std::to_string(feed.last_updated);
    for (const std::string& name : files) signature += '\n' + name;
    int queued                       = 0;
    const PodcastDownloadItem* queue = Podcast_getDownloadQueue(&queued);
    for (int index = 0; index < queued; index++) {
        if (std::string(queue[index].feed_url) != feed.feed_url) continue;
        signature += '\n' + std::string(queue[index].episode_guid) + ':' + std::to_string(queue[index].status);
    }
    return signature;
}

}  // namespace

std::vector<bool> getEpisodesOnDevice(int feedIndex) {
    static std::unordered_map<std::string, ShowFiles> shows;
    PodcastFeed* feed = Podcast_getSubscription(feedIndex);
    if (!feed || feed->episode_count <= 0) return {};

    ShowFiles& show = shows[feed->feed_url];
    if (show.directory.empty() || show.title != feed->title) {
        // The cache of the engine goes by the index of the feed, which an unsubscribe moves
        Podcast_invalidateEpisodeCache();
        show           = ShowFiles{};
        show.title     = feed->title;
        show.directory = getShowDirectory(feed);
        if (show.directory.empty()) return {};
    }

    const std::vector<std::string> files = listFiles(show.directory);
    const std::string signature          = makeSignature(*feed, files);
    if (signature == show.signature) return show.onDevice;

    // A refresh writes the episodes again
    Podcast_invalidateEpisodeCache();
    show.onDevice = findEpisodeFiles(feed->episode_count, static_cast<int>(files.size()), [feed](int index) {
        if (!Podcast_episodeFileExists(feed, index)) return std::string();
        char path[PODCAST_MAX_URL];
        Podcast_getEpisodeLocalPath(feed, index, path, sizeof(path));
        return std::string(path);
    });
    for (int index = 0; index < static_cast<int>(show.onDevice.size()); index++) {
        if (!show.onDevice[static_cast<size_t>(index)]) continue;
        const PodcastEpisode* episode = Podcast_getEpisode(feedIndex, index);
        if (!episode || !isWholeFile(Podcast_getEpisodeDownloadStatus(feed->feed_url, episode->guid, nullptr))) {
            show.onDevice[static_cast<size_t>(index)] = false;
        }
    }
    show.signature = signature;
    return show.onDevice;
}
