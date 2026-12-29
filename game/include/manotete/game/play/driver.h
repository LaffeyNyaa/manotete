#ifndef MANO_GAME_PLAY_DRIVER_H
#define MANO_GAME_PLAY_DRIVER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/core/text_result_types.h"
#include "manotete/game/data/tone.h"
#include "manotete/game/item/item.h"
#include "manotete/game/play/driver_types.h"

typedef struct mano_play_driver mano_play_driver_t;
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
struct mano_play_driver {
    const mano_play_driver_vtable_t *vtable;
    void *context;
    mano_play_room_driver_t *room;
};

bool mano_play_driver_observer_mode(const mano_play_driver_t *driver);

bool mano_play_driver_can_speak(const mano_play_driver_t *driver);

uint32_t mano_play_driver_cooldown_remaining(const mano_play_driver_t *driver,
                                             uint64_t now_ms);

void mano_play_driver_submit_chat(const mano_play_driver_t *driver,
                                  const char *text, size_t text_size,
                                  mano_tts_tone_t tone);

void mano_play_driver_submit_move(const mano_play_driver_t *driver, int scene);

void mano_play_driver_submit_stand(const mano_play_driver_t *driver,
                                   uint32_t target);

void mano_play_driver_submit_expression(const mano_play_driver_t *driver,
                                        uint32_t index);

void mano_play_driver_submit_teleport(const mano_play_driver_t *driver,
                                      uint32_t target);

bool mano_play_driver_admin_available(const mano_play_driver_t *driver);

void mano_play_driver_submit_admin_login(const mano_play_driver_t *driver,
                                         const char *password,
                                         size_t password_size);

void mano_play_driver_submit_kick(const mano_play_driver_t *driver,
                                  uint32_t target);

bool mano_play_driver_history_voice_available(const mano_play_driver_t *driver,
                                              uint32_t utterance);

void mano_play_driver_play_history_voice(const mano_play_driver_t *driver,
                                         uint32_t utterance);

void mano_play_driver_stop_history_voice(const mano_play_driver_t *driver);

bool mano_play_driver_history_voice_playing(const mano_play_driver_t *driver);

mano_text_result_t
mano_play_driver_item_image_path(const mano_play_driver_t *driver,
                                 const uint8_t hash[MANO_ITEM_HASH_SIZE]);

/// @return The room-only capability view, or NULL when the driver feeds a
/// recording playback instead of a live room.
mano_play_room_driver_t *
mano_play_driver_as_room_driver(const mano_play_driver_t *driver);

#endif // MANO_GAME_PLAY_DRIVER_H
