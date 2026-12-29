#ifndef MANO_GAME_RECORDING_RECORDING_TEXT_H
#define MANO_GAME_RECORDING_RECORDING_TEXT_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/core/text_result_types.h"
#include "manotete/game/recording/recording_text_types.h"

/// Copies `size` bytes at `text` into a NUL-terminated owned block.
/// @return OK and the owned text, which the caller frees; ERR_INVALID for a
/// NULL `text` with a non-zero size, or ERR_ALLOC.
mano_text_result_t mano_recording_text_copy(const char *text, size_t size);

/// Copies the localized text of `key` into an owned block that outlives the
/// lookup.
/// @return OK and the owned text, which the caller frees; ERR_ALLOC on failure.
mano_text_result_t mano_recording_text_localized(const char *key,
                                                 size_t key_size);

/// Fills `*error` (when non-NULL) with the localized text of `key`. The caller
/// frees `*error`; an existing non-NULL value is replaced only after it is
/// freed.
/// @return Always false, so callers can return it directly.
bool mano_recording_text_fail(char **error, const char *key, size_t key_size);

/// Releases every text in `list` and its item block; NULL is a no-op.
void mano_recording_text_list_destroy(mano_recording_text_list_t *list);

/// Appends a copy of `size` bytes at `text` to `list`.
/// @return OK, ERR_INVALID for a NULL `text` with a non-zero size, or
/// ERR_ALLOC.
mano_status_t mano_recording_text_list_push(mano_recording_text_list_t *list,
                                            const char *text, size_t size);

/// Replaces `list` with a deep copy of `source`.
/// @return OK or ERR_ALLOC; on failure `list` is left empty.
mano_status_t
mano_recording_text_list_clone(mano_recording_text_list_t *list,
                               const mano_recording_text_list_t *source);

#endif // MANO_GAME_RECORDING_RECORDING_TEXT_H
