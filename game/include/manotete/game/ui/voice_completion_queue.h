#ifndef MANO_GAME_UI_VOICE_COMPLETION_QUEUE_H
#define MANO_GAME_UI_VOICE_COMPLETION_QUEUE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/core/status.h"
#include "manotete/game/core/text_list_types.h"

/// Result of one finished voice operation, handed back to the opening of the
/// screen that queued it. Every text is owned by the completion.
typedef struct mano_voice_completion {
    char *screen;
    uint64_t session;
    bool delete_operation;
    bool ok;
    mano_text_list_t voice_ids;
} mano_voice_completion_t;

/// Owned list of completions.
typedef struct mano_voice_completion_list {
    mano_voice_completion_t *items;
    size_t count;
    size_t capacity;
} mano_voice_completion_list_t;

/// Releases the owned texts of `completion` and zeroes it; NULL is a no-op.
void mano_voice_completion_destroy(mano_voice_completion_t *completion);

/// Releases every completion and the block of `list`, then zeroes it.
void mano_voice_completion_list_destroy(mano_voice_completion_list_t *list);

/// Handoffs between a finished voice worker and the screen that queued it;
/// the worker runs on a background task, so the queue owns its lock.
typedef struct mano_voice_completion_queue mano_voice_completion_queue_t;

/// @return The process-wide queue, created on first use, or NULL on failure.
mano_voice_completion_queue_t *mano_voice_completion_queue_instance(void);

/// Takes ownership of `completion` and appends it to `queue`.
mano_status_t
mano_voice_completion_queue_post(mano_voice_completion_queue_t *queue,
                                 mano_voice_completion_t completion);

/// Takes every completion tagged `screen`, leaving the rest queued; the caller
/// releases the returned list with `mano_voice_completion_list_destroy`.
mano_voice_completion_list_t
mano_voice_completion_queue_take(mano_voice_completion_queue_t *queue,
                                 const char *screen, size_t screen_size);

#endif // MANO_GAME_UI_VOICE_COMPLETION_QUEUE_H
