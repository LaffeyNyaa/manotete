#include "manotete/game/play/room_presence_notices.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text_result_types.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/game/net/protocol.h"
#include "manotete/game/play/room.h"
#include "manotete/game/play/room_history_panel.h"
#include "manotete/game/play/room_runtime.h"

#include "locales_embedded.h"

static mano_text_result_t scene_name(const mano_play_room_t *room,
                                     bool has_index, int32_t index) {
    if (!has_index || index < 0 || (size_t)index >= room->map.scenes.count) {
        return (mano_text_result_t){MANO_OK, NULL};
    }

    const char *name = room->map.scenes.items[index].name;
    char *copy = NULL;

    const mano_status_t status =
        mano_play_set_text(&copy, name, name != NULL ? strlen(name) : 0U);

    return (mano_text_result_t){status, copy};
}

static const mano_play_player_t *
previous_member(const mano_play_player_t *previous, size_t count, uint32_t id) {
    for (size_t i = 0; i < count; ++i) {
        if (previous[i].info.id == id) {
            return &previous[i];
        }
    }

    return NULL;
}

mano_text_result_t
mano_play_room_presence_notices_notice_name(const mano_message_player_t *info,
                                            bool character) {
    if (info == NULL) {
        return (mano_text_result_t){MANO_ERR_INVALID, NULL};
    }

    size_t size = 0U;

    const char *wire = NULL;

    if (character) {
        wire =
            mano_wire_text(info->character_name, MANO_NET_NAME_CAPACITY, &size);

        if (size == 0U) {
            wire = NULL;
        }
    }

    if (wire == NULL) {
        wire = mano_wire_text(info->nickname, MANO_NET_NAME_CAPACITY, &size);
    }

    char *copy = malloc(size + 1U);

    if (copy == NULL) {
        return (mano_text_result_t){MANO_ERR_ALLOC, NULL};
    }

    if (size != 0U) {
        memcpy(copy, wire, size);
    }

    copy[size] = '\0';
    return (mano_text_result_t){MANO_OK, copy};
}

void mano_play_room_presence_notices_update_member_notice(
    mano_play_room_t *room, const mano_play_player_t *speaker,
    const mano_play_player_t *previous, size_t previous_count,
    bool has_local_scene, int32_t local_scene) {
    if (room == NULL || speaker == NULL) {
        return;
    }

    const mano_play_player_t *old =
        previous_member(previous, previous_count, speaker->info.id);

    if (old == NULL) {
        mano_play_room_presence_notice(
            room, &speaker->info, mano_i18n_embedded_key_playNoticeConnected,
            strlen(mano_i18n_embedded_key_playNoticeConnected), false);

        return;
    }

    if (!has_local_scene || speaker->info.in_game == 0) {
        return;
    }

    const bool now_local = speaker->info.scene == local_scene;

    const bool was_local =
        old->info.in_game != 0 && old->info.scene == local_scene;

    if (now_local && !was_local) {
        mano_play_room_presence_notice(
            room, &speaker->info, mano_i18n_embedded_key_playNoticeArrived,
            strlen(mano_i18n_embedded_key_playNoticeArrived), true);

        return;
    }

    if (!was_local || now_local) {
        return;
    }

    const bool has_scene = speaker->info.scene >= 0;

    const mano_text_result_t destination =
        scene_name(room, has_scene, speaker->info.scene);

    if (destination.status != MANO_OK || destination.text == NULL) {
        free(destination.text);
        return;
    }

    const mano_text_result_t name =
        mano_play_room_presence_notices_notice_name(&speaker->info, true);

    if (name.status == MANO_OK) {
        const mano_locale_t *locale = mano_locale_instance();

        const mano_text_result_t message = mano_locale_format(
            locale, mano_i18n_embedded_key_playNoticeWentTo,
            name.text != NULL ? name.text : "", destination.text);

        if (message.status == MANO_OK) {
            mano_play_room_push_notice(
                room, message.text,
                message.text != NULL ? strlen(message.text) : 0U);
        }

        free(message.text);
    }

    free(name.text);
    free(destination.text);
}
