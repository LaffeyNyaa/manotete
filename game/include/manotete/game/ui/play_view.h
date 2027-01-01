#ifndef MANO_GAME_UI_PLAY_VIEW_H
#define MANO_GAME_UI_PLAY_VIEW_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/types.h"
#include "manotete/game/core/text_list_types.h"
#include "manotete/game/net/roles_types.h"
#include "manotete/game/play/room_types.h"
#include "manotete/game/ui/play_layout_types.h"
#include "manotete/game/ui/play_view_types.h"

typedef struct mano_game mano_game_t;
typedef struct mano_play_view mano_play_view_t;
typedef struct mano_play_driver mano_play_driver_t;
typedef struct mano_play_room_driver mano_play_room_driver_t;
typedef struct mano_bot_info mano_bot_info_t;

/// Creates the play screen view; the caller releases it with
/// `mano_play_view_destroy`.
mano_play_view_t *mano_play_view_create(void);

/// Releases `view` and every state block it owns; NULL is a no-op.
void mano_play_view_destroy(mano_play_view_t *view);

/// Borrows the view's state block for the play modules.
mano_play_view_state_t *mano_play_view_state(mano_play_view_t *view);

const mano_play_view_state_t *
mano_play_view_state_const(const mano_play_view_t *view);

/// Draws one frame of the play screen.
void mano_play_view_draw(mano_play_view_t *view, const mano_game_t *game);

/// Draws the black cover shown while a replay package is loading.
void mano_play_view_draw_play_loading(const mano_frame_t *frame);

/// Drops the return-to-menu confirmation without waiting for its fade.
void mano_play_view_close_return_menu_confirmation(const mano_game_t *game);

/// Advances the view's timers and animations by `dt` seconds.
void mano_play_view_update(mano_play_view_t *view, float dt);

/// Handles the topmost Escape/ Android Back layer.
bool mano_play_view_on_action(mano_play_view_t *view, const mano_game_t *game);

/// Drains room notices into the view's notice stack.
void mano_play_view_refresh_notices(mano_play_view_t *view,
                                    const mano_game_t *game);

/// Closes every option menu.
void mano_play_view_close_menus(mano_play_view_t *view);

/// Closes every switchable layer except modals; returns whether any was open.
bool mano_play_view_close_layers(mano_play_view_t *view,
                                 const mano_game_t *game);

/// Layer callbacks shared with the `game/play` layer table.
bool mano_play_view_layer_open(const mano_play_view_t *view, size_t index);

void mano_play_view_layer_close(mano_play_view_t *view, size_t index);
#define MANO_PLAY_VIEW_LAYER_COUNT 22U

/// Measures the chat row's optional switches and their widths.
mano_play_chat_row_measure_t
mano_play_view_measure_chat_row(mano_play_view_t *view, const mano_game_t *game,
                                const mano_frame_t *frame,
                                mano_play_chat_row_controls_t controls);

/// Draws the script details lines and returns the bottom edge used.
float mano_play_view_draw_script_details_lines(
    mano_play_view_t *view, const mano_frame_t *frame,
    const mano_play_script_entry_t *selected, const char *playing,
    size_t playing_size, mano_rect_t details, mano_play_details_lines_t lines);

/// Borrowed counts text of one script entry.
const char *mano_play_view_script_counts(mano_play_view_t *view,
                                         const mano_play_script_entry_t *entry,
                                         size_t *size);

const char *mano_play_view_self_expression_label(mano_play_view_t *view,
                                                 const mano_game_t *game,
                                                 size_t *size);

const char *mano_play_view_self_tone_label(mano_play_view_t *view,
                                           size_t *size);

const char *mano_play_view_send_label(mano_play_view_t *view,
                                      const mano_game_t *game, size_t *size);

/// Applies the pressed option row and closes the menu.
void mano_play_view_activate_option(mano_play_view_t *view,
                                    const mano_game_t *game,
                                    const mano_play_menu_option_row_t *row);

/// Advances the dialogue typewriter and scrolls the dialog box to keep the
/// newest character visible.
void mano_play_view_advance_dialog_type(mano_play_view_t *view,
                                        const mano_frame_t *frame,
                                        const mano_play_room_t *room,
                                        mano_widget_id_t scroll_id);

