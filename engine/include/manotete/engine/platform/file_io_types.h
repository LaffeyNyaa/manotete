#ifndef MANO_ENGINE_PLATFORM_FILE_IO_TYPES_H
#define MANO_ENGINE_PLATFORM_FILE_IO_TYPES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/// The kind of filesystem change whose failure the game reports to the player.
typedef enum mano_file_operation {
    MANO_FILE_OPERATION_WRITE = 0,
    MANO_FILE_OPERATION_REMOVE,
    MANO_FILE_OPERATION_MAKE_DIR,
    MANO_FILE_OPERATION_COPY
} mano_file_operation_t;

/// Which directory entries a scan reports; the libraries hold both packages and
/// folders, and every caller needs one kind only.
typedef enum mano_file_entry_filter {
    MANO_FILE_ENTRY_FILTER_ALL = 0,
    MANO_FILE_ENTRY_FILTER_FILES,
    MANO_FILE_ENTRY_FILTER_DIRECTORIES
} mano_file_entry_filter_t;

/// What a path names; `MISSING` covers every path that cannot be inspected.
typedef enum mano_file_kind {
    MANO_FILE_KIND_MISSING = 0,
    MANO_FILE_KIND_FILE,
    MANO_FILE_KIND_DIRECTORY,
    MANO_FILE_KIND_OTHER
} mano_file_kind_t;

/// One path's inspected state. `size` is zero for a directory and `modified` is
/// seconds since the Unix epoch, meaningful only compared with an earlier
/// reading of the same path.
typedef struct mano_file_info {
    mano_file_kind_t kind;
    uint64_t size;
    int64_t modified;
} mano_file_info_t;

/// One existing file and the name it is copied or renamed to. Bundling the two
/// is the point: a reversed pair overwrites the source instead of failing. Both
/// paths are borrowed byte ranges the callee only reads and need not be
/// NUL-terminated.
typedef struct mano_file_path_pair {
    const char *source;
    size_t source_size;
    const char *destination;
    size_t destination_size;
} mano_file_path_pair_t;

/// One failed filesystem change, handed to the game's shared error dialog.
/// `detail` carries the platform error text for the log and never reaches the
/// dialog, whose body stays localized. Both byte ranges are borrowed and stay
/// valid only for the duration of the reporting call.
typedef struct mano_file_failure {
    mano_file_operation_t operation;
    const char *path;
    size_t path_size;
    const char *detail;
    size_t detail_size;
} mano_file_failure_t;

/// Receives one failed change so the game can open its error dialog; `user` is
/// whatever the registering caller passed, and the failure it reads is
/// borrowed.
typedef void (*mano_file_failure_handler_t)(const mano_file_failure_t *failure,
                                            void *user);

#endif // MANO_ENGINE_PLATFORM_FILE_IO_TYPES_H
