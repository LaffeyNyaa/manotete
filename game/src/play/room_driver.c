#include "manotete/game/play/room_driver.h"

#include <stdlib.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text_result_types.h"

void mano_play_script_entry_destroy(mano_play_script_entry_t *entry) {
    if (entry == NULL) {
        return;
    }

    free(entry->name);
    entry->name = NULL;
}

void mano_play_script_entry_list_destroy(mano_play_script_entry_list_t *list) {
    if (list == NULL) {
        return;
    }

    for (size_t i = 0; i < list->count; ++i) {
        mano_play_script_entry_destroy(&list->items[i]);
    }

    free(list->items);
    list->items = NULL;
    list->count = 0;
    list->capacity = 0;
}

#define ROOM_CALL(name)                                                        \
    (driver != NULL && driver->vtable != NULL && driver->vtable->name != NULL)

void mano_play_room_driver_submit_preset(const mano_play_room_driver_t *driver,
                                         size_t index) {
    if (ROOM_CALL(submit_preset)) {
        driver->vtable->submit_preset(driver->context, index);
    }
}

void mano_play_room_driver_submit_broadcast(
    const mano_play_room_driver_t *driver, const char *text, size_t text_size) {
    if (ROOM_CALL(submit_broadcast)) {
        driver->vtable->submit_broadcast(driver->context, text, text_size);
    }
}

bool mano_play_room_driver_bots_available(
    const mano_play_room_driver_t *driver) {
    return ROOM_CALL(bots_available) &&
           driver->vtable->bots_available(driver->context);
}

void mano_play_room_driver_request_bot_list(
    const mano_play_room_driver_t *driver) {
    if (ROOM_CALL(request_bot_list)) {
        driver->vtable->request_bot_list(driver->context);
    }
}

void mano_play_room_driver_submit_bot_add(const mano_play_room_driver_t *driver,
                                          uint32_t role_id) {
    if (ROOM_CALL(submit_bot_add)) {
        driver->vtable->submit_bot_add(driver->context, role_id);
    }
}

void mano_play_room_driver_request_bot_history(
    const mano_play_room_driver_t *driver,
    const mano_play_bot_history_ref_t *request) {
    if (ROOM_CALL(request_bot_history)) {
        driver->vtable->request_bot_history(driver->context, request);
    }
}

bool mano_play_room_driver_script_available(
    const mano_play_room_driver_t *driver) {
    return ROOM_CALL(script_available) &&
           driver->vtable->script_available(driver->context);
}

void mano_play_room_driver_script_library(const mano_play_room_driver_t *driver,
                                          mano_play_text_list_t *out) {
    if (out != NULL) {
        out->items = NULL;
        out->count = 0;
        out->capacity = 0;
    }

    if (ROOM_CALL(script_library)) {
        driver->vtable->script_library(driver->context, out);
    }
}

void mano_play_room_driver_script_added(const mano_play_room_driver_t *driver,
                                        mano_play_script_entry_list_t *out) {
    if (out != NULL) {
        out->items = NULL;
        out->count = 0;
        out->capacity = 0;
    }

    if (ROOM_CALL(script_added)) {
        driver->vtable->script_added(driver->context, out);
    }
}

void mano_play_room_driver_script_teleport_scenes(
    const mano_play_room_driver_t *driver, mano_play_text_list_t *out) {
    if (out != NULL) {
        out->items = NULL;
        out->count = 0;
        out->capacity = 0;
    }

    if (ROOM_CALL(script_teleport_scenes)) {
        driver->vtable->script_teleport_scenes(driver->context, out);
    }
}

bool mano_play_room_driver_script_playing(
    const mano_play_room_driver_t *driver) {
    return ROOM_CALL(script_playing) &&
           driver->vtable->script_playing(driver->context);
}

mano_text_result_t mano_play_room_driver_script_playing_name(
    const mano_play_room_driver_t *driver) {
    if (!ROOM_CALL(script_playing_name)) {
        return (mano_text_result_t){MANO_ERR_INVALID, NULL};
    }

    return driver->vtable->script_playing_name(driver->context);
}

void mano_play_room_driver_submit_script_add(
    const mano_play_room_driver_t *driver, const char *name, size_t name_size) {
    if (ROOM_CALL(submit_script_add)) {
        driver->vtable->submit_script_add(driver->context, name, name_size);
    }
}

