// The pure helpers of the podcast pages that know what is on the device.
#include <string>
#include <vector>

#include "test.h"
#include "ui/podcast_on_device.hpp"

namespace {

/** Gives the files of `files`, one for each episode, and counts the episodes that were read. */
std::vector<bool> find(const std::vector<std::string>& files, int count, int& read) {
    read = 0;
    return findEpisodeFiles(static_cast<int>(files.size()), count, [&](int index) {
        read++;
        return files[static_cast<size_t>(index)];
    });
}

TEST(opening_tab_follows_the_network) {
    CHECK(getOpeningTab(true) == EpisodeTab::All);
    CHECK(getOpeningTab(false) == EpisodeTab::OnDevice);
}

TEST(tabs_wrap_both_ways) {
    CHECK(stepEpisodeTab(EpisodeTab::All, 1) == EpisodeTab::OnDevice);
    CHECK(stepEpisodeTab(EpisodeTab::OnDevice, 1) == EpisodeTab::Online);
    CHECK(stepEpisodeTab(EpisodeTab::Online, 1) == EpisodeTab::All);
    CHECK(stepEpisodeTab(EpisodeTab::All, -1) == EpisodeTab::Online);
    CHECK(stepEpisodeTab(EpisodeTab::Online, -1) == EpisodeTab::OnDevice);
}

TEST(a_download_in_the_queue_has_no_whole_file) {
    CHECK(isWholeFile(-1));
    CHECK(isWholeFile(PODCAST_DOWNLOAD_COMPLETE));
    CHECK(!isWholeFile(PODCAST_DOWNLOAD_PENDING));
    CHECK(!isWholeFile(PODCAST_DOWNLOAD_DOWNLOADING));
    CHECK(!isWholeFile(PODCAST_DOWNLOAD_FAILED));
}

TEST(each_tab_keeps_the_order_of_its_episodes) {
    const std::vector<bool> onDevice = {false, true, false, true};
    CHECK(filterEpisodes(onDevice, EpisodeTab::All) == (std::vector<int>{0, 1, 2, 3}));
    CHECK(filterEpisodes(onDevice, EpisodeTab::OnDevice) == (std::vector<int>{1, 3}));
    CHECK(filterEpisodes(onDevice, EpisodeTab::Online) == (std::vector<int>{0, 2}));
}

TEST(an_empty_tab_has_no_episode) {
    CHECK(filterEpisodes({false, false}, EpisodeTab::OnDevice).empty());
    CHECK(filterEpisodes({true}, EpisodeTab::Online).empty());
    CHECK(filterEpisodes({}, EpisodeTab::All).empty());
}

TEST(a_show_with_no_file_reads_no_episode) {
    int read = 0;
    CHECK(find({"", "", ""}, 0, read) == (std::vector<bool>{false, false, false}));
    CHECK_EQ_INT(read, 0);
}

TEST(the_search_stops_when_each_file_has_its_episode) {
    int read = 0;
    CHECK(find({"", "b", "", "d", "", ""}, 2, read) == (std::vector<bool>{false, true, false, true, false, false}));
    CHECK_EQ_INT(read, 4);
}

TEST(a_file_of_no_episode_reads_all_of_them) {
    int read = 0;
    CHECK(find({"a", "", ""}, 2, read) == (std::vector<bool>{true, false, false}));
    CHECK_EQ_INT(read, 3);
}

TEST(two_episodes_of_one_file_do_not_end_the_search) {
    int read = 0;
    CHECK(find({"a", "a", "b"}, 2, read) == (std::vector<bool>{true, true, true}));
}

TEST(a_feed_with_no_episode_finds_nothing) {
    int read = 0;
    CHECK(find({}, 3, read).empty());
}

}  // namespace

int main() {
    RUN(opening_tab_follows_the_network);
    RUN(tabs_wrap_both_ways);
    RUN(a_download_in_the_queue_has_no_whole_file);
    RUN(each_tab_keeps_the_order_of_its_episodes);
    RUN(an_empty_tab_has_no_episode);
    RUN(a_show_with_no_file_reads_no_episode);
    RUN(the_search_stops_when_each_file_has_its_episode);
    RUN(a_file_of_no_episode_reads_all_of_them);
    RUN(two_episodes_of_one_file_do_not_end_the_search);
    RUN(a_feed_with_no_episode_finds_nothing);
    return test_summary();
}
