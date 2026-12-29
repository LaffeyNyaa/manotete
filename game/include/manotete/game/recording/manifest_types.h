#ifndef MANO_GAME_RECORDING_MANIFEST_TYPES_H
#define MANO_GAME_RECORDING_MANIFEST_TYPES_H

#include <stdbool.h>
#include <stdint.h>

/// The manifest of one recording package; every text is owned by the caller.
typedef struct mano_manifest {
    int format_version;
    int protocol_version;
    char *name;
    char *room_name;
    char *map_id;
    char *map_name;

    /// Wall-clock start and end in milliseconds since the epoch.
    int64_t start_ms;

    int64_t end_ms;

    /// Playable length in milliseconds, from the recorded event stream.
    uint64_t duration_ms;

    /// Asset path of the map thumbnail, relative to the assets directory.
    char *thumbnail;

    /// Whether the room synthesized voices; only then the voice hint shows.
    bool voice_synthesis;

    /// Set on a recording finalized from a crashed or interrupted session.
    bool recovered;
} mano_manifest_t;

#endif // MANO_GAME_RECORDING_MANIFEST_TYPES_H