/// Captures the current option rows of `kind` while the menu opens.
void mano_play_view_capture_rows(mano_play_view_t *view,
                                 const mano_game_t *game,
                                 const mano_frame_t *frame,
                                 mano_play_menu_option_kind_t kind);

/// Freezes the outgoing stage for a scene transition.
void mano_play_view_capture_stage(mano_play_view_t *view,
                                  const mano_play_room_t *room, float opacity);

void mano_play_view_draw_add_footer(mano_play_view_t *view,
                                    const mano_frame_t *frame,
                                    mano_rect_t footer, float opacity,
                                    bool ready);

void mano_play_view_draw_admin(mano_play_view_t *view, mano_game_t *game,
                               mano_frame_t *frame, float opacity);

void mano_play_view_draw_admin_entries(
    mano_play_view_t *view, const mano_frame_t *frame,
    const mano_play_room_t *room, const mano_play_room_driver_t *driver,
    mano_rect_t body, mano_play_admin_column_metrics_t metrics);

void mano_play_view_draw_admin_layer(mano_play_view_t *view,
                                     const mano_game_t *game,
                                     const mano_frame_t *frame,
                                     mano_play_panel_flags_t flags);

void mano_play_view_draw_background(mano_play_view_t *view,
                                    const mano_game_t *game,
                                    const mano_frame_t *frame,
                                    const mano_play_room_t *room,
                                    bool has_scene, int scene);

void mano_play_view_draw_bots_add_window(mano_play_view_t *view,
                                         const mano_game_t *game,
                                         const mano_frame_t *frame, bool open);

void mano_play_view_draw_bots_buttons(mano_play_view_t *view,
                                      const mano_game_t *game,
                                      const mano_frame_t *frame,
                                      mano_rect_t list_box, float buttons_y,
                                      bool ready, float opacity,
                                      const mano_bot_info_t *bot);

void mano_play_view_draw_bots_footer(mano_play_view_t *view,
                                     const mano_frame_t *frame,
                                     const mano_bot_info_t *bot,
                                     mano_rect_t footer, float opacity,
                                     bool ready);

void mano_play_view_draw_bots_list(mano_play_view_t *view,
                                   const mano_game_t *game,
                                   const mano_frame_t *frame,
                                   mano_rect_t list_box, bool ready,
                                   float opacity);

void mano_play_view_draw_bots_window(mano_play_view_t *view,
                                     const mano_game_t *game,
                                     const mano_frame_t *frame, bool open);

void mano_play_view_draw_broadcast_modal(mano_play_view_t *view,
                                         const mano_game_t *game,
                                         const mano_frame_t *frame, bool open);

void mano_play_view_draw_characters(mano_play_view_t *view, mano_game_t *game,
                                    mano_frame_t *frame, float opacity);

void mano_play_view_draw_expression_button(mano_play_view_t *view,
                                           const mano_game_t *game,
                                           const mano_frame_t *frame,
                                           const mano_play_chat_row_t *row);

void mano_play_view_draw_history(mano_play_view_t *view, mano_game_t *game,
                                 mano_frame_t *frame, float opacity);

void mano_play_view_draw_items_backpack(mano_play_view_t *view,
                                        mano_game_t *game, mano_frame_t *frame,
                                        float opacity);

void mano_play_view_draw_items_give_window(mano_play_view_t *view,
                                           const mano_game_t *game,
                                           const mano_frame_t *frame,
                                           bool open);

void mano_play_view_draw_items_showcase(mano_play_view_t *view,
                                        const mano_game_t *game,
                                        const mano_frame_t *frame);

void mano_play_view_draw_history_block(mano_play_view_t *view,
                                       const mano_frame_t *frame,
                                       mano_rect_t body,
                                       const mano_play_history_paint_t *paint,
                                       const mano_play_history_line_t *entry,
                                       const mano_play_history_block_t *block,
                                       float record_top);

