#ifndef MANO_GAME_UI_VOICE_COMPLETION_QUEUE_TYPES_H
#define MANO_GAME_UI_VOICE_COMPLETION_QUEUE_TYPES_H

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

/// Handoffs between a finished voice worker and the screen that queued it;
/// the worker runs on a background task, so the queue owns its lock.
typedef struct mano_voice_completion_queue mano_voice_completion_queue_t;

#endif // MANO_GAME_UI_VOICE_COMPLETION_QUEUE_TYPES_H
