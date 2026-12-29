#ifndef MANO_INFERENCE_TEXT_RESULT_TYPES_H
#define MANO_INFERENCE_TEXT_RESULT_TYPES_H

#include <stddef.h>

#include "manotete/inference/status.h"

/// The outcome of a module function that produces text whose size is only
/// known once it ran. `text` is allocated by the module and released by the
/// caller with `free`; it is NUL-terminated, so a caller may read it as a C
/// string, and it is NULL whenever `status` is not OK.
typedef struct mano_text_result {
    mano_status_t status;
    char *text;
} mano_text_result_t;

/// The outcome of a module function that produces a byte block whose size is
/// only known once it ran. `data` is allocated by the module and released by
/// the caller with `free`; it is NULL whenever `status` is not OK.
typedef struct mano_bytes_result {
    mano_status_t status;
    unsigned char *data;
    size_t size;
} mano_bytes_result_t;

#endif // MANO_INFERENCE_TEXT_RESULT_TYPES_H
