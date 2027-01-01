#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "manotete/engine/core/status.h"
#include "manotete/game/item/item.h"
#include "manotete/game/item/item_labels.h"
#include "manotete/game/play/presentation.h"
#include "manotete/game/play/room.h"
#include "manotete/game/play/room_history_panel.h"
#include "manotete/game/play/room_runtime.h"

static bool drawn_as_card(const mano_item_action_event_t *event) {
    if (event->kind == MANO_ITEM_ACTION_SHOW &&
        event->view == MANO_ITEM_ACTION_VIEW_ROOM) {
        return event->has_image;
    }

    if (event->kind == MANO_ITEM_ACTION_GIVE &&
        event->view == MANO_ITEM_ACTION_VIEW_TARGET) {
        return event->has_image;
    }

    return false;
}

static void item_display_destroy(mano_play_item_show_t *display) {
    free(display->item_name);
    free(display->item_description);
    free(display->actor_name);
    display->item_name = NULL;
    display->item_description = NULL;
    display->actor_name = NULL;
}

static void item_definition_destroy(mano_item_definition_t *definition) {
    free(definition->name);
    free(definition->description);
    definition->name = NULL;
    definition->description = NULL;
    mano_item_location_destroy(&definition->where);
}

mano_status_t
mano_play_room_apply_item_list(mano_play_room_t *room,
                               const mano_item_definition_t *items,
                               size_t item_count) {
    if (room == NULL || (items == NULL && item_count != 0U)) {
        return MANO_ERR_INVALID;
    }

    for (size_t i = 0; i < room->items.count; ++i) {
        item_definition_destroy(&room->items.items[i]);
    }

    free(room->items.items);
    room->items.items = NULL;
    room->items.count = 0;
    room->items.capacity = 0;

    if (item_count == 0U) {
        return MANO_OK;
    }

    mano_item_definition_t *copy =
        calloc(item_count, sizeof(mano_item_definition_t));

    if (copy == NULL) {
        return MANO_ERR_ALLOC;
    }

    room->items.items = copy;
    room->items.capacity = item_count;

    for (size_t i = 0; i < item_count; ++i) {
        const mano_item_definition_t *from = &items[i];
        mano_item_definition_t *to = &copy[room->items.count];

        *to = *from;
        to->name = NULL;
        to->description = NULL;
        memset(&to->where, 0, sizeof(to->where));

        (void)mano_play_set_text(&to->name, from->name,
                                 from->name != NULL ? strlen(from->name) : 0U);

        (void)mano_play_set_text(
            &to->description, from->description,
            from->description != NULL ? strlen(from->description) : 0U);

        if (from->where.kind == MANO_ITEM_LOCATION_SCENE) {
            (void)mano_item_location_at_scene(&to->where, from->where.scene);
        } else if (from->where.kind == MANO_ITEM_LOCATION_PLAYER) {
            const mano_item_player_key_t key = {
                .uuid = from->where.player_uuid,
                .uuid_size = from->where.player_uuid != NULL
                                 ? strlen(from->where.player_uuid)
                                 : 0U,
                .nickname = from->where.nickname,
                .nickname_size = from->where.nickname != NULL
                                     ? strlen(from->where.nickname)
                                     : 0U,
                .character_name = from->where.character_name,
                .character_name_size = from->where.character_name != NULL
                                           ? strlen(from->where.character_name)
                                           : 0U,
            };

            (void)mano_item_location_at_player(&to->where, &key);
        } else if (from->where.kind == MANO_ITEM_LOCATION_UNIQUE_ROLE) {
            const mano_item_role_key_t key = {
                .character_id = from->where.character_id,
                .character_id_size = from->where.character_id != NULL
                                         ? strlen(from->where.character_id)
                                         : 0U,
                .name = from->where.character_name,
                .name_size = from->where.character_name != NULL
                                 ? strlen(from->where.character_name)
                                 : 0U,
            };

            (void)mano_item_location_at_role(&to->where, &key);
        }

        ++room->items.count;
    }

    return MANO_OK;
}

void mano_play_room_apply_item_delete(mano_play_room_t *room, uint32_t id) {
    if (room == NULL) {
        return;
    }

    for (size_t i = 0; i < room->items.count;) {
        if (room->items.items[i].id == id) {
            item_definition_destroy(&room->items.items[i]);

            memmove(&room->items.items[i], &room->items.items[i + 1U],
                    (room->items.count - i - 1U) *
                        sizeof(mano_item_definition_t));

            --room->items.count;
            continue;
        }

        ++i;
    }

    if (room->item_display.active && room->item_display.item_id == id) {
        room->item_display.active = false;
    }
}

