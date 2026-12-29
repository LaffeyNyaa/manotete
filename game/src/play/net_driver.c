#include "manotete/game/play/net_driver.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/text_result_types.h"
#include "manotete/game/net/protocol.h"
#include "manotete/game/net/session.h"
#include "manotete/game/play/room_runtime.h"

struct mano_play_net_driver {
    mano_session_t *session;
    mano_play_driver_t base;
    mano_play_room_driver_t room;
};

// The base driver delegates every capability to the live session, so the play
// screen never constructs a network message itself.
static bool net_observer_mode(const void *context) {
    return mano_session_observer_mode((mano_session_t *)context);
}

static bool net_can_speak(const void *context) {
    return mano_session_can_speak((mano_session_t *)context);
}

static uint32_t net_cooldown_remaining(const void *context, uint64_t now_ms) {
    return mano_session_cooldown_remaining((mano_session_t *)context, now_ms);
}

static void net_submit_chat(void *context, const char *text, size_t text_size,
                            mano_tts_tone_t tone) {
    mano_session_submit_chat((mano_session_t *)context, text, text_size, tone);
}

static void net_submit_move(void *context, int scene) {
    mano_session_submit_move((mano_session_t *)context, scene);
}

static void net_submit_stand(void *context, uint32_t target) {
    mano_session_submit_stand((mano_session_t *)context, target);
}

static void net_submit_expression(void *context, uint32_t index) {
    mano_session_submit_expression((mano_session_t *)context, index);
}

static void net_submit_teleport(void *context, uint32_t target) {
    mano_session_submit_teleport((mano_session_t *)context, target);
}

static bool net_admin_available(const void *context) {
    return mano_session_admin_available((mano_session_t *)context);
}

static void net_submit_admin_login(void *context, const char *password,
                                   size_t password_size) {
    mano_session_submit_admin_login((mano_session_t *)context, password,
                                    password_size);
}

static void net_submit_kick(void *context, uint32_t target) {
    mano_session_submit_kick((mano_session_t *)context, target);
}

static bool net_history_voice_available(const void *context,
                                        uint32_t utterance) {
    return mano_session_history_voice_available((mano_session_t *)context,
                                                utterance);
}

static void net_play_history_voice(void *context, uint32_t utterance) {
    mano_session_play_history_voice((mano_session_t *)context, utterance);
}

static void net_stop_history_voice(void *context) {
    mano_session_stop_history_voice((mano_session_t *)context);
}

static bool net_history_voice_playing(const void *context) {
    return mano_session_history_voice_playing((mano_session_t *)context);
}

static mano_text_result_t
net_item_image_path(const void *context,
                    const uint8_t hash[MANO_ITEM_HASH_SIZE]) {
    return mano_session_item_image_path((mano_session_t *)context, hash);
}

static const mano_play_driver_vtable_t NET_BASE_VTABLE = {
    .observer_mode = &net_observer_mode,
    .can_speak = &net_can_speak,
    .cooldown_remaining = &net_cooldown_remaining,
    .submit_chat = &net_submit_chat,
    .submit_move = &net_submit_move,
    .submit_stand = &net_submit_stand,
    .submit_expression = &net_submit_expression,
    .submit_teleport = &net_submit_teleport,
    .admin_available = &net_admin_available,
    .submit_admin_login = &net_submit_admin_login,
    .submit_kick = &net_submit_kick,
    .history_voice_available = &net_history_voice_available,
    .play_history_voice = &net_play_history_voice,
    .stop_history_voice = &net_stop_history_voice,
    .history_voice_playing = &net_history_voice_playing,
    .item_image_path = &net_item_image_path,
};

static void room_submit_preset(void *context, size_t index) {
    mano_session_submit_preset((mano_session_t *)context, index);
}

