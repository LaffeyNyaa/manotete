#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/game/play/presentation.h"
#include "manotete/game/play/room.h"
#include "manotete/game/play/room_history_panel.h"
#include "manotete/game/play/room_presence_notices.h"
#include "manotete/game/play/room_runtime.h"

#include "locales_embedded.h"

static bool present_in(const mano_play_player_t *members, size_t count,
                       uint32_t id) {
    for (size_t i = 0; i < count; ++i) {
        if (members[i].info.id == id) {
            return true;
        }
    }

    return false;
}

void mano_play_room_push_notice(mano_play_room_t *room, const char *text,
                                size_t text_size) {
    if (room == NULL || (text == NULL && text_size != 0U)) {
        return;
    }

    if (room->notices.count >= MANO_PLAY_NOTICE_QUEUE_LIMIT) {
        mano_play_notice_destroy(&room->notices.items[0]);

        memmove(&room->notices.items[0], &room->notices.items[1],
                (room->notices.count - 1U) * sizeof(mano_play_notice_t));

        --room->notices.count;
    }

    if (room->notices.count == room->notices.capacity) {
        const size_t capacity =
            room->notices.capacity == 0U ? 8U : room->notices.capacity * 2U;

        mano_play_notice_t *items =
            realloc(room->notices.items, capacity * sizeof(mano_play_notice_t));

        if (items == NULL) {
            return;
        }

        room->notices.items = items;
        room->notices.capacity = capacity;
    }

    mano_play_notice_t *event = &room->notices.items[room->notices.count];
    event->generation = ++room->notice_generation;
    event->text = NULL;

    if (mano_play_set_text(&event->text, text, text_size) == MANO_OK) {
        ++room->notices.count;
    }
}

void mano_play_room_presence_notice(mano_play_room_t *room,
                                    const mano_message_player_t *info,
                                    const char *key, size_t key_size,
                                    bool character) {
    if (room == NULL || info == NULL) {
        return;
    }

    (void)key_size;

    const mano_text_result_t name =
        mano_play_room_presence_notices_notice_name(info, character);

    if (name.status != MANO_OK) {
        return;
    }

    const mano_locale_t *locale = mano_locale_instance();

    const mano_text_result_t message =
        mano_locale_format(locale, key, name.text != NULL ? name.text : "");

    free(name.text);

    if (message.status == MANO_OK) {
        mano_play_room_push_notice(room, message.text,
                                   message.text != NULL ? strlen(message.text)
                                                        : 0U);
    }

    free(message.text);
}

void mano_play_room_speech_notice(mano_play_room_t *room, const char *name,
                                  size_t name_size, const char *text,
                                  size_t text_size) {
    const mano_locale_t *locale = mano_locale_instance();
    char *name_copy = NULL;
    char *text_copy = NULL;

    if (mano_play_set_text(&name_copy, name, name_size) != MANO_OK ||
        mano_play_set_text(&text_copy, text, text_size) != MANO_OK) {
        free(name_copy);
        free(text_copy);
        return;
    }

    const mano_text_result_t message = mano_locale_format(
        locale, mano_i18n_embedded_key_playNoticeSpeech, name_copy, text_copy);

    free(name_copy);
    free(text_copy);

    if (message.status == MANO_OK) {
        mano_play_room_push_notice(room, message.text,
                                   message.text != NULL ? strlen(message.text)
                                                        : 0U);
    }

    free(message.text);
}

void mano_play_room_emit_room_notices(
    mano_play_room_t *room, const mano_play_room_member_lists_t *members,
    bool has_local_scene, int32_t local_scene) {
    if (room == NULL || members == NULL) {
        return;
    }

    // The first state of a playback has no earlier one to compare against, so
    // every recorded member would otherwise look like a fresh join.
    if (members->previous_count == 0U) {
        return;
    }

    for (size_t i = 0; i < members->updated_count; ++i) {
        const mano_play_player_t *member = &members->updated[i];

        if (member->info.id == room->self_id ||
            member->info.virtual_role != 0 || member->info.observer != 0) {
            continue;
        }

        mano_play_room_presence_notices_update_member_notice(
            room, member, members->previous, members->previous_count,
            has_local_scene, local_scene);
    }

    for (size_t i = 0; i < members->previous_count; ++i) {
        const mano_play_player_t *old = &members->previous[i];

        if (old->info.id == room->self_id || old->info.virtual_role != 0 ||
            old->info.observer != 0 ||
            present_in(members->updated, members->updated_count,
                       old->info.id)) {
            continue;
        }

        mano_play_room_presence_notice(
            room, &old->info, mano_i18n_embedded_key_playNoticeDisconnected,
            strlen(mano_i18n_embedded_key_playNoticeDisconnected), false);
    }
}
