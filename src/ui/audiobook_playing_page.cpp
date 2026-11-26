#include "ui/audiobook_playing_page.hpp"

#include <algorithm>
#include <cctype>
#include <optional>
#include <string>

#include "audiobook/session.hpp"
#include "input/input_state.hpp"
#include "module_common.h"
#include "player.h"
#include "toast.h"
#include "ui/audiobook_chapters_page.hpp"
#include "ui/music_player_layout.hpp"
#include "ui/view/art_fade_view.hpp"
#include "ui/view/box_view.hpp"
#include "ui/view/chip_view.hpp"
#include "ui/view/progress_bar_view.hpp"
#include "ui/view/screen_view.hpp"
#include "ui/view/text_view.hpp"
#include "ui_fonts.h"
#include "ui_theme.h"
#include "ui_utils.h"

// The NextUI headers declare C functions and have no guard of their own
extern "C" {
#include "defines.h"
#include "api.h"
}

using namespace input;
using audiobook::Book;
using audiobook::Chapter;
using audiobook::Library;
using audiobook::Session;

namespace {

constexpr const char* kLeftHints[]   = {"START", "CONTROLS", nullptr};
constexpr const char* kPlayingHints[] = {"X", "CHAPTERS", "A", "PAUSE", nullptr};
constexpr const char* kPausedHints[]  = {"X", "CHAPTERS", "A", "PLAY", nullptr};

constexpr int kSkipBackMs    = 10000;
constexpr int kSkipForwardMs = 30000;

constexpr ButtonRequest kButtonRequests[] = {
    request::Repeat{Button::DpadLeft},
    request::Repeat{Button::DpadRight},
};

/** Returns true for a button that the screen-off states keep: the power, the volume, START. */
bool isSystemButton(Button button) {
    return button == Button::Power || button == Button::PowerOff || button == Button::Plus ||
           button == Button::Minus || button == Button::Menu || button == Button::Start;
}

/** Returns the button of a pressed raw event, or nothing. */
std::optional<Button> getPressedButton(const RawEvent& event) {
    if (const auto* pressed = std::get_if<event::ButtonPressed>(&event.kind)) return pressed->button;
    return std::nullopt;
}

/** The texts that the screen shows of the session, read once a frame. */
struct PlayingState {
    std::string counter;
    std::string author;
    std::string chapterTitle;
    std::string bookTitle;
    std::string elapsed;
    std::string remaining;
    /** The chip of the sleep timer, or an empty text when no timer runs */
    std::string sleep;
    /** The chip of the place in the whole book, or an empty text when the book has no known length */
    std::string bookProgress;
    int percent = 0;
};

/** Returns the text of `text` in capitals, as the chips of the other players are. */
std::string toUpper(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(),
                   [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    return text;
}

PlayingState readState(const Session& session) {
    PlayingState state;
    const Book* book       = session.getBook();
    const Chapter* chapter = session.getChapter();
    state.author           = book && !book->author.empty() ? book->author : "Unknown author";
    state.chapterTitle     = chapter ? chapter->title : "";
    state.bookTitle        = book ? book->title : "";
    state.counter          = "CH. " + std::to_string(session.getChapterIndex() + 1) + " / " +
                    std::to_string(session.getChapters().size());

    const int duration = session.getChapterDurationMs();
    const int position = std::min(session.getChapterPositionMs(), duration > 0 ? duration : INT32_MAX);
    state.percent      = duration > 0 ? static_cast<int>(static_cast<int64_t>(position) * 100 / duration) : 0;
    state.elapsed      = formatPlayerTime(position);
    state.remaining    = formatRemainingTime(position, duration);

    const std::string sleep = session.getSleepLabel();
    if (!sleep.empty()) state.sleep = toUpper("Sleep " + sleep);
    if (book && book->totalDurationMs > 0) {
        const int64_t bookPosition = std::min(session.getBookPositionMs(), book->totalDurationMs);
        state.bookProgress = std::to_string(bookPosition * 100 / book->totalDurationMs) + "% OF BOOK";
    }
    return state;
}

// The screen goes dark, thus the hint is white on black whatever the theme, as the hint of the
// legacy screens is
//noinspection HardcodedColor
const SDL_Color kHintTextColor = {255, 255, 255, 255};
//noinspection HardcodedColor
const SDL_Color kHintBackground = {0, 0, 0, 255};

/** The black screen of the screen-off hint, with the way to wake it in its middle. */
class ScreenOffView final : public UiLayout {
public:
    ScreenOffView() {
        message.setText("Press SELECT + A to wake screen");
        message.setColor(kHintTextColor);
    }

    /** Pass false to show the black screen with no message, as the screen goes dark. */
    void setMessageVisible(bool visible) { message.setVisible(visible); }

    void layout(UiLayoutContext& context) override {
        const UiSize size = context.getMaxSize();
        context.layoutChild(background, context.getMaxRect());
        const int textH = TTF_FontHeight(Fonts_getMedium());
        layoutCentered(context, message, (size.h - textH) / 2, textH);
    }

private:
    BoxView background{kHintBackground};
    TextView message{Fonts_getMedium(), true};
};

class AudiobookPlayingPageImpl final : public UiPageImpl<AudiobookPlayingPage> {
public:
    AudiobookPlayingPageImpl()
        : UiPageImpl(PageKind::FullScreen),
          counterView(Fonts_getSmall(), true),
          authorView(Fonts_getMedium(), true),
          titleView(Fonts_getHeading(), false),
          bookView(Fonts_getMedium(), true),
          elapsedView(Fonts_getSmall(), false),
          remainingView(Fonts_getSmall(), false) {
        counterView.setColor(Theme_getColor(THEME_ROLE_SECONDARY, false));
        authorView.setColor(Theme_getColor(THEME_ROLE_SECONDARY, false));
        titleView.setColor(Theme_getColor(THEME_ROLE_PRIMARY, false));
        bookView.setColor(Theme_getColor(THEME_ROLE_SECONDARY, false));
        elapsedView.setColor(Theme_getColor(THEME_ROLE_PRIMARY, false));
        remainingView.setColor(Theme_getColor(THEME_ROLE_SECONDARY, false));
        typeChip.setText("AUDIOBOOK");
        typeChip.setOutline();
        // The tile of a book with no cover carries the open book of the source
        artView.setSource(THEME_SOURCE_AUDIOBOOK);
        artView.setGlyph(ArtGlyph::Book);
    }

    ~AudiobookPlayingPageImpl() override { SDL_FreeSurface(cover); }

    std::span<const ButtonRequest> getButtonRequests() const override { return kButtonRequests; }

    HelpId getHelpId() const override { return HELP_AUDIOBOOK_PLAYING; }
    ThemeSource getSource() const override { return THEME_SOURCE_AUDIOBOOK; }

    void onEnter() override {
        Session& session = Session::getInstance();
        if (!session.isOpen()) {
            close();
            return;
        }
        if (session.isSeeking()) seekToast = Toast_showScreenBound("Resuming...", TOAST_DURATION_FOREVER);
        ModuleCommon_resetScreenOffHint();
        ModuleCommon_recordInputTime();
        refresh();
    }

    void onExit() override {
        Toast_dismiss(seekToast);
        // The next screen has its light and its keys
        if (screenOff) PLAT_enableBacklight(1);
        ModuleCommon_resetScreenOffHint();
    }

    void resume() override {
        ModuleCommon_recordInputTime();
        refresh();
    }

    void layout(UiLayoutContext& context) override {
        if (screenOff || ModuleCommon_isScreenOffHintActive()) {
            screenOffView.setMessageVisible(!screenOff);
            context.layoutChild(screenOffView, context.getMaxRect());
            return;
        }
        const UiSize size       = context.getMaxSize();
        const PlayerRects rects = layoutPlayer(size.w, size.h, SCALE1(PADDING), SCALE1(BUTTON_PADDING),
                                               SCALE1(PILL_SIZE), SCALE1(PILL_SIZE) / 2, artView.hasArt());
        context.layoutChild(artView, rects.art);
        // The status pill and the button hints sit over the art
        context.layoutChild(screen, context.getMaxRect());
        layoutTopRow(context, rects);
        layoutTextColumn(context, rects);
        layoutProgress(context, rects);
    }

    void onTick() override {
        Session& session = Session::getInstance();
        if (ModuleCommon_isScreenOffHintActive() && ModuleCommon_processScreenOffHintTimeout()) {
            // The hint goes, and the light with it
            screenOff = true;
        }
        if (!session.isOpen()) {
            // A sleep timer that ends the book in the dark leaves the screen dark: the device goes
            // to sleep, and the next press closes the page
            if (screenOff || ModuleCommon_isScreenOffHintActive()) return;
            showEnd(session.takeEndReason());
            close();
            return;
        }
        if (seekToast != TOAST_TOKEN_NONE && !session.isSeeking()) {
            Toast_dismiss(seekToast);
            seekToast = TOAST_TOKEN_NONE;
        }
        if (screenOff || ModuleCommon_isScreenOffHintActive()) return;

        // A screen that keeps its content locks its keys in place of the hint
        if (!session.isPaused()) ModuleCommon_checkAutoScreenOffTimeout();
        refresh();
    }

    bool onRawEvent(const RawEvent& event) override {
        const std::optional<Button> pressed = getPressedButton(event);
        const bool system = pressed && isSystemButton(*pressed);
        if (screenOff || ModuleCommon_isScreenOffHintActive()) {
            if (!isButtonEvent(event) || system) return false;
            if (!pressed) return true;
            if (!Session::getInstance().isOpen()) {
                // The book ended in the dark. The press lights the screen and leaves the page.
                if (screenOff) PLAT_enableBacklight(1);
                screenOff = false;
                ModuleCommon_resetScreenOffHint();
                ModuleCommon_recordInputTime();
                showEnd(Session::getInstance().takeEndReason());
                close();
            } else if (screenOff) {
                // A press lights the screen with the hint, as the legacy screens do
                screenOff = false;
                PLAT_enableBacklight(1);
                ModuleCommon_startScreenOffHint();
            } else if (PAD_isPressed(BTN_SELECT) && PAD_isPressed(BTN_A)) {
                ModuleCommon_resetScreenOffHint();
                ModuleCommon_recordInputTime();
                refresh();
            } else {
                // Any other press restarts the countdown of the hint
                ModuleCommon_startScreenOffHint();
            }
            return true;
        }
        if (pressed) ModuleCommon_recordInputTime();
        // The frame loop opens the lock of a screen that keeps its content at SELECT + A
        return InputState::getInstance().isKeyLocked() && isButtonEvent(event) && !system;
    }

    bool onButtonEvent(const ButtonEvent& event) override {
        Session& session = Session::getInstance();
        if (event.isSingleButton(Button::A)) {
            session.togglePause();
        } else if (event.isSingleButton(Button::B)) {
            leave();
        } else if (event.isSingleButton(Button::X)) {
            openChapters();
        } else if (event.isSingleButton(Button::Y)) {
            Toast_show(session.cycleSleepTimer().c_str(), TOAST_DURATION);
        } else if (event.isSingleButton(Button::DpadLeft)) {
            session.skip(-kSkipBackMs);
        } else if (event.isSingleButton(Button::DpadRight)) {
            session.skip(kSkipForwardMs);
        } else if (event.isSingleButton(Button::DpadUp) || event.isSingleButton(Button::L1)) {
            stepChapter(-1);
        } else if (event.isSingleButton(Button::DpadDown) || event.isSingleButton(Button::R1)) {
            stepChapter(1);
        } else if (event.isSingleButton(Button::Select)) {
            ModuleCommon_startScreenOffHint();
        } else {
            return false;
        }
        refresh();
        return true;
    }

private:
    /** Reads the session, and shows it. */
    void refresh() {
        Session& session = Session::getInstance();
        if (!session.isOpen()) return;
        showState(readState(session));

        // The art of a chapter comes with the load of its file
        SDL_Surface* art        = Player_getAlbumArt();
        const char* file        = Player_getCurrentFile();
        const std::string shown = file ? file : "";
        if (art != shownArt || shown != shownFile) {
            showCover(art);
            shownArt  = art;
            shownFile = shown;
        }

        const bool paused = session.isPaused();
        if (!hintsSet || paused != hintsPaused) {
            screen.getButtonHintsView().setHints(kLeftHints, paused ? kPausedHints : kPlayingHints);
            hintsSet    = true;
            hintsPaused = paused;
        }
    }

    /** Shows `state`, and sends a new chapter title back to its start. */
    void showState(const PlayingState& state) {
        counterView.setText(state.counter);
        authorView.setText(state.author);
        bookView.setText(state.bookTitle);
        elapsedView.setText(state.elapsed);
        remainingView.setText(state.remaining);
        bar.setPercent(state.percent);
        showSleep = !state.sleep.empty();
        if (showSleep) sleepChip.setText(state.sleep);
        showBookProgress = !state.bookProgress.empty();
        if (showBookProgress) bookProgressChip.setText(state.bookProgress);
        if (titleView.setText(state.chapterTitle)) {
            // A new chapter title waits at its start before it scrolls
            titleView.stopScrolling();
            titleView.resetScrolling();
            getScheduler().cancelTask(titleScrollTask);
            titleScrollTask = getScheduler().postDelayed([this] { titleView.startScrolling(); }, SCROLL_START_DELAY);
        }
    }

    /** Shows the cover of the file that plays, or the generated tile for none. The player owns `art`, thus the page keeps a copy. */
    void showCover(SDL_Surface* art) {
        SDL_Surface* copy = art ? SDL_ConvertSurfaceFormat(art, SDL_PIXELFORMAT_ARGB8888, 0) : nullptr;
        // The view stops reading the old copy before it is freed
        artView.setArt(copy);
        // The preview of the book shows this cover from now on
        if (copy) {
            const Book* book = Library::getInstance().findBook(Session::getInstance().getKey());
            if (book) Library::saveCover(*book, copy);
        }
        SDL_FreeSurface(cover);
        cover = copy;
    }

    void layoutTopRow(UiLayoutContext& context, const PlayerRects& rects) {
        UiLayoutContext measuring = context.createMeasuringContext();
        const UiSize chipSize     = measuring.layoutChild(typeChip, rects.topRow).getSize();
        context.layoutChild(typeChip, SDL_Rect{rects.topRow.x, rects.topRow.y + (rects.topRow.h - chipSize.h) / 2,
                                               chipSize.w, chipSize.h});
        // The counter stays on one line, at its own width, whatever the length of the chip
        const UiSize counterSize = measuring.layoutChild(counterView, SDL_Rect{0, 0, rects.topRow.w * 2, rects.topRow.h}).getSize();
        context.layoutChild(counterView, SDL_Rect{rects.topRow.x + chipSize.w + SCALE1(10),
                                                  rects.topRow.y + (rects.topRow.h - counterSize.h) / 2, counterSize.w,
                                                  counterSize.h});
    }

    /** Stacks the author, the chapter, the book, and the chips of the sleep timer and of the place in the book. */
    void layoutTextColumn(UiLayoutContext& context, const PlayerRects& rects) {
        const SDL_Rect column     = rects.textColumn;
        UiLayoutContext measuring = context.createMeasuringContext();
        const int gap             = SCALE1(6);
        int y                     = column.y;
        for (UiView* textView : {static_cast<UiView*>(&authorView), static_cast<UiView*>(&titleView), static_cast<UiView*>(&bookView)}) {
            const UiSize size = measuring.layoutChild(*textView, SDL_Rect{0, 0, column.w, column.h}).getSize();
            context.layoutChild(*textView, SDL_Rect{column.x, y, column.w, size.h});
            y += size.h + gap;
        }
        int x = column.x;
        for (const auto& [shown, chip] : {std::pair<bool, ChipView*>{showSleep, &sleepChip},
                                          std::pair<bool, ChipView*>{showBookProgress, &bookProgressChip}}) {
            if (!shown) continue;
            const UiSize size = measuring.layoutChild(*chip, SDL_Rect{0, 0, column.w, column.h}).getSize();
            if (x + size.w > column.x + column.w) break;
            context.layoutChild(*chip, SDL_Rect{x, y + gap, size.w, size.h});
            x += size.w + SCALE1(8);
        }
    }

    void layoutProgress(UiLayoutContext& context, const PlayerRects& rects) {
        const SDL_Rect row         = rects.progressRow;
        UiLayoutContext measuring  = context.createMeasuringContext();
        const UiSize elapsedSize   = measuring.layoutChild(elapsedView, row).getSize();
        const UiSize remainingSize = measuring.layoutChild(remainingView, row).getSize();
        // The bar sits between the two times, and its ends do not move while the times change
        const int timeWidth = std::max(elapsedSize.w, remainingSize.w);
        const int gap       = SCALE1(10);
        const int barHeight = SCALE1(5);
        const int y         = row.y + (row.h - elapsedSize.h) / 2;
        context.layoutChild(elapsedView, SDL_Rect{row.x, y, timeWidth, elapsedSize.h});
        context.layoutChild(remainingView, SDL_Rect{row.x + row.w - remainingSize.w, y, remainingSize.w, remainingSize.h});
        context.layoutChild(bar, SDL_Rect{row.x + timeWidth + gap, row.y + (row.h - barHeight) / 2,
                                          row.w - 2 * timeWidth - 2 * gap, barHeight});
    }

    /** B: a book that plays goes on in the background. A paused book stops, and keeps its place. */
    void leave() {
        Session& session = Session::getInstance();
        if (session.isPaused() || session.isSeeking()) session.close();
        else session.saveNow();
        close();
    }

    void stepChapter(int step) {
        Session& session = Session::getInstance();
        const int target = session.getChapterIndex() + step;
        if (target < 0 || target >= static_cast<int>(session.getChapters().size())) return;
        if (!session.playChapter(target)) Toast_show("Failed to play", TOAST_DURATION);
    }

    void openChapters() {
        getNavigator().openForResult(AudiobookChaptersPage{}, [](const std::optional<int>& chapter) {
            if (!chapter) return;
            if (!Session::getInstance().playChapter(*chapter)) Toast_show("Failed to play", TOAST_DURATION);
        });
    }

    /** The toast of a session that ended by itself. */
    static void showEnd(Session::EndReason reason) {
        switch (reason) {
            case Session::EndReason::Finished:   Toast_show("Finished", TOAST_DURATION); break;
            case Session::EndReason::SleepTimer: Toast_show("Sleep timer: stopped", TOAST_DURATION); break;
            case Session::EndReason::None:       break;
        }
    }

    ArtFadeView artView;
    ScreenView screen{Fonts_getLarge()};
    ChipView typeChip;
    TextView counterView;
    TextView authorView;
    TextView titleView;
    TextView bookView;
    ChipView sleepChip;
    ChipView bookProgressChip;
    TextView elapsedView;
    TextView remainingView;
    ProgressTrackView bar;
    bool showSleep         = false;
    bool showBookProgress  = false;
    /** The copy of the cover that the art view shows */
    SDL_Surface* cover     = nullptr;
    ScreenOffView screenOffView;
    ToastToken seekToast   = TOAST_TOKEN_NONE;
    TaskId titleScrollTask = 0;
    /** The backlight is off after the hint */
    bool screenOff         = false;
    SDL_Surface* shownArt  = nullptr;
    std::string shownFile;
    bool hintsSet    = false;
    bool hintsPaused = false;
};

}  // namespace

std::unique_ptr<UiPageImplBase> AudiobookPlayingPage::createPageImpl() const {
    return std::make_unique<AudiobookPlayingPageImpl>();
}
