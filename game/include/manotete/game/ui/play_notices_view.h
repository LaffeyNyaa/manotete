#ifndef MANOTETE_GAME_UI_PLAY_NOTICES_VIEW_H
#define MANOTETE_GAME_UI_PLAY_NOTICES_VIEW_H
#include <vector>

#include "manotete/game/ui/play_view.h"

namespace manotete::game::ui {
class play_notices_view {
  public:
    play_notices_view();
    ~play_notices_view();
    play_notices_view(const play_notices_view &) = delete;
    play_notices_view &operator=(const play_notices_view &) = delete;
    play_notices_view(play_notices_view &&) = delete;
    play_notices_view &operator=(play_notices_view &&) = delete;

    void refresh_notices(core::game &game);

    std::uint64_t &notice_cursor();
    [[nodiscard]] const std::uint64_t &notice_cursor() const;
    std::vector<play_notice> &notices();
    [[nodiscard]] const std::vector<play_notice> &notices() const;

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_PLAY_NOTICES_VIEW_H
