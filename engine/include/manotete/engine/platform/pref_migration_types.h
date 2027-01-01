#ifndef MANO_ENGINE_PLATFORM_PREF_MIGRATION_TYPES_H
#define MANO_ENGINE_PLATFORM_PREF_MIGRATION_TYPES_H

#include <stddef.h>

/// One directory entry the migration moves out of the nested pre-0.3.3 layout.
/// The three NUL-terminated texts stay owned by the plan that holds the entry.
typedef struct {
    char *name;
    char *source;
    char *destination;
} mano_migration_entry_t;

/// How far a migration has walked its plan.
typedef struct {
    size_t step;
    size_t total;
} mano_migration_progress_t;

#endif // MANO_ENGINE_PLATFORM_PREF_MIGRATION_TYPES_H
