#ifndef MANO_GAME_RECORDING_REPLAY_STATE_TYPES_H
#define MANO_GAME_RECORDING_REPLAY_STATE_TYPES_H

#include <stddef.h>
#include <stdint.h>

#include "manotete/game/play/room_types.h"
#include "manotete/game/recording/event_types.h"

/// Everything one replay derives from: the recorded map, its characters and
/// the journal, with every asset path already absolute. Immutable after loading
/// so the playing thread and every worker derivation share it without locking.
typedef struct mano_replay_source {
    char *directory;
    int protocol_version;
    mano_play_map_t map;
    mano_play_character_t *characters;
    size_t character_count;
    size_t character_capacity;
    mano_recording_event_t *events;
    size_t event_count;
    size_t event_capacity;
    size_t *voice_schedule;
    size_t voice_schedule_count;
    size_t voice_schedule_capacity;
    uint32_t *utterance_events;
    size_t *utterance_event_indices;
    size_t utterance_event_count;
    size_t utterance_event_capacity;
    size_t utterance_event_index_capacity;
    uint32_t *available_utterances;
    size_t available_utterance_count;
    size_t available_utterance_capacity;
    uint8_t (*available_item_images)[MANO_RECORDING_HASH_SIZE];
    size_t available_item_image_count;
    size_t available_item_image_capacity;
    uint64_t duration_ms;
} mano_replay_source_t;

/// Where a derivation stopped and which utterance the dialog reached.
typedef struct mano_replay_cursor {
    size_t next_event;
    uint64_t dialog_time_ms;
} mano_replay_cursor_t;

/// Where one derivation reads the journal and how the room it builds numbers
/// its history.
typedef struct mano_replay_position {
    uint64_t time_ms;
    uint64_t history_revision_seed;
} mano_replay_position_t;

/// Where a seek asked to land, in seconds, together with the recording length
/// in milliseconds it is clamped to.
typedef struct mano_seek_target {
    double seconds;
    uint64_t duration_ms;
} mano_seek_target_t;

#endif // MANO_GAME_RECORDING_REPLAY_STATE_TYPES_H
