#ifndef MANO_GAME_PLAY_ROOM_HISTORY_PANEL_H
#define MANO_GAME_PLAY_ROOM_HISTORY_PANEL_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/core/status.h"
#include "manotete/game/play/room_types.h"

/// Appends `text` as a continuation line when the merged body still fits one
/// wire field; false leaves the caller to start a new entry.
bool mano_play_room_history_panel_append_merged_line(
    mano_play_history_line_t *line, const char *text, size_t text_size);

/// Seeds and bumps the history revision, so a live and a restored line land in
/// the panel the same way.
void mano_play_room_history_panel_bump_revision(mano_play_room_t *room);

/// Appends one entry and trims the oldest line once the panel is full.
mano_status_t
mano_play_room_history_panel_push_entry(mano_play_room_t *room,
                                        const mano_play_history_line_t *entry);

/// Releases the texts and lists owned by one history line.
void mano_play_history_line_destroy(mano_play_history_line_t *line);

/// Releases the texts owned by a notice.
void mano_play_notice_destroy(mano_play_notice_t *notice);

/// Releases all history lines and notices of `room`.
void mano_play_room_history_panel_clear(mano_play_room_t *room);

#endif // MANO_GAME_PLAY_ROOM_HISTORY_PANEL_H
