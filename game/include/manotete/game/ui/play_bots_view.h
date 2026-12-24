#ifndef MANOTETE_GAME_UI_PLAY_BOTS_VIEW_H
#define MANOTETE_GAME_UI_PLAY_BOTS_VIEW_H
#include <unordered_map>

#include "manotete/game/ui/play_shared.h"
#include "manotete/game/ui/play_view.h"

namespace manotete::game::ui {
class play_bots_view {
  public:
    play_bots_view();
    ~play_bots_view();
    play_bots_view(const play_bots_view &) = delete;
    play_bots_view &operator=(const play_bots_view &) = delete;
    play_bots_view(play_bots_view &&) = delete;
    play_bots_view &operator=(play_bots_view &&) = delete;

    void advance_entry_ages(float dt);

    void merge_bot_lines(net::session &session_data, std::uint32_t player_id,
                         bool ready);

    void prune_bot_views(net::session &session_data, bool ready);
    net::bot_info *select_bot(net::session &session_data);
    void load_newest_page(play::room_driver *driver, net::bot_info *bot);

    std::unordered_map<std::uint32_t, bot_window_view> &bots_views();

    [[nodiscard]] const std::unordered_map<std::uint32_t, bot_window_view> &
    bots_views() const;

    std::uint32_t &bots_selected();
    [[nodiscard]] const std::uint32_t &bots_selected() const;
    net::bot_add_reason &bots_denial();
    [[nodiscard]] const net::bot_add_reason &bots_denial() const;
    bool &bots_add_pending();
    [[nodiscard]] const bool &bots_add_pending() const;

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_PLAY_BOTS_VIEW_H
