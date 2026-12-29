#ifndef MANO_GAME_RECORDING_PATHS_TYPES_H
#define MANO_GAME_RECORDING_PATHS_TYPES_H

#include <stddef.h>
#include <stdint.h>

/// The room and map labels a recording's on-disk name is built from.
typedef struct mano_recording_labels {
    const char *room;
    size_t room_size;
    const char *map;
    size_t map_size;
} mano_recording_labels_t;

/// A recording's own name plus the token that makes its trash entry unique.
typedef struct mano_trash_label {
    const char *name;
    size_t name_size;
    const char *token;
    size_t token_size;
} mano_trash_label_t;

/// The recordings root whose trash receives the entry, and the recording
/// directory being moved.
typedef struct mano_trash_request {
    const char *root;
    size_t root_size;
    const char *directory;
    size_t directory_size;
} mano_trash_request_t;

/// One holder's claim on a recording directory, held by that holder alone.
typedef struct mano_activity_claim {
    /// Full path of this holder's own lock file, owned by the caller.
    char *lock_path;

    /// Ticks at which the next rewrite is due.
    uint64_t next_beat;
} mano_activity_claim_t;

/// The clock a lock or journal stamp is judged against.
typedef struct mano_activity_clock {
    int64_t now_ms;
    int64_t stale_ms;
    int64_t skew_ms;
} mano_activity_clock_t;

#endif // MANO_GAME_RECORDING_PATHS_TYPES_H
