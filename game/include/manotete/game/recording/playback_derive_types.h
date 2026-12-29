#ifndef MANO_GAME_RECORDING_PLAYBACK_DERIVE_TYPES_H
#define MANO_GAME_RECORDING_PLAYBACK_DERIVE_TYPES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/game/play/room_types.h"
#include "manotete/game/recording/manifest_types.h"
#include "manotete/game/recording/replay_state_types.h"

/// What a playback's background workers hand to the main thread: one finished
/// derivation of the room at a point in time.
typedef struct mano_replay_derive_result {
    bool initial;
    bool ok;
    uint64_t serial;
    uint64_t time_ms;
    char *error;
    char *detail;
    mano_replay_source_t *source;
    mano_manifest_t meta;
    mano_play_room_t room;
    mano_replay_cursor_t cursor;
    size_t *voices;
    size_t voice_count;
} mano_replay_derive_result_t;

/// List of owned derive results.
typedef struct mano_replay_derive_result_list {
    mano_replay_derive_result_t *items;
    size_t count;
    size_t capacity;
} mano_replay_derive_result_list_t;

/// What one background derivation is asked to build.
typedef struct mano_derive_request {
    uint64_t serial;
    bool has_camera_scene;
    int camera_scene;
    bool voice_synthesis;
    mano_replay_position_t position;
} mano_derive_request_t;

#endif // MANO_GAME_RECORDING_PLAYBACK_DERIVE_TYPES_H
