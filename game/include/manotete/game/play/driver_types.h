#ifndef MANO_GAME_PLAY_DRIVER_TYPES_H
#define MANO_GAME_PLAY_DRIVER_TYPES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/core/text_result_types.h"
#include "manotete/game/data/tone.h"
#include "manotete/game/item/item.h"

typedef struct mano_play_room_driver mano_play_room_driver_t;

/// The actions the play screen asks from whatever currently drives it: a live
/// network session or a recording playback. Keeping these behind one interface
/// is what lets both feed the same screen; a missing implementation is a NULL
/// function pointer instead of a silent no-op.
typedef struct mano_play_driver_vtable {
    bool (*observer_mode)(const void *context);
    bool (*can_speak)(const void *context);
    uint32_t (*cooldown_remaining)(const void *context, uint64_t now_ms);

    /// Speaks one line with the expressive delivery the player picked; a
    /// driver that cannot synthesize speech ignores the tone.
    void (*submit_chat)(void *context, const char *text, size_t text_size,
                        mano_tts_tone_t tone);

    void (*submit_move)(void *context, int scene);
    void (*submit_stand)(void *context, uint32_t target);
    void (*submit_expression)(void *context, uint32_t index);

    /// Moves the observer's listener to the scene of one room presence.
    void (*submit_teleport)(void *context, uint32_t target);

    bool (*admin_available)(const void *context);

    void (*submit_admin_login)(void *context, const char *password,
                               size_t password_size);

    void (*submit_kick)(void *context, uint32_t target);

    /// Whether one history utterance still has playable audio here.
    bool (*history_voice_available)(const void *context, uint32_t utterance);

    /// Sounds one history utterance, replacing the one this driver already
    /// plays.
    void (*play_history_voice)(void *context, uint32_t utterance);

    /// Stops the history utterance this driver started; the room's own voices
    /// keep sounding, because history playback owns its clips.
    void (*stop_history_voice)(void *context);

    bool (*history_voice_playing)(const void *context);

    /// The local file a shown item image resolves to, empty when this driver's
    /// source does not carry it. Owned text, NULL/empty on failure.
    mano_text_result_t (*item_image_path)(
        const void *context, const uint8_t hash[MANO_ITEM_HASH_SIZE]);
} mano_play_driver_vtable_t;

/// One play screen driver: a borrowed vtable and owner context. `room` is the
/// single room-capability probe replacing RTTI, NULL when the driver has no
/// room (a recording playback).
typedef struct mano_play_driver {
    const mano_play_driver_vtable_t *vtable;
    void *context;
    mano_play_room_driver_t *room;
} mano_play_driver_t;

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