static void room_submit_broadcast(void *context, const char *text,
                                  size_t text_size) {
    mano_session_t *session = (mano_session_t *)context;
    mano_message_broadcast_t message = {0};

    if (text != NULL && text_size != 0U) {
        const size_t copied = text_size < MANO_NET_CHAT_CAPACITY
                                  ? text_size
                                  : MANO_NET_CHAT_CAPACITY;

        memcpy(message.text, text, copied);
    }

    mano_session_client_send(session, MANO_MSG_BROADCAST, &message,
                             sizeof(message));
}

static bool room_bots_available(const void *context) {
    return mano_session_bots_enabled((mano_session_t *)context);
}

static void room_request_bot_list(void *context) {
    mano_session_send_bot_list_request((mano_session_t *)context);
}

static void room_submit_bot_add(void *context, uint32_t role_id) {
    mano_session_t *session = (mano_session_t *)context;
    mano_session_send_bot_add(session, role_id);

    // A room without its own role list cannot provide this character itself,
    // so the acceptance must know which local character to publish.
    if (!mano_session_uses_host_roles(session)) {
        mano_session_set_bot_offer_pending(session, role_id);
    }
}

static void
room_request_bot_history(void *context,
                         const mano_play_bot_history_ref_t *request) {
    mano_session_send_bot_history_request((mano_session_t *)context, request);
}

static bool room_script_available(const void *context) {
    return mano_session_script_available((mano_session_t *)context);
}

static void room_script_library(const void *context,
                                mano_play_text_list_t *out) {
    mano_session_script_library((mano_session_t *)context, out);
}

static void room_script_added(const void *context,
                              mano_play_script_entry_list_t *out) {
    mano_session_script_added((mano_session_t *)context, out);
}

static void room_script_teleport_scenes(const void *context,
                                        mano_play_text_list_t *out) {
    mano_session_script_teleport_scenes((mano_session_t *)context, out);
}

static bool room_script_playing(const void *context) {
    return mano_session_script_playing((mano_session_t *)context);
}

static mano_text_result_t room_script_playing_name(const void *context) {
    return mano_session_script_playing_name((mano_session_t *)context);
}

static void room_submit_script_add(void *context, const char *name,
                                   size_t name_size) {
    mano_session_submit_script_add((mano_session_t *)context, name, name_size);
}

static void room_submit_script_remove(void *context, const char *name,
                                      size_t name_size) {
    mano_session_submit_script_remove((mano_session_t *)context, name,
                                      name_size);
}

static void room_submit_script_play(void *context, const char *name,
                                    size_t name_size, bool has_teleport_scene,
                                    int teleport_scene) {
    mano_session_submit_script_play((mano_session_t *)context, name, name_size,
                                    has_teleport_scene, teleport_scene);
}

static void room_submit_script_stop(void *context) {
    mano_session_submit_script_stop((mano_session_t *)context);
}

static uint64_t room_script_feedback_generation(const void *context) {
    return mano_session_script_feedback_generation((mano_session_t *)context);
}

static mano_text_result_t room_script_feedback_text(const void *context) {
    return mano_session_script_feedback_text((mano_session_t *)context);
}

static const mano_item_definition_list_t *room_items(const void *context) {
    const mano_play_room_t *room =
        mano_session_room_const((mano_session_t *)context);

    return room != NULL ? &room->items : NULL;
}

static bool room_can_use_items(const void *context) {
    return mano_session_can_use_items((mano_session_t *)context);
}

static void room_submit_item_action(void *context, mano_item_action_kind_t kind,
                                    uint32_t item, uint32_t target) {
    mano_session_submit_item_action((mano_session_t *)context, kind, item,
                                    target);
}

static void room_submit_item_create(void *context,
                                    const mano_item_definition_t *entry) {
    mano_session_submit_item_create((mano_session_t *)context, entry);
}

static void room_submit_item_update(void *context,
                                    const mano_item_definition_t *entry) {
    mano_session_submit_item_update((mano_session_t *)context, entry);
}

