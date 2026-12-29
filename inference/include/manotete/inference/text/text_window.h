#ifndef MANO_INFERENCE_TEXT_TEXT_WINDOW_H
#define MANO_INFERENCE_TEXT_TEXT_WINDOW_H

#include <stdint.h>

/// Bundled so a word's byte offset and byte length can never be exchanged at a
/// call.
typedef struct mano_text_window {
    uint64_t offset;
    uint64_t length;
} mano_text_window_t;

#endif // MANO_INFERENCE_TEXT_TEXT_WINDOW_H
