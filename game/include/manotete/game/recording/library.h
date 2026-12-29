#ifndef MANO_GAME_RECORDING_LIBRARY_H
#define MANO_GAME_RECORDING_LIBRARY_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/core/task_pool.h"
#include "manotete/game/recording/library_types.h"

/// Lists, scans, renames, deletes, imports and exports recordings. Every
/// potentially slow operation runs on the given worker pool and is collected
/// by `mano_library_update` on the main thread.
typedef struct mano_library mano_library_t;

/// Releases every text in `info` and resets it; NULL is a no-op.
void mano_recording_info_destroy(mano_recording_info_t *info);

/// Releases every info in `list` and its item block; NULL is a no-op.
void mano_recording_info_list_destroy(mano_recording_info_list_t *list);

/// Replaces `list` with a deep copy of `source`.
/// @return OK or ERR_ALLOC.
mano_status_t
mano_recording_info_list_clone(mano_recording_info_list_t *list,
                               const mano_recording_info_list_t *source);

/// Releases the owned message of `result` and resets it; NULL is a no-op.
void mano_library_result_destroy(mano_library_result_t *result);

/// Creates a library over `root` using `workers`, which must outlive the
/// library; NULL on allocation failure.
mano_library_t *mano_library_create(const char *root, size_t root_size,
                                    mano_task_pool_t *workers);

/// Releases `library`; NULL is a no-op.
void mano_library_destroy(mano_library_t *library);

/// Rescans the recordings root on the worker.
void mano_library_refresh(mano_library_t *library);

void mano_library_rename(mano_library_t *library, size_t index,
                         const char *new_name, size_t new_name_size);

void mano_library_remove(mano_library_t *library, size_t index);

/// Installs one `.manoteterecord` archive; `source` may be a content URI.
void mano_library_import_package(mano_library_t *library, const char *source,
                                 size_t source_size);

/// Writes one recording as a `.manoteterecord` archive; `destination` may be a
/// content URI.
void mano_library_export_package(mano_library_t *library, size_t index,
                                 const char *destination,
                                 size_t destination_size);

/// Queues a worker sweep that removes finished recordings shorter than three
/// minutes; pass directories that must survive, such as the menu backdrop's.
void mano_library_prune_short(
    mano_library_t *library,
    const mano_recording_text_list_t *protected_directories);

/// Collects a finished worker operation and updates the entry list.
void mano_library_update(mano_library_t *library);

bool mano_library_busy(const mano_library_t *library);
bool mano_library_scanning(const mano_library_t *library);

/// @return The borrowed current entry list.
const mano_recording_info_list_t *
mano_library_entries(const mano_library_t *library);

/// True once after a scan changed the listed recordings.
bool mano_library_consume_changed(mano_library_t *library);

/// Removes and returns the last completed operation's result.
mano_library_result_t mano_library_take_result(mano_library_t *library);

#endif // MANO_GAME_RECORDING_LIBRARY_H
