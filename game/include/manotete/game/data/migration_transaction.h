#ifndef MANO_GAME_DATA_MIGRATION_TRANSACTION_H
#define MANO_GAME_DATA_MIGRATION_TRANSACTION_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/core/status.h"

typedef struct mano_store mano_store_t;

/// Journals one launch migration: it keeps a copy of the library and moves
/// every changed folder through a temporary name, so two entities that swap
/// names, or change only case, never collide and a failure puts both the files
/// and the documents back.
typedef struct mano_migration_transaction mano_migration_transaction_t;

/// Creates a journal holding a deep copy of `data`'s library.
/// @param data Store holding the library; must not be NULL.
/// @param out Receives the journal; caller releases with
/// `mano_migration_transaction_destroy`.
/// @return OK, ERR_INVALID, or ERR_ALLOC.
mano_status_t
mano_migration_transaction_create(const mano_store_t *data,
                                  mano_migration_transaction_t **out);

/// Releases `journal`; NULL is a no-op.
/// @param journal Journal to release.
void mano_migration_transaction_destroy(mano_migration_transaction_t *journal);

/// Moves one folder to its temporary name and queues the second step.
/// @param journal Journal to extend; must not be NULL.
/// @param from Stored folder path the move starts from.
/// @param from_size Byte count of `from`.
/// @param to Stored folder path the commit lands on.
/// @param to_size Byte count of `to`.
/// @return True when the first step succeeded; false queues nothing.
bool mano_migration_transaction_stage_folder(
    mano_migration_transaction_t *journal, const char *from, size_t from_size,
    const char *to, size_t to_size);

/// Lands every staged folder on its final path.
/// @param journal Journal to commit; must not be NULL.
/// @return True when every staged folder reached its final path; false leaves
/// the rest for `mano_migration_transaction_rollback`.
bool mano_migration_transaction_commit(mano_migration_transaction_t *journal);

/// Puts every moved folder and every document back the way they were.
/// @param journal Journal to roll back; must not be NULL.
/// @param data Store holding the library; must not be NULL.
void mano_migration_transaction_rollback(mano_migration_transaction_t *journal,
                                         const mano_store_t *data);

#endif // MANO_GAME_DATA_MIGRATION_TRANSACTION_H
