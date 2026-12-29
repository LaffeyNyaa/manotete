#ifndef MANO_GAME_PLAY_ROOM_RUNTIME_H
#define MANO_GAME_PLAY_ROOM_RUNTIME_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/core/status.h"
#include "manotete/game/play/room_types.h"

/// Carries the animation and character state of an already-known member over
/// to its updated entry, and starts an expression cross-fade when the room
/// switched the expression of a member whose sprite can show it.
void mano_play_room_runtime_copy_runtime(mano_play_player_t *target,
                                         const mano_play_player_t *old_players,
                                         size_t old_count);

/// Releases the texts and lists owned by one player's character and copies the
/// rest of `source` into `target`; `target` must be uninitialized or cleared.
void mano_play_player_assign(mano_play_player_t *target,
                             const mano_play_player_t *source);

/// Releases the texts and lists owned by one player.
void mano_play_player_destroy(mano_play_player_t *player);

/// Replaces an owned text slot with a copy of `text`, or NULL when empty.
/// @return OK, ERR_INVALID when `slot` is NULL or `text` is NULL with a
/// non-zero size, or ERR_ALLOC.
mano_status_t mano_play_set_text(char **slot, const char *text,
                                 size_t text_size);

/// Appends an owned copy of `text` to `list`.
mano_status_t mano_play_text_list_push(mano_play_text_list_t *list,
                                       const char *text, size_t text_size);

/// Appends `value` to `list`.
mano_status_t mano_play_uint32_list_push(mano_play_uint32_list_t *list,
                                         uint32_t value);

/// Appends `value` to `list`.
mano_status_t mano_play_size_list_push(mano_play_size_list_t *list,
                                       size_t value);

/// Releases all texts of a text list and empties it.
void mano_play_text_list_destroy(mano_play_text_list_t *list);

#endif // MANO_GAME_PLAY_ROOM_RUNTIME_H