mano_status_t
mano_play_room_handle_item_event(mano_play_room_t *room,
                                 const mano_item_action_event_t *event) {
    if (room == NULL || event == NULL) {
        return MANO_ERR_INVALID;
    }

    int32_t listener_scene = 0;

    const bool has_listener_scene =
        mano_play_room_current_scene(room, &listener_scene);

    if (event->kind == MANO_ITEM_ACTION_SHOW &&
        event->view == MANO_ITEM_ACTION_VIEW_ROOM && has_listener_scene &&
        event->scene != listener_scene) {
        return MANO_OK;
    }

    const mano_text_result_t line = mano_item_event_text(event);

    if (line.status != MANO_OK) {
        return line.status;
    }

    const mano_status_t status = mano_play_room_push_system_line(
        room, line.text, line.text != NULL ? strlen(line.text) : 0U);

    free(line.text);

    if (status != MANO_OK || !drawn_as_card(event)) {
        return status;
    }

    item_display_destroy(&room->item_display);
    room->item_display = (mano_play_item_show_t){0};
    room->item_display.active = true;
    room->item_display.item_id = event->item;
    room->item_display.actor = event->actor;
    room->item_display.has_image = event->has_image;

    memcpy(room->item_display.image_hash, event->image_hash.bytes,
           sizeof(room->item_display.image_hash));

    room->item_display.image_size = event->image_size;
    room->item_display.start_ticks = (uint64_t)SDL_GetTicks();

    const mano_text_result_t item_name = mano_play_sanitize_room_text(
        event->item_name,
        event->item_name != NULL ? strlen(event->item_name) : 0U);

    const mano_text_result_t item_description = mano_play_sanitize_room_text(
        event->item_description,
        event->item_description != NULL ? strlen(event->item_description) : 0U);

    const mano_text_result_t actor_name = mano_play_sanitize_room_text(
        event->actor_name,
        event->actor_name != NULL ? strlen(event->actor_name) : 0U);

    room->item_display.item_name = item_name.text;
    room->item_display.item_description = item_description.text;
    room->item_display.actor_name = actor_name.text;
    ++room->item_display_generation;
    return MANO_OK;
}

float mano_play_room_item_show_progress(const mano_play_room_t *room,
                                        uint64_t now_ms) {
    if (room == NULL || !room->item_display.active ||
        room->item_display.start_ticks == 0ULL) {
        return 0.0F;
    }

    if (now_ms <= room->item_display.start_ticks) {
        return 0.0F;
    }

    const uint64_t elapsed = now_ms - room->item_display.start_ticks;

    if (elapsed >= MANO_PLAY_ITEM_SHOW_DURATION_MS) {
        return 1.0F;
    }

    return (float)elapsed / (float)MANO_PLAY_ITEM_SHOW_DURATION_MS;
}

mano_status_t mano_play_room_held_items(const mano_play_room_t *room,
                                        uint32_t player_id,
                                        const char *player_uuid,
                                        size_t player_uuid_size,
                                        mano_item_index_list_t *out) {
    if (out != NULL) {
        out->items = NULL;
        out->count = 0;
        out->capacity = 0;
    }

    if (room == NULL || out == NULL ||
        (player_uuid == NULL && player_uuid_size != 0U)) {
        return MANO_ERR_INVALID;
    }

    const mano_play_player_t *holder =
        mano_play_room_player_by_id_const(room, player_id);

    if (holder == NULL) {
        return MANO_OK;
    }

    size_t nick_size = 0U;
    size_t char_id_size = 0U;
    size_t char_name_size = 0U;

    const char *nick = mano_wire_text(holder->info.nickname,
                                      MANO_NET_NAME_CAPACITY, &nick_size);

    const char *char_id = mano_wire_text(holder->info.character_id,
                                         MANO_NET_ID_CAPACITY, &char_id_size);

    const char *char_name = mano_wire_text(
        holder->info.character_name, MANO_NET_NAME_CAPACITY, &char_name_size);

    const mano_item_holder_identity_t identity = {
        .uuid = player_uuid,
        .uuid_size = player_uuid_size,
        .nickname = nick,
        .nickname_size = nick_size,
        .character_id = char_id,
        .character_id_size = char_id_size,
        .character_name = char_name,
        .character_name_size = char_name_size,
    };

    return mano_item_held_indices(room->items.items, room->items.count,
                                  &identity, out);
}