void mano_play_room_driver_submit_script_remove(
    const mano_play_room_driver_t *driver, const char *name, size_t name_size) {
    if (ROOM_CALL(submit_script_remove)) {
        driver->vtable->submit_script_remove(driver->context, name, name_size);
    }
}

void mano_play_room_driver_submit_script_play(
    const mano_play_room_driver_t *driver, const char *name, size_t name_size,
    bool has_teleport_scene, int teleport_scene) {
    if (ROOM_CALL(submit_script_play)) {
        driver->vtable->submit_script_play(driver->context, name, name_size,
                                           has_teleport_scene, teleport_scene);
    }
}

void mano_play_room_driver_submit_script_stop(
    const mano_play_room_driver_t *driver) {
    if (ROOM_CALL(submit_script_stop)) {
        driver->vtable->submit_script_stop(driver->context);
    }
}

uint64_t mano_play_room_driver_script_feedback_generation(
    const mano_play_room_driver_t *driver) {
    return ROOM_CALL(script_feedback_generation)
               ? driver->vtable->script_feedback_generation(driver->context)
               : 0ULL;
}

mano_text_result_t mano_play_room_driver_script_feedback_text(
    const mano_play_room_driver_t *driver) {
    if (!ROOM_CALL(script_feedback_text)) {
        return (mano_text_result_t){MANO_ERR_INVALID, NULL};
    }

    return driver->vtable->script_feedback_text(driver->context);
}

const mano_item_definition_list_t *
mano_play_room_driver_items(const mano_play_room_driver_t *driver) {
    return ROOM_CALL(items) ? driver->vtable->items(driver->context) : NULL;
}

bool mano_play_room_driver_can_use_items(
    const mano_play_room_driver_t *driver) {
    return ROOM_CALL(can_use_items) &&
           driver->vtable->can_use_items(driver->context);
}

void mano_play_room_driver_submit_item_action(
    const mano_play_room_driver_t *driver, mano_item_action_kind_t kind,
    uint32_t item, uint32_t target) {
    if (ROOM_CALL(submit_item_action)) {
        driver->vtable->submit_item_action(driver->context, kind, item, target);
    }
}

void mano_play_room_driver_submit_item_create(
    const mano_play_room_driver_t *driver,
    const mano_item_definition_t *entry) {
    if (ROOM_CALL(submit_item_create)) {
        driver->vtable->submit_item_create(driver->context, entry);
    }
}

void mano_play_room_driver_submit_item_update(
    const mano_play_room_driver_t *driver,
    const mano_item_definition_t *entry) {
    if (ROOM_CALL(submit_item_update)) {
        driver->vtable->submit_item_update(driver->context, entry);
    }
}

void mano_play_room_driver_submit_item_delete(
    const mano_play_room_driver_t *driver, uint32_t id) {
    if (ROOM_CALL(submit_item_delete)) {
        driver->vtable->submit_item_delete(driver->context, id);
    }
}

void mano_play_room_driver_submit_item_image(
    const mano_play_room_driver_t *driver, const char *source_path,
    size_t source_path_size) {
    if (ROOM_CALL(submit_item_image)) {
        driver->vtable->submit_item_image(driver->context, source_path,
                                          source_path_size);
    }
}

mano_item_image_upload_t
mano_play_room_driver_item_image_result(const mano_play_room_driver_t *driver) {
    if (ROOM_CALL(item_image_result)) {
        return driver->vtable->item_image_result(driver->context);
    }

    return (mano_item_image_upload_t){0};
}

bool mano_play_room_driver_item_sync_pending(
    const mano_play_room_driver_t *driver) {
    return ROOM_CALL(item_sync_pending) &&
           driver->vtable->item_sync_pending(driver->context);
}

bool mano_play_room_driver_item_image_pending(
    const mano_play_room_driver_t *driver) {
    return ROOM_CALL(item_image_pending) &&
           driver->vtable->item_image_pending(driver->context);
}

mano_item_admin_result_t
mano_play_room_driver_item_result(const mano_play_room_driver_t *driver) {
    if (ROOM_CALL(item_result)) {
        return driver->vtable->item_result(driver->context);
    }

    return (mano_item_admin_result_t){0};
}

uint64_t mano_play_room_driver_item_feedback_generation(
    const mano_play_room_driver_t *driver) {
    return ROOM_CALL(item_feedback_generation)
               ? driver->vtable->item_feedback_generation(driver->context)
               : 0ULL;
}

