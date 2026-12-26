#ifndef MANOTETE_GAME_UI_SETTINGS_PAGE_H
#define MANOTETE_GAME_UI_SETTINGS_PAGE_H

#include "manotete/engine/ui/types.h"
#include "manotete/game/ui/panel_block.h"
#include "manotete/game/ui/settings_page_internal_types.h"

namespace manotete::engine::ui {
class frame;
} // namespace manotete::engine::ui

namespace manotete::game::core {
class game;
}

namespace manotete::game::ui {
struct settings_state;

namespace detail {
/// The settings page's tab strip and its video, audio and game tabs, plus the
/// cached dropdown labels the two dropdowns read every frame.
class settings_page {
  public:
    /// Whether the tab fade has settled, so the page may take input.
    /// @param state Read-only state consulted for this frame.
    static bool settled(const settings_state &state);

    /// Draws the tab strip, the scrolling page body and the visible tab.
    /// @param game Game whose settings and screens are read and written.
    /// @param state Mutable settings state updated during the call.
    /// @param settled Whether the tab fade has settled this frame.
    /// @throws std::bad_alloc when a label cache or container grows.
    static void draw(core::game &game, settings_state &state, bool settled);

  private:
    /// Holds the cached labels because both dropdowns read them on every frame.
    class dropdown_label_cache {
      public:
        static dropdown_label_cache &instance();

        const localized_labels &labels();

      private:
        localized_labels cache;
    };

    static void draw_tabs(core::game &game, settings_state &state,
                          bool enabled);

    static void draw_video(core::game &game, settings_state &state,
                           const engine::ui::rect &content,
                           panel_block &panels);

    static void draw_audio(core::game &game, const engine::ui::rect &content);

    static void draw_game(core::game &game, settings_state &state,
                          const engine::ui::rect &content, panel_block &panels);

    static void advance_tab_fade(engine::ui::frame &frame,
                                 settings_state &state);
};
} // namespace detail
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_SETTINGS_PAGE_H