void mano_play_view_draw_history_row(mano_play_view_t *view,
                                     const mano_frame_t *frame,
                                     mano_rect_t body,
                                     const mano_play_history_paint_t *paint,
                                     const mano_play_history_line_t *entry,
                                     const mano_play_history_layout_entry_t *m,
                                     float y);

void mano_play_view_draw_hud(mano_play_view_t *view, const mano_game_t *game,
                             const mano_frame_t *frame);

void mano_play_view_draw_kick_modal(mano_play_view_t *view,
                                    const mano_game_t *game,
                                    const mano_frame_t *frame, bool open);

void mano_play_view_draw_items_window(mano_play_view_t *view,
                                      const mano_game_t *game,
                                      const mano_frame_t *frame, bool open);

void mano_play_view_draw_items_editor(mano_play_view_t *view,
                                      const mano_game_t *game,
                                      const mano_frame_t *frame, bool open);

void mano_play_view_draw_items_remove(mano_play_view_t *view,
                                      const mano_game_t *game,
                                      const mano_frame_t *frame, bool open);

void mano_play_view_draw_login_modal(mano_play_view_t *view,
                                     const mano_game_t *game,
                                     const mano_frame_t *frame, bool open,
                                     bool focus_input);

void mano_play_view_draw_moderation_notice(mano_play_view_t *view,
                                           const mano_game_t *game,
                                           const mano_frame_t *frame);

void mano_play_view_draw_options(mano_play_view_t *view,
                                 const mano_game_t *game,
                                 const mano_frame_t *frame);

void mano_play_view_draw_panel(mano_play_view_t *view, mano_game_t *game,
                               mano_frame_t *frame, float opacity, bool *open,
                               const char *title, size_t title_size,
                               void (*body)(mano_play_view_t *, mano_game_t *,
                                            mano_frame_t *, float));

void mano_play_view_draw_play_dialog(mano_play_view_t *view,
                                     const mano_game_t *game,
                                     const mano_frame_t *frame);

void mano_play_view_draw_play_menus(mano_play_view_t *view,
                                    const mano_game_t *game,
                                    const mano_frame_t *frame);

void mano_play_view_draw_play_notices(mano_play_view_t *view,
                                      const mano_game_t *game,
                                      const mano_frame_t *frame);

void mano_play_view_draw_play_options(mano_play_view_t *view,
                                      const mano_game_t *game,
                                      const mano_frame_t *frame);

void mano_play_view_draw_play_panels(mano_play_view_t *view,
                                     const mano_game_t *game,
                                     const mano_frame_t *frame);

void mano_play_view_draw_play_script_window(mano_play_view_t *view,
                                            const mano_game_t *game,
                                            const mano_frame_t *frame,
                                            bool open);

void mano_play_view_draw_play_stage(mano_play_view_t *view,
                                    const mano_game_t *game,
                                    const mano_frame_t *frame);

void mano_play_view_draw_play_status(mano_play_view_t *view,
                                     const mano_game_t *game,
                                     const mano_frame_t *frame);

void mano_play_view_draw_player(mano_play_view_t *view, const mano_game_t *game,
                                const mano_frame_t *frame,
                                const mano_play_player_t *player,
                                float opacity);

void mano_play_view_draw_portrait(mano_play_view_t *view,
                                  const mano_game_t *game,
                                  const mano_frame_t *frame,
                                  const mano_play_player_t *player,
                                  mano_rect_t content, float opacity);

void mano_play_view_draw_preset_button(mano_play_view_t *view,
                                       const mano_frame_t *frame,
                                       const mano_play_driver_t *driver,
                                       const mano_play_chat_row_t *row);

void mano_play_view_draw_replay_timeline(mano_play_view_t *view,
                                         const mano_game_t *game,
                                         const mano_frame_t *frame,
                                         mano_rect_t dialog_box,
                                         float actions_top);

void mano_play_view_draw_role_rows(mano_play_view_t *view,
                                   const mano_frame_t *frame,
                                   const mano_playable_role_list_t *roles,
                                   const mano_play_room_driver_t *driver,
                                   mano_rect_t list_box, bool ready,
                                   float opacity);