mano_text_result_t mano_play_room_driver_item_feedback_text(
    const mano_play_room_driver_t *driver) {
    if (!ROOM_CALL(item_feedback_text)) {
        return (mano_text_result_t){MANO_ERR_INVALID, NULL};
    }

    return driver->vtable->item_feedback_text(driver->context);
}

#undef ROOM_CALL

#define BASE_CALL(name)                                                        \
    (driver != NULL && driver->vtable != NULL && driver->vtable->name != NULL)

bool mano_play_driver_observer_mode(const mano_play_driver_t *driver) {
    return BASE_CALL(observer_mode) &&
           driver->vtable->observer_mode(driver->context);
}

bool mano_play_driver_can_speak(const mano_play_driver_t *driver) {
    return BASE_CALL(can_speak) && driver->vtable->can_speak(driver->context);
}

uint32_t mano_play_driver_cooldown_remaining(const mano_play_driver_t *driver,
                                             uint64_t now_ms) {
    return BASE_CALL(cooldown_remaining)
               ? driver->vtable->cooldown_remaining(driver->context, now_ms)
               : 0U;
}

void mano_play_driver_submit_chat(const mano_play_driver_t *driver,
                                  const char *text, size_t text_size,
                                  mano_tts_tone_t tone) {
    if (BASE_CALL(submit_chat)) {
        driver->vtable->submit_chat(driver->context, text, text_size, tone);
    }
}

void mano_play_driver_submit_move(const mano_play_driver_t *driver, int scene) {
    if (BASE_CALL(submit_move)) {
        driver->vtable->submit_move(driver->context, scene);
    }
}

void mano_play_driver_submit_stand(const mano_play_driver_t *driver,
                                   uint32_t target) {
    if (BASE_CALL(submit_stand)) {
        driver->vtable->submit_stand(driver->context, target);
    }
}

void mano_play_driver_submit_expression(const mano_play_driver_t *driver,
                                        uint32_t index) {
    if (BASE_CALL(submit_expression)) {
        driver->vtable->submit_expression(driver->context, index);
    }
}

void mano_play_driver_submit_teleport(const mano_play_driver_t *driver,
                                      uint32_t target) {
    if (BASE_CALL(submit_teleport)) {
        driver->vtable->submit_teleport(driver->context, target);
    }
}

bool mano_play_driver_admin_available(const mano_play_driver_t *driver) {
    return BASE_CALL(admin_available) &&
           driver->vtable->admin_available(driver->context);
}

void mano_play_driver_submit_admin_login(const mano_play_driver_t *driver,
                                         const char *password,
                                         size_t password_size) {
    if (BASE_CALL(submit_admin_login)) {
        driver->vtable->submit_admin_login(driver->context, password,
                                           password_size);
    }
}

void mano_play_driver_submit_kick(const mano_play_driver_t *driver,
                                  uint32_t target) {
    if (BASE_CALL(submit_kick)) {
        driver->vtable->submit_kick(driver->context, target);
    }
}

bool mano_play_driver_history_voice_available(const mano_play_driver_t *driver,
                                              uint32_t utterance) {
    return BASE_CALL(history_voice_available) &&
           driver->vtable->history_voice_available(driver->context, utterance);
}

void mano_play_driver_play_history_voice(const mano_play_driver_t *driver,
                                         uint32_t utterance) {
    if (BASE_CALL(play_history_voice)) {
        driver->vtable->play_history_voice(driver->context, utterance);
    }
}

void mano_play_driver_stop_history_voice(const mano_play_driver_t *driver) {
    if (BASE_CALL(stop_history_voice)) {
        driver->vtable->stop_history_voice(driver->context);
    }
}

bool mano_play_driver_history_voice_playing(const mano_play_driver_t *driver) {
    return BASE_CALL(history_voice_playing) &&
           driver->vtable->history_voice_playing(driver->context);
}

mano_text_result_t
mano_play_driver_item_image_path(const mano_play_driver_t *driver,
                                 const uint8_t hash[MANO_ITEM_HASH_SIZE]) {
    if (!BASE_CALL(item_image_path)) {
        return (mano_text_result_t){MANO_ERR_INVALID, NULL};
    }

    return driver->vtable->item_image_path(driver->context, hash);
}

mano_play_room_driver_t *
mano_play_driver_as_room_driver(const mano_play_driver_t *driver) {
    return driver != NULL ? driver->room : NULL;
}

#undef BASE_CALL
