#ifndef __UI_PODCAST_ON_DEVICE_HPP__
#define __UI_PODCAST_ON_DEVICE_HPP__

#include <functional>
#include <set>
#include <string>
#include <vector>

#include "podcast.h"

/** The tabs of the episode list, in the order of their chips */
enum class EpisodeTab { All, OnDevice, Online };
constexpr int kEpisodeTabCount = 3;

/** The tab that the episode list opens on: without a network, only the files of the card play. */
inline EpisodeTab getOpeningTab(bool connected) {
    return connected ? EpisodeTab::All : EpisodeTab::OnDevice;
}

/** The tab `step` places further. The tabs wrap, as those of the launcher do. */
inline EpisodeTab stepEpisodeTab(EpisodeTab tab, int step) {
    const int next = (static_cast<int>(tab) + step % kEpisodeTabCount + kEpisodeTabCount) % kEpisodeTabCount;
    return static_cast<EpisodeTab>(next);
}

/**
 * Tells whether the file of an episode is whole, from the status of its download (-1: not in the
 * queue). A download that waits, runs or failed leaves a part of a file, or none.
 */
inline bool isWholeFile(int downloadStatus) {
    return downloadStatus == -1 || downloadStatus == PODCAST_DOWNLOAD_COMPLETE;
}

/** The indexes of the episodes of `tab`, in their order. `onDevice` has one entry for each episode. */
inline std::vector<int> filterEpisodes(const std::vector<bool>& onDevice, EpisodeTab tab) {
    std::vector<int> shown;
    for (int index = 0; index < static_cast<int>(onDevice.size()); index++) {
        const bool here = onDevice[static_cast<size_t>(index)];
        if (tab == EpisodeTab::All || here == (tab == EpisodeTab::OnDevice)) shown.push_back(index);
    }
    return shown;
}

/**
 * Finds the episodes that have a file, among `episodes` episodes of a show whose directory holds
 * `files` files. `getFile` returns the path of the file of an episode, or an empty text when it is
 * not on the card. It reads the episodes from the card, thus the search stops as soon as each file
 * has its episode: at once for a directory with no file.
 */
inline std::vector<bool> findEpisodeFiles(int episodes, int files, const std::function<std::string(int)>& getFile) {
    std::vector<bool> found(static_cast<size_t>(episodes > 0 ? episodes : 0), false);
    // Two episodes of one title share one file, which counts one time
    std::set<std::string> matched;
    for (int index = 0; index < episodes && static_cast<int>(matched.size()) < files; index++) {
        const std::string path = getFile(index);
        if (path.empty()) continue;
        found[static_cast<size_t>(index)] = true;
        matched.insert(path);
    }
    return found;
}

/**
 * Tells for each episode of the subscription at `feedIndex` whether it is on the device. The result
 * is kept: a call reads the episodes again only when the files of the show, its downloads or the
 * feed changed since the last one. Else it lists the directory of the show.
 */
std::vector<bool> getEpisodesOnDevice(int feedIndex);

#endif
