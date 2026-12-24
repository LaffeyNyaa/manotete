#ifndef MANOTETE_GAME_UI_PLAY_HISTORY_VIEW_H
#define MANOTETE_GAME_UI_PLAY_HISTORY_VIEW_H

#include "manotete/game/ui/play_view.h"

namespace manotete::game::ui {
class play_history_view {
  public:
    play_history_view();
    ~play_history_view();
    play_history_view(const play_history_view &) = delete;
    play_history_view &operator=(const play_history_view &) = delete;
    play_history_view(play_history_view &&) = delete;
    play_history_view &operator=(play_history_view &&) = delete;

    void hide();

    history_layout_view &history_layout();
    [[nodiscard]] const history_layout_view &history_layout() const;
    std::uint32_t &history_voice_utterance();
    [[nodiscard]] const std::uint32_t &history_voice_utterance() const;
    fade &history();
    [[nodiscard]] const fade &history() const;
    bool &history_open();
    [[nodiscard]] const bool &history_open() const;

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_PLAY_HISTORY_VIEW_H
