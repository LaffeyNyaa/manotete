#ifndef MANO_GAME_PLAY_DRIVER_TYPES_H
#define MANO_GAME_PLAY_DRIVER_TYPES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/game/item/item.h"

/// The local playback of one history utterance, so the panel's button beside
/// that utterance can read its state; the live session and the replay share the
/// shape so the button behaves the same for both.
typedef struct mano_play_history_voice_playback {
    /// The utterance now sounding or still being decoded; zero while idle.
    uint32_t utterance;

    /// Monotonic tick at which the sounding clip ends; zero while a replay
    /// still waits for its decode.
    uint64_t end_ms;

    /// True while a clip sounds or a replay decode is still on a worker.
    bool playing;

    /// True while this utterance is still being decoded on a worker.
    bool loading;

    /// A distinct engine owner token, so a history clip never mixes with the
    /// room's spatial voices or with a replay timeline's own voices.
    const void *owner;
} mano_play_history_voice_playback_t;

/// One script the play-script window lists: a room script together with how far
/// its assets reached every player, or a local snapshot still being uploaded.
typedef struct mano_play_script_entry {
    char *name;
    uint32_t scenes;
    uint32_t lines;
    bool added;
    bool uploading;
    bool published;
    bool synced;
} mano_play_script_entry_t;

typedef struct mano_play_script_entry_list {
    mano_play_script_entry_t *items;
    size_t count;
    size_t capacity;
} mano_play_script_entry_list_t;

/// One page request of a computer player's conversation: whose history it is
/// and which ordinal to page from. The pair is a struct so the two ids can
/// never be passed in each other's place.
typedef struct mano_play_bot_history_ref {
    uint32_t player_id;
    uint32_t ordinal;
} mano_play_bot_history_ref_t;

/// Releases the text owned by one script entry.
void mano_play_script_entry_destroy(mano_play_script_entry_t *entry);

/// Releases the entries of a script entry list and the list itself.
void mano_play_script_entry_list_destroy(mano_play_script_entry_list_t *list);

#endif // MANO_GAME_PLAY_DRIVER_TYPES_H
