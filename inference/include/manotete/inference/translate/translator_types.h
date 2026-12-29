#ifndef MANO_INFERENCE_TRANSLATE_TRANSLATOR_TYPES_H
#define MANO_INFERENCE_TRANSLATE_TRANSLATOR_TYPES_H

#include <stddef.h>
#include <stdint.h>

/// Borrowed glossary pair for one prompt.
typedef struct mano_term_view {
    const char *source;
    size_t source_size;
    const char *target;
    size_t target_size;
} mano_term_view_t;

/// Borrowed fields of one translation request.
typedef struct mano_translation_request {
    const char *text;
    size_t text_size;
    const char *source_language;
    size_t source_language_size;
    const char *target_language;
    size_t target_language_size;
} mano_translation_request_t;

/// Bounds used to validate a prompt before generation.
typedef struct mano_model_limits {
    uint32_t vocab_size;
    uint32_t context_size;
} mano_model_limits_t;

#endif // MANO_INFERENCE_TRANSLATE_TRANSLATOR_TYPES_H
