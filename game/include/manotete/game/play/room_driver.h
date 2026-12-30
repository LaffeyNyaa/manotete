#ifndef MANO_GAME_PLAY_ROOM_DRIVER_H
#define MANO_GAME_PLAY_ROOM_DRIVER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/core/text_result_types.h"
#include "manotete/game/item/item.h"
#include "manotete/game/play/driver.h"
#include "manotete/game/play/driver_types.h"
#include "manotete/game/play/room_driver_types.h"
#include "manotete/game/play/room_runtime.h"
#include "manotete/game/play/room_types.h"

void mano_play_room_driver_submit_preset(const mano_play_room_driver_t *driver,
                                         size_t index);

void mano_play_room_driver_submit_broadcast(
    const mano_play_room_driver_t *driver, const char *text, size_t text_size);

bool mano_play_room_driver_bots_available(
    const mano_play_room_driver_t *driver);

void mano_play_room_driver_request_bot_list(
    const mano_play_room_driver_t *driver);

void mano_play_room_driver_submit_bot_add(const mano_play_room_driver_t *driver,
                                          uint32_t role_id);

void mano_play_room_driver_request_bot_history(
    const mano_play_room_driver_t *driver,
    const mano_play_bot_history_ref_t *request);

bool mano_play_room_driver_script_available(
    const mano_play_room_driver_t *driver);

void mano_play_room_driver_script_library(const mano_play_room_driver_t *driver,
                                          mano_play_text_list_t *out);

void mano_play_room_driver_script_added(const mano_play_room_driver_t *driver,
                                        mano_play_script_entry_list_t *out);

void mano_play_room_driver_script_teleport_scenes(
    const mano_play_room_driver_t *driver, mano_play_text_list_t *out);

bool mano_play_room_driver_script_playing(
    const mano_play_room_driver_t *driver);

mano_text_result_t mano_play_room_driver_script_playing_name(
    const mano_play_room_driver_t *driver);

void mano_play_room_driver_submit_script_add(
    const mano_play_room_driver_t *driver, const char *name, size_t name_size);

void mano_play_room_driver_submit_script_remove(
    const mano_play_room_driver_t *driver, const char *name, size_t name_size);

void mano_play_room_driver_submit_script_play(
    const mano_play_room_driver_t *driver, const char *name, size_t name_size,
    bool has_teleport_scene, int teleport_scene);

void mano_play_room_driver_submit_script_stop(
    const mano_play_room_driver_t *driver);

uint64_t mano_play_room_driver_script_feedback_generation(
    const mano_play_room_driver_t *driver);

mano_text_result_t mano_play_room_driver_script_feedback_text(
    const mano_play_room_driver_t *driver);

const mano_item_definition_list_t *
mano_play_room_driver_items(const mano_play_room_driver_t *driver);

bool mano_play_room_driver_can_use_items(const mano_play_room_driver_t *driver);

void mano_play_room_driver_submit_item_action(
    const mano_play_room_driver_t *driver, mano_item_action_kind_t kind,
    uint32_t item, uint32_t target);

void mano_play_room_driver_submit_item_create(
    const mano_play_room_driver_t *driver, const mano_item_definition_t *entry);

void mano_play_room_driver_submit_item_update(
    const mano_play_room_driver_t *driver, const mano_item_definition_t *entry);

void mano_play_room_driver_submit_item_delete(
    const mano_play_room_driver_t *driver, uint32_t id);

void mano_play_room_driver_submit_item_image(
    const mano_play_room_driver_t *driver, const char *source_path,
    size_t source_path_size);

mano_item_image_upload_t
mano_play_room_driver_item_image_result(const mano_play_room_driver_t *driver);

bool mano_play_room_driver_item_sync_pending(
    const mano_play_room_driver_t *driver);

bool mano_play_room_driver_item_image_pending(
    const mano_play_room_driver_t *driver);

mano_item_admin_result_t
mano_play_room_driver_item_result(const mano_play_room_driver_t *driver);

uint64_t mano_play_room_driver_item_feedback_generation(
    const mano_play_room_driver_t *driver);

mano_text_result_t
mano_play_room_driver_item_feedback_text(const mano_play_room_driver_t *driver);

#endif // MANO_GAME_PLAY_ROOM_DRIVER_H
