#ifndef MANOTETE_GAME_UI_PLAY_TIMELINE_CAPTION_H
#define MANOTETE_GAME_UI_PLAY_TIMELINE_CAPTION_H

#include <memory>
#include <string>

namespace manotete::game::ui {
/// The replay clock's formatted caption: it moves one integer step per second
/// at most, so the line waits behind the two integers and the language it
/// renders instead of being composed every frame the timeline stays up.
class play_timeline_caption {
  public:
    /// The two clock readings the timeline caption renders. Bundled so the
    /// seconds can never land in the duration's slot.
    struct timeline_marks {
        double position = 0.0;
        double duration = 0.0;
    };

    play_timeline_caption();
    ~play_timeline_caption();

    play_timeline_caption(const play_timeline_caption &) = delete;
    play_timeline_caption &operator=(const play_timeline_caption &) = delete;
    play_timeline_caption(play_timeline_caption &&) = delete;
    play_timeline_caption &operator=(play_timeline_caption &&) = delete;

    /// The one caption the clock draws from, held for the life of the game so
    /// reopening a replay reuses the line it composed.
    /// @return The shared caption.
    static play_timeline_caption &instance();

    /// The clock line for these readings, composed in the current language and
    /// rebuilt only when a reading or the language changed.
    /// @param marks The position and duration to render, in seconds.
    /// @return The stored line, valid until the next call.
    /// @throws std::bad_alloc when composing a new line allocates.
    const std::string &text(timeline_marks marks);

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_PLAY_TIMELINE_CAPTION_H
