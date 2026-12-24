#ifndef MANOTETE_GAME_UI_NEW_GAME_HOST_FORM_H
#define MANOTETE_GAME_UI_NEW_GAME_HOST_FORM_H

#include <cstddef>
#include <memory>
#include <string>
#include <string_view>

#include "manotete/engine/ui/frame.h"
#include "manotete/game/core/game.h"
#include "manotete/game/ui/new_game_online.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {
/// The three texts of one voice row, kept together so a call site cannot mix a
/// row's label with its button captions.
struct voice_row_texts {
    std::string_view label;
    std::string_view online;
    std::string_view config;
};

/// The widget ids of one voice row, bundled for the same reason as its texts.
struct voice_row_widgets {
    engine::ui::widget_id main_id;
    engine::ui::widget_id online_id;
    engine::ui::widget_id config_id;
};

/// The checkbox states of one voice row; bundled because five adjacent bools
/// would pass silently in the wrong order.
struct voice_row_flags {
    bool checked = false;
    bool online_checked = false;
    bool online_enabled = false;
    bool config_enabled = false;
    bool primary_enabled = false;
};

class new_game_host_form {
  public:
    new_game_host_form();
    ~new_game_host_form();
    new_game_host_form(const new_game_host_form &) = delete;
    new_game_host_form &operator=(const new_game_host_form &) = delete;
    new_game_host_form(new_game_host_form &&) = delete;
    new_game_host_form &operator=(new_game_host_form &&) = delete;

    /// Copies the lobby's stored host settings into the form's text fields.
    /// @param game Game whose lobby settings are read.
    /// @param state Form text fields to fill.
    /// @throws std::bad_alloc when a text field grows.
    static void sync_form(core::game &game, new_game_state &state);

    /// Commits the form's text fields back to the lobby's host settings.
    /// @param game Game whose lobby settings are written.
    /// @param state Form text fields to read.
    static void store_form(core::game &game, new_game_state &state);

    /// Draws the scrollable host settings panel.
    /// @param frame Frame that owns the scroll area and widgets.
    /// @param game Game whose lobby settings and voice switches are used.
    /// @param state New-game state shared with the online config dialogs.
    /// @param panel Box the form occupies.
    /// @param rows Checked states of the three online voice rows.
    /// @throws std::bad_alloc when a container grows.
    static void draw(engine::ui::frame &frame, core::game &game,
                     new_game_state &state, const engine::ui::rect &panel,
                     const voice_row_state &rows);

  private:
    static void draw_text_row(engine::ui::frame &frame,
                              const engine::ui::rect &area, float top,
                              std::string_view label_text,
                              engine::ui::widget_id id, std::string &value,
                              std::size_t max_length, bool masked,
                              engine::ui::text_charset charset);

    static void draw_voice_row(engine::ui::frame &frame, core::game &game,
                               new_game_state &state,
                               online_config_dialog dialog,
                               const voice_row_flags &flags, float main_x,
                               const voice_row_texts &texts,
                               const voice_row_widgets &widgets,
                               const engine::ui::rect &area, float top);

    static void draw_host_voice_rows(engine::ui::frame &frame, core::game &game,
                                     new_game_state &state,
                                     const voice_row_state &rows,
                                     const engine::ui::rect &inner, float top,
                                     float main_x);

    static void draw_host_roles_row(engine::ui::frame &frame, core::game &game,
                                    new_game_state &state,
                                    const engine::ui::rect &inner, float top,
                                    float label_width);

    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_NEW_GAME_HOST_FORM_H
