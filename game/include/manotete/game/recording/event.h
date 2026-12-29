#ifndef MANO_GAME_RECORDING_EVENT_H
#define MANO_GAME_RECORDING_EVENT_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text_result_types.h"
#include "manotete/game/recording/event_types.h"

/// Releases the owned texts of `value`; NULL is a no-op.
void mano_recording_event_destroy(mano_recording_event_t *value);

/// Replaces `out` with a deep copy of `source`.
/// @return OK, ERR_INVALID, or ERR_ALLOC.
mano_status_t mano_recording_event_clone(mano_recording_event_t *out,
                                         const mano_recording_event_t *source);

/// Releases every event in `list` and its item block; NULL is a no-op.
void mano_recording_event_list_destroy(mano_recording_event_list_t *list);

/// Appends a deep copy of `value` to `list`.
/// @return OK or ERR_ALLOC.
mano_status_t
mano_recording_event_list_push(mano_recording_event_list_t *list,
                               const mano_recording_event_t *value);

/// Decodes one journal line; false when the line is malformed.
/// @param line One line of a recording journal, NUL-terminated or with `size`.
/// @param out Receives the decoded event on success; replaced only on success.
bool mano_recording_event_decode(const char *line, size_t size,
                                 mano_recording_event_t *out);

/// Encodes one event as a single JSON line ending with a newline.
/// @return OK and the owned text, which the caller frees.
mano_text_result_t
mano_recording_event_encode(const mano_recording_event_t *value);

#endif // MANO_GAME_RECORDING_EVENT_H
