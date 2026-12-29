#ifndef MANO_ENGINE_PLATFORM_FAILURE_QUEUE_TYPES_H
#define MANO_ENGINE_PLATFORM_FAILURE_QUEUE_TYPES_H

#include "manotete/engine/platform/file_io_types.h"

/// One failure the queue hands to its caller. Unlike the borrowed
/// `mano_file_failure_t`, the two texts are NUL-terminated
/// buffers owned by the record and outlive the queue call that produced it, so
/// the caller releases them with `free`.
typedef struct mano_file_failure_record {
    mano_file_operation_t operation;
    char *path;
    char *detail;
} mano_file_failure_record_t;

#endif // MANO_ENGINE_PLATFORM_FAILURE_QUEUE_TYPES_H
