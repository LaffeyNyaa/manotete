#ifndef MANO_ENGINE_PLATFORM_PREF_MIGRATION_H
#define MANO_ENGINE_PLATFORM_PREF_MIGRATION_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text_result_types.h"
#include "manotete/engine/platform/pref_migration_types.h"

/// Flattens the nested directory an old version left inside the user data
/// directory, one entry per `advance`, so a loading screen can draw progress
/// between the moves. Nothing is ever overwritten or deleted: an occupied
/// destination moves aside to a `.migrated-backup` sibling first. The handle is
/// opaque and owns the plan and its bookkeeping.
typedef struct mano_pref_migration mano_pref_migration_t;

/// Plans the moves for the user directory `base` without touching it.
/// @param base The writable directory, borrowed only during this call.
/// @param base_size Byte count of `base`.
/// @param out Receives the handle only on success; the caller releases it with
/// `mano_pref_migration_destroy`.
/// @return OK, ERR_INVALID for a NULL out parameter, or ERR_ALLOC when the plan
/// cannot be collected.
mano_status_t mano_pref_migration_create(const char *base, size_t base_size,
                                         mano_pref_migration_t **out);

/// Releases `migration`; NULL is a no-op.
void mano_pref_migration_destroy(mano_pref_migration_t *migration);

/// @return True while a planned entry has not been moved yet.
bool mano_pref_migration_pending(const mano_pref_migration_t *migration);

/// Moves the next planned entry. An occupied destination has its occupier
/// renamed aside first; an entry that cannot be moved stays in the nested
/// directory and the next launch retries it.
/// @return OK also when a move failed, which the summary reports; ERR_INVALID
/// for a NULL handle.
mano_status_t mano_pref_migration_advance(mano_pref_migration_t *migration);

/// @param out Receives the entries processed out of the ones planned.
/// @return OK, or ERR_INVALID for a NULL argument.
mano_status_t
mano_pref_migration_progress(const mano_pref_migration_t *migration,
                             mano_migration_progress_t *out);

/// @return True when this launch had old data to migrate at all.
bool mano_pref_migration_needed(const mano_pref_migration_t *migration);

/// The sibling a move-aside destination takes. It reads the filesystem to tell
/// whether the plain backup name is already taken.
/// @param destination Path bytes the backup derives from.
/// @param destination_size Byte count of `destination`.
/// @return OK and the owned backup path, which the caller frees; ERR_INVALID
/// for a NULL `destination` with a non-zero size, or ERR_ALLOC.
mano_text_result_t mano_pref_migration_backup_name(const char *destination,
                                                   size_t destination_size);

/// Emits one INFO line for the moved count and one WARN per conflict or entry
/// that could not be moved.
/// @return OK, or ERR_INVALID for a NULL handle.
mano_status_t
mano_pref_migration_log_summary(const mano_pref_migration_t *migration);

/// Runs the launch migration over the process user data directory to
/// completion, silently, before the log file or any data subdirectory exists.
/// @param needed Receives true when this launch had old data to migrate; may be
/// NULL, and the caller keeps the value because the module holds no
/// process-wide flag.
/// @return OK, or ERR_IO when the writable directory cannot be resolved.
mano_status_t mano_pref_migration_run(bool *needed);

#endif // MANO_ENGINE_PLATFORM_PREF_MIGRATION_H
