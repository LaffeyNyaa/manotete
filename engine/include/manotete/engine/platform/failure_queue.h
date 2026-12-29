#ifndef MANO_ENGINE_PLATFORM_FAILURE_QUEUE_H
#define MANO_ENGINE_PLATFORM_FAILURE_QUEUE_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/platform/failure_queue_types.h"
#include "manotete/engine/platform/file_io_types.h"

/// The queue of failures waiting for the game's error dialog. A write can fail
/// on any thread while the frame loop drains the queue, so every operation is
/// gated; the handle is opaque and owns the queued records. The queue also
/// holds the handler the file helpers call for the game's second slot
/// (`file_io_set_failure_handler` takes the first), so that slot lives here
/// behind the gate instead of in bare file statics.
typedef struct mano_file_failure_queue mano_file_failure_queue_t;

/// Creates an empty queue.
/// @return The new handle, or NULL when it or its gate cannot be allocated.
mano_file_failure_queue_t *mano_file_failure_queue_create(void);

/// Releases `queue` and every failure it still holds; NULL is a no-op.
void mano_file_failure_queue_destroy(mano_file_failure_queue_t *queue);

/// @return The process-wide queue every caller shares, created on first use;
/// NULL only when it cannot be allocated.
mano_file_failure_queue_t *mano_file_failure_queue_instance(void);

/// Installs the handler that receives every failure the file helpers report,
/// replacing the previous one; the slot is guarded by the queue's gate.
/// @param queue Queue owning the slot.
/// @param handler New handler, or NULL to drop failures again.
/// @param user Passed back unchanged to `handler`.
/// @return OK, or ERR_INVALID for a NULL `queue`.
mano_status_t
mano_file_failure_queue_set_handler(mano_file_failure_queue_t *queue,
                                    mano_file_failure_handler_t handler,
                                    void *user);

/// Hands one failure to the installed handler; without one the failure is
/// dropped. The handler runs outside the gate, so it may report into the
/// queue.
/// @param queue Queue owning the slot.
/// @param failure Borrowed failure the handler reads for this call only.
/// @return OK, or ERR_INVALID for a NULL `queue`.
mano_status_t
mano_file_failure_queue_handle(mano_file_failure_queue_t *queue,
                               const mano_file_failure_t *failure);

/// Queues one failure and logs it; doing both here keeps the reason the game
/// shows identical to the one it records. Only the newest few are kept, so a
/// writer failing in a retry loop cannot exhaust memory.
/// @param path Reported file or directory bytes, copied into the queue.
/// @param path_size Byte count of `path`.
/// @param detail Platform error text bytes, copied into the queue.
/// @param detail_size Byte count of `detail`.
/// @return OK, ERR_INVALID for a NULL `queue`, or ERR_ALLOC when the failure
/// cannot be stored.
mano_status_t mano_file_failure_queue_report(mano_file_failure_queue_t *queue,
                                             mano_file_operation_t operation,
                                             const char *path, size_t path_size,
                                             const char *detail,
                                             size_t detail_size);

/// Pops the oldest queued failure.
/// @param out Receives the failure and owns its two NUL-terminated strings,
/// which the caller releases with `free`; may be NULL to discard the oldest
/// record.
/// @param taken Receives true when a record was popped, false when the queue
/// was empty; may be NULL.
/// @return OK, ERR_INVALID for a NULL `queue`, or ERR_ALLOC when the record
/// cannot be copied out.
mano_status_t mano_file_failure_queue_take(mano_file_failure_queue_t *queue,
                                           mano_file_failure_record_t *out,
                                           bool *taken);

/// The adapter the file helpers register as their default failure handler; it
/// reports the borrowed failure into the process-wide queue.
/// @param failure Borrowed failure handed over by the helper.
/// @param user Ignored; the handler always targets the process-wide queue.
void mano_file_failure_queue_handle_default(const mano_file_failure_t *failure,
                                            void *user);

#endif // MANO_ENGINE_PLATFORM_FAILURE_QUEUE_H
