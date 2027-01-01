#include "manotete/game/play/replay_driver.h"

#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text_result_types.h"
#include "manotete/game/recording/playback.h"

static mano_playback_t *replay_playback(const void *context) {
    return (mano_playback_t *)context;
}

static bool replay_observer_mode(const void *context) {
    (void)context;
    return true;
}

static bool replay_can_speak(const void *context) {
    (void)context;
    return false;
}

static uint32_t replay_cooldown_remaining(const void *context,
                                          uint64_t now_ms) {
    (void)context;
    (void)now_ms;
    return 0U;
}

static void replay_submit_chat(void *context, const char *text,
                               size_t text_size, mano_tts_tone_t tone) {
    (void)context;
    (void)text;
    (void)text_size;
    (void)tone;
}

static void replay_submit_move(void *context, int scene) {
    mano_playback_submit_move(replay_playback(context), scene);
}

static void replay_submit_stand(void *context, uint32_t target) {
    (void)context;
    (void)target;
}

static void replay_submit_expression(void *context, uint32_t index) {
    (void)context;
    (void)index;
}

static void replay_submit_teleport(void *context, uint32_t target) {
    mano_playback_submit_teleport(replay_playback(context), target);
}

static bool replay_admin_available(const void *context) {
    (void)context;
    return false;
}

static void replay_submit_admin_login(void *context, const char *password,
                                      size_t password_size) {
    (void)context;
    (void)password;
    (void)password_size;
}

static void replay_submit_kick(void *context, uint32_t target) {
    (void)context;
    (void)target;
}

static bool replay_history_voice_available(const void *context,
                                           uint32_t utterance) {
    return mano_playback_history_voice_available(replay_playback(context),
                                                 utterance);
}

static void replay_play_history_voice(void *context, uint32_t utterance) {
    mano_playback_history_play_voice(replay_playback(context), utterance);
}

static void replay_stop_history_voice(void *context) {
    mano_playback_history_stop_voice(replay_playback(context));
}

static bool replay_history_voice_playing(const void *context) {
    return mano_playback_history_voice_playing(replay_playback(context));
}

static mano_text_result_t
replay_item_image_path(const void *context,
                       const uint8_t hash[MANO_ITEM_HASH_SIZE]) {
    char *path = mano_playback_item_image_path(replay_playback(context), hash);

    if (path == NULL) {
        return (mano_text_result_t){MANO_ERR_NOT_FOUND, NULL};
    }

    return (mano_text_result_t){MANO_OK, path};
}

static const mano_play_driver_vtable_t REPLAY_VTABLE = {
    .observer_mode = &replay_observer_mode,
    .can_speak = &replay_can_speak,
    .cooldown_remaining = &replay_cooldown_remaining,
    .submit_chat = &replay_submit_chat,
    .submit_move = &replay_submit_move,
    .submit_stand = &replay_submit_stand,
    .submit_expression = &replay_submit_expression,
    .submit_teleport = &replay_submit_teleport,
    .admin_available = &replay_admin_available,
    .submit_admin_login = &replay_submit_admin_login,
    .submit_kick = &replay_submit_kick,
    .history_voice_available = &replay_history_voice_available,
    .play_history_voice = &replay_play_history_voice,
    .stop_history_voice = &replay_stop_history_voice,
    .history_voice_playing = &replay_history_voice_playing,
    .item_image_path = &replay_item_image_path,
};

void mano_play_replay_driver_init(mano_play_replay_driver_t *driver,
                                  const mano_playback_t *playback) {
    if (driver == NULL) {
        return;
    }

    driver->base = (mano_play_driver_t){
        .vtable = &REPLAY_VTABLE,
        .context = playback,
        .room = NULL,
    };
}

mano_play_driver_t *
mano_play_replay_driver_driver(mano_play_replay_driver_t *driver) {
    return driver != NULL ? &driver->base : NULL;
}