static void room_submit_item_delete(void *context, uint32_t id) {
    mano_session_submit_item_delete((mano_session_t *)context, id);
}

static void room_submit_item_image(void *context, const char *source_path,
                                   size_t source_path_size) {
    mano_session_submit_item_image((mano_session_t *)context, source_path,
                                   source_path_size);
}

static mano_item_image_upload_t room_item_image_result(const void *context) {
    return mano_session_item_image_result((mano_session_t *)context);
}

static bool room_item_sync_pending(const void *context) {
    return mano_session_item_sync_pending((mano_session_t *)context);
}

static bool room_item_image_pending(const void *context) {
    return mano_session_item_image_pending((mano_session_t *)context);
}

static mano_item_admin_result_t room_item_result(const void *context) {
    return mano_session_item_result((mano_session_t *)context);
}

static uint64_t room_item_feedback_generation(const void *context) {
    return mano_session_item_feedback_generation((mano_session_t *)context);
}

static mano_text_result_t room_item_feedback_text(const void *context) {
    return mano_session_item_feedback_text((mano_session_t *)context);
}

static const mano_play_room_driver_vtable_t NET_ROOM_VTABLE = {
    .submit_preset = &room_submit_preset,
    .submit_broadcast = &room_submit_broadcast,
    .bots_available = &room_bots_available,
    .request_bot_list = &room_request_bot_list,
    .submit_bot_add = &room_submit_bot_add,
    .request_bot_history = &room_request_bot_history,
    .script_available = &room_script_available,
    .script_library = &room_script_library,
    .script_added = &room_script_added,
    .script_teleport_scenes = &room_script_teleport_scenes,
    .script_playing = &room_script_playing,
    .script_playing_name = &room_script_playing_name,
    .submit_script_add = &room_submit_script_add,
    .submit_script_remove = &room_submit_script_remove,
    .submit_script_play = &room_submit_script_play,
    .submit_script_stop = &room_submit_script_stop,
    .script_feedback_generation = &room_script_feedback_generation,
    .script_feedback_text = &room_script_feedback_text,
    .items = &room_items,
    .can_use_items = &room_can_use_items,
    .submit_item_action = &room_submit_item_action,
    .submit_item_create = &room_submit_item_create,
    .submit_item_update = &room_submit_item_update,
    .submit_item_delete = &room_submit_item_delete,
    .submit_item_image = &room_submit_item_image,
    .item_image_result = &room_item_image_result,
    .item_sync_pending = &room_item_sync_pending,
    .item_image_pending = &room_item_image_pending,
    .item_result = &room_item_result,
    .item_feedback_generation = &room_item_feedback_generation,
    .item_feedback_text = &room_item_feedback_text,
};

mano_play_net_driver_t *mano_play_net_driver_create(mano_session_t *session) {
    if (session == NULL) {
        return NULL;
    }

    mano_play_net_driver_t *driver = calloc(1U, sizeof(*driver));

    if (driver == NULL) {
        return NULL;
    }

    driver->session = session;

    driver->room = (mano_play_room_driver_t){
        .base =
            {
                .vtable = &NET_BASE_VTABLE,
                .context = session,
                .room = &driver->room,
            },

        .vtable = &NET_ROOM_VTABLE,
        .context = session,
    };

    driver->base = driver->room.base;
    return driver;
}

void mano_play_net_driver_destroy(mano_play_net_driver_t *driver) {
    free(driver);
}

mano_session_t *
mano_play_net_driver_session(const mano_play_net_driver_t *driver) {
    return driver != NULL ? driver->session : NULL;
}

mano_play_driver_t *
mano_play_net_driver_driver(mano_play_net_driver_t *driver) {
    return driver != NULL ? &driver->base : NULL;
}

mano_play_room_driver_t *
mano_play_net_driver_room_driver(mano_play_net_driver_t *driver) {
    return driver != NULL ? &driver->room : NULL;
}
