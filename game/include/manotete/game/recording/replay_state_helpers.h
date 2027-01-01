#ifndef MANO_GAME_RECORDING_REPLAY_STATE_HELPERS_H
#define MANO_GAME_RECORDING_REPLAY_STATE_HELPERS_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/game/play/room_types.h"

/// Shared internal helpers for the replay_state implementation files.
/// Copies `size` bytes at `text`, returning NULL for empty input or failure.
char *mano_replay_copy(const char *text, size_t size);

/// Copies a NUL-terminated string, returning NULL for NULL or empty input.
char *mano_replay_copy_cstr(const char *text);

/// Resolves a recording-relative asset path, returning NULL for empty `rel`.
char *mano_replay_resolve_asset(const char *directory, const char *rel);

/// Grows a POD list block to hold at least `needed` elements of `element_size`.
bool mano_replay_list_reserve(void **items, size_t *capacity, size_t needed,
                              size_t element_size);

/// Releases a play character's owned fields and resets it.
void mano_replay_play_character_destroy(const mano_play_character_t *character);

#endif // MANO_GAME_RECORDING_REPLAY_STATE_HELPERS_H