void mano_play_view_draw_script_action_button(
    mano_play_view_t *view, const mano_frame_t *frame,
    const mano_play_room_driver_t *driver, mano_rect_t action_box,
    const mano_play_script_entry_t *selected, const char *playing,
    size_t playing_size, bool ready, float opacity);

void mano_play_view_draw_script_actors(mano_play_view_t *view,
                                       const mano_frame_t *frame);

void mano_play_view_draw_script_add_modal(mano_play_view_t *view,
                                          const mano_game_t *game,
                                          const mano_frame_t *frame, bool open);

void mano_play_view_draw_script_close_button(mano_play_view_t *view,
                                             const mano_frame_t *frame,
                                             mano_rect_t footer, bool ready,
                                             float opacity);

void mano_play_view_draw_script_delete_modal(mano_play_view_t *view,
                                             const mano_game_t *game,
                                             const mano_frame_t *frame,
                                             bool open);

void mano_play_view_draw_script_details_pane(
    mano_play_view_t *view, const mano_frame_t *frame,
    const mano_play_room_driver_t *driver, mano_rect_t pane,
    const mano_play_script_entry_t *selected, const char *playing,
    size_t playing_size, bool ready, float opacity);

void mano_play_view_draw_script_entries(mano_play_view_t *view,
                                        const mano_frame_t *frame,
                                        mano_rect_t list_rows,
                                        mano_play_scroll_geometry_t geometry,
                                        bool ready, float opacity);

void mano_play_view_draw_script_list_buttons(
    mano_play_view_t *view, const mano_frame_t *frame, mano_rect_t list_box,
    float buttons_y, const mano_play_script_entry_t *selected,
    const char *playing, size_t playing_size, bool ready, float opacity);

void mano_play_view_draw_script_list_pane(mano_play_view_t *view,
                                          const mano_frame_t *frame,
                                          mano_play_script_window_boxes_t boxes,
                                          const mano_play_script_entry_t *sel,
                                          bool ready, float opacity);

void mano_play_view_draw_script_stage(mano_play_view_t *view, mano_game_t *game,
                                      mano_frame_t *frame,
                                      const mano_play_room_t *room);

void mano_play_view_draw_script_teleport(mano_play_view_t *view,
                                         const mano_frame_t *frame,
                                         mano_rect_t det, float top, bool ready,
                                         const char *playing,
                                         size_t playing_size, float opacity);

void mano_play_view_draw_send_button(mano_play_view_t *view,
                                     const mano_game_t *game,
                                     const mano_frame_t *frame,
                                     const mano_play_driver_t *driver,
                                     const mano_play_chat_row_t *row);

void mano_play_view_draw_server(mano_play_view_t *view, mano_game_t *game,
                                mano_frame_t *frame, float opacity);

void mano_play_view_draw_server_table(mano_play_view_t *view,
                                      const mano_game_t *game,
                                      const mano_frame_t *frame,
                                      mano_rect_t body, float opacity);

void mano_play_view_draw_tone_button(mano_play_view_t *view,
                                     const mano_frame_t *frame,
                                     const mano_play_chat_row_t *row);

void mano_play_view_draw_voice_status(mano_play_view_t *view,
                                      const mano_game_t *game,
                                      const mano_frame_t *frame);

void mano_play_view_handle_add_result(mano_play_view_t *view,
                                      const mano_game_t *game);

void mano_play_view_measure_hud(mano_play_view_t *view, const mano_game_t *game,
                                const mano_frame_t *frame);

void mano_play_view_reset_hidden_modals(mano_play_view_t *view,
                                        const mano_play_room_t *room);

void mano_play_view_reset_hidden_scrolls(mano_play_view_t *view,
                                         const mano_frame_t *frame);

void mano_play_view_reset_login_state(mano_play_view_t *view,
                                      const mano_play_panel_flags_t *flags,
                                      bool login_was_open);

void mano_play_view_send_play_chat(mano_play_view_t *view,
                                   const mano_game_t *game);

void mano_play_view_stage_script_actors(mano_play_view_t *view,
                                        const mano_game_t *game,
                                        const mano_play_script_line_t *line);

#endif // MANO_GAME_UI_PLAY_VIEW_H
