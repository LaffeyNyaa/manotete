#ifndef MANO_INFERENCE_TEXT_CHUNK_LIST_H
#define MANO_INFERENCE_TEXT_CHUNK_LIST_H

#include <stddef.h>
#include <stdint.h>

#include "manotete/inference/status.h"

/// One half-open code point range per pretokenization chunk. `starts` and
/// `ends` advance together, so push is the only way to add a chunk.
typedef struct mano_text_chunk_list {
    uint64_t *starts;
    uint64_t *ends;
    size_t count;
    size_t capacity;
} mano_text_chunk_list_t;

/// Releases the arrays and zeroes the list.
void mano_text_chunk_list_clear(mano_text_chunk_list_t *list);

/// Appends one chunk range, growing the arrays as needed.
/// @return OK, or ERR_ALLOC when the arrays cannot grow.
mano_status_t mano_text_chunk_list_push(mano_text_chunk_list_t *list,
                                        uint64_t start, uint64_t end);

#endif // MANO_INFERENCE_TEXT_CHUNK_LIST_H
