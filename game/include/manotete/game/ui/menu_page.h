#ifndef MANOTETE_GAME_UI_MENU_PAGE_H
#define MANOTETE_GAME_UI_MENU_PAGE_H

#include <span>
#include <string_view>

#include "manotete/engine/gpu/renderer_types.h"
#include "manotete/engine/ui/types.h"

namespace manotete::game::core {
class game;
} // namespace manotete::game::core

namespace manotete::game::ui {
/// The main menu's two button columns and the repository link under them: each
/// row runs its own navigation action, and every column hangs from the frame's
/// own height rather than a reference layout.
class menu_page {
  public:
    /// One row of a menu column: its widget id, its localized label key and the
    /// navigation action a press runs.
    struct menu_entry {
        std::string_view id;
        std::string_view key;
        void (*action)(core::game &);
    };

    /// Where the version badge sits: the last dp row above the bottom margin,
    /// from which both button columns and the repository link hang. Shared
    /// because the page lays the columns out and the columns measure their own
    /// bottom against the same badge.
    static constexpr float column_margin = 20.0F;

    static constexpr float version_height = 19.0F;

    /// The top of the version badge for a frame `height` dp tall, from which
    /// both columns and the repository link hang.
    /// @param height Height in logical pixels.
    /// @return Computed value in the units of the surrounding layout.
    static float version_top(float height);

    /// Entering Settings saves the current settings before leaving the menu.
    static void enter_settings(core::game &game);

    static void enter_about(core::game &game);

    static void enter_new_game(core::game &game);

    static void enter_join_game(core::game &game);

    static void quit_game(core::game &game);

    static void enter_character_editor(core::game &game);

    static void enter_map_editor(core::game &game);

    static void enter_script_editor(core::game &game);

    static void enter_recordings(core::game &game);

    /// Draws one button column, scrolling it when the frame is too short.
    /// @param game Game services supplying state, settings and engine handles.
    /// @param id Widget identifier carrying pressed state across frames.
    /// @param view Read-only view state consulted for this frame.
    /// @param rows Row rectangles or documents laid out by the call.
    static void draw_column(core::game &game, engine::ui::widget_id id,
                            const engine::ui::rect &view,
                            std::span<const menu_entry> rows);

    /// Draws the repository icon and the version badge beside it; a press opens
    /// the project page.
    /// @param game Game services supplying state, settings and engine handles.
    /// @param version Version string shown beside the icon.
    /// @param style Text style the version is measured with.
    /// @throws std::bad_alloc when logging fails to allocate.
    static void draw_repository_link(core::game &game, std::string_view version,
                                     const engine::ui::text_style &style);

  private:
    static engine::gpu::texture_id repository_icon(core::game &game);
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_MENU_PAGE_H
