#ifndef MANO_GAME_UI_PLAY_BOTS_VIEW_H
#define MANO_GAME_UI_PLAY_BOTS_VIEW_H

#include <stdbool.h>
#include <stdint.h>

#include "manotete/game/net/session_context.h"
#include "manotete/game/ui/play_view_types.h"

typedef struct mano_play_room_driver mano_play_room_driver_t;

/// Advances the appear ages of every conversation row still animating.
void mano_play_bots_view_advance_entry_ages(mano_play_bots_view_state_t *view,
                                            float dt);

/// Copies the session's bot conversation lines into the per-bot pane.
void mano_play_bots_view_merge_bot_lines(mano_play_bots_view_state_t *view,
                                         const mano_session_context_t *context,
                                         uint32_t player_id, bool ready);

/// Drops conversation panes for bots that are no longer in the room.
void mano_play_bots_view_prune_bot_views(mano_play_bots_view_state_t *view,
                                         const mano_session_context_t *context,
                                         bool ready);

/// @return The selected bot, or NULL when the room has none.
mano_bot_info_t *
mano_play_bots_view_select_bot(mano_play_bots_view_state_t *view,
                               const mano_session_context_t *context);

/// Requests the newest history page of `bot` when nothing has arrived yet.
void mano_play_bots_view_load_newest_page(mano_play_bots_view_state_t *view,
                                          const mano_play_room_driver_t *driver,
                                          mano_bot_info_t *bot);

/// Borrows the conversation pane of `player_id`, creating it on first use.
mano_bot_window_view_t *
mano_play_bots_view_at(mano_play_bots_view_state_t *view, uint32_t player_id);

/// Finds a conversation pane by id; returns NULL when absent.
mano_bot_window_view_t *
mano_play_bots_view_find(mano_play_bots_view_state_t *view, uint32_t player_id);

/// Releases every conversation pane's owned blocks.
void mano_play_bots_view_state_release(mano_play_bots_view_state_t *view);

#endif // MANO_GAME_UI_PLAY_BOTS_VIEW_H
