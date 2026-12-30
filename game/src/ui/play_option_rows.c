#include "manotete/game/ui/play_option_rows.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/text.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/game/data/tone.h"
#include "manotete/game/play/room.h"
#include "manotete/game/play/rules.h"
#include "manotete/game/ui/play_shared.h"
#include "manotete/game/ui/play_view.h"
#include "manotete/game/ui/ui_text.h"

static bool play_rows_append(mano_play_menu_option_list_t *rows,
                             const char *label, size_t size,
                             mano_widget_id_t id,
                             mano_play_menu_option_kind_t kind, bool enabled,
                             uint32_t value) {
    if (rows->count >= rows->capacity) {
        size_t next = rows->capacity != 0U ? rows->capacity : 8U;

        while (next <= rows->count) {
            next *= 2U;
        }

        mano_play_menu_option_row_t *items =
            realloc(rows->items, next * sizeof(*items));

        if (items == NULL) {
            return false;
        }

        rows->items = items;
        rows->capacity = next;
    }

    char *copy = mano_ui_text_duplicate(label, size);

    if (copy == NULL) {
        return false;
    }

    rows->items[rows->count++] = (mano_play_menu_option_row_t){
        .label = copy,
        .id = id,
        .kind = kind,
        .enabled = enabled,
        .value = value,
        .text_width = 0.0F,
    };

    return true;
}

static bool play_rows_append_tr(mano_play_menu_option_list_t *rows,
                                const char *key, bool enabled) {
    const char *label = mano_play_tr(key);

    return play_rows_append(
        rows, label, strlen(label),
        mano_widget_key("play-option-none", sizeof("play-option-none") - 1U),
        MANO_PLAY_MENU_OPTION_NONE, enabled, 0U);
}

static const char *play_character_label(const mano_play_player_t *player,
                                        size_t *size) {
    if (player->character.name != NULL && player->character.name[0] != '\0') {
        *size = strlen(player->character.name);
        return player->character.name;
    }

    *size = mano_text_length(player->info.character_name,
                             sizeof(player->info.character_name));

    return player->info.character_name;
}

void mano_play_option_rows_build_move(const mano_play_room_t *room,
                                      mano_play_menu_option_list_t *rows) {
    int32_t scene = 0;

    if (mano_play_room_current_scene(room, &scene) &&
        (size_t)scene < room->map.scenes.count) {
        const mano_play_scene_t *entry = &room->map.scenes.items[scene];

        for (size_t index = 0U; index < entry->adjacent.count; ++index) {
            const int target = entry->adjacent.items[index];

            if (target < 0 || (size_t)target >= room->map.scenes.count) {
                continue;
            }

            const char *label = room->map.scenes.items[target].name;

            (void)play_rows_append(
                rows, label != NULL ? label : "",
                label != NULL ? strlen(label) : 0U,
                mano_widget_key_index("play-move-option",
                                      sizeof("play-move-option") - 1U,
                                      (size_t)target),
                MANO_PLAY_MENU_OPTION_MOVE, true, (uint32_t)target);
        }
    }

    if (rows->count == 0U) {
        (void)play_rows_append_tr(rows, "sceneNoAdjacent", false);
    }
}

void mano_play_option_rows_build_stand(const mano_play_room_t *room,
                                       mano_play_menu_option_list_t *rows) {
    const mano_play_player_t *self = mano_play_room_self_const(room);

    if (self == NULL) {
        (void)play_rows_append_tr(rows, "playNoCharacters", false);
        return;
    }

    const uint32_t self_key = mano_play_room_group_key(self);
    const bool alone = mano_play_room_group_size(room, self_key) <= 1U;
    const char *stand_alone = mano_play_tr("playStandAlone");

    (void)play_rows_append(
        rows, stand_alone, strlen(stand_alone),
        mano_widget_key_index("play-stand-option",
                              sizeof("play-stand-option") - 1U, 0U),
        MANO_PLAY_MENU_OPTION_STAND, !alone, 0U);

    for (size_t index = 0U; index < room->players.count; ++index) {
        const mano_play_player_t *player = &room->players.items[index];

        // An observer is invisible to everybody and stands nowhere, so a row
        // for it would carry an empty character name and lead to an empty
        // group.
        if (!mano_play_standing_counts(&player->info) ||
            player->info.id == self->info.id ||
            player->info.scene != self->info.scene) {
            continue;
        }

        if (mano_play_room_group_size(room, mano_play_room_group_key(player)) >=
            3U) {
            continue;
        }

        size_t label_size = 0U;
        const char *label = play_character_label(player, &label_size);

        (void)play_rows_append(
            rows, label, label_size,
            mano_widget_key_index("play-stand-option",
                                  sizeof("play-stand-option") - 1U,
                                  player->info.id),
            MANO_PLAY_MENU_OPTION_STAND,
            !mano_play_room_same_group(self, player), player->info.id);
    }
}

void mano_play_option_rows_build_expression(
    const mano_play_room_t *room, mano_play_menu_option_list_t *rows) {
    const mano_play_player_t *self = mano_play_room_self_const(room);

    if (self == NULL || self->character.expressions.count == 0U) {
        (void)play_rows_append_tr(rows, "expressionNone", false);
        return;
    }

    const uint32_t active = mano_play_rules_current_expression(self);

    for (size_t index = 0U; index < self->character.expressions.count;
         ++index) {
        const char *label = self->character.expressions.items[index].name;

        (void)play_rows_append(
            rows, label != NULL ? label : "",
            label != NULL ? strlen(label) : 0U,
            mano_widget_key_index("play-expression-option",
                                  sizeof("play-expression-option") - 1U, index),
            MANO_PLAY_MENU_OPTION_EXPRESSION, (uint32_t)index != active,
            (uint32_t)index);
    }
}

void mano_play_option_rows_build_preset(const mano_play_room_t *room,
                                        mano_play_menu_option_list_t *rows) {
    const mano_play_player_t *self = mano_play_room_self_const(room);

    if (self == NULL) {
        return;
    }

    for (size_t index = 0U; index < self->character.presets.count; ++index) {
        const char *label = self->character.presets.items[index].name;

        (void)play_rows_append(
            rows, label != NULL ? label : "",
            label != NULL ? strlen(label) : 0U,
            mano_widget_key_index("play-preset-option",
                                  sizeof("play-preset-option") - 1U, index),
            MANO_PLAY_MENU_OPTION_PRESET, true, (uint32_t)index);
    }
}

void mano_play_option_rows_build_teleport(const mano_play_room_t *room,
                                          mano_play_menu_option_list_t *rows) {
    for (size_t index = 0U; index < room->players.count; ++index) {
        const mano_play_player_t *player = &room->players.items[index];

        if (!mano_play_standing_counts(&player->info)) {
            continue;
        }

        size_t character_size = 0U;
        const char *character = play_character_label(player, &character_size);

        const char *player_label = player->info.virtual_role != 0U
                                       ? mano_play_tr("roleUnclaimed")
                                       : player->info.nickname;

        const mano_text_result_t formatted =
            mano_locale_format(mano_locale_instance(), "playTeleportTarget",
                               character, player_label);

        if (formatted.status == MANO_OK) {
            (void)play_rows_append(
                rows, formatted.text, strlen(formatted.text),
                mano_widget_key_index("play-teleport-option",
                                      sizeof("play-teleport-option") - 1U,
                                      player->info.id),
                MANO_PLAY_MENU_OPTION_TELEPORT, true, player->info.id);

            free(formatted.text);
        } else {
            free(formatted.text);
        }
    }

    if (rows->count == 0U) {
        (void)play_rows_append_tr(rows, "playNoCharacters", false);
    }
}

void mano_play_option_rows_build_tone(const mano_play_view_t *view,
                                      mano_play_menu_option_list_t *rows) {
    const mano_tts_tone_t tone = mano_play_view_state_const(view)->tone;

    for (int index = 0; index < (int)MANO_TTS_TONE_COUNT; ++index) {
        const mano_tts_tone_t value = (mano_tts_tone_t)index;
        const char *label = mano_tts_tone_label(value);

        (void)play_rows_append(
            rows, label != NULL ? label : "",
            label != NULL ? strlen(label) : 0U,
            mano_widget_key_index("play-tone-option",
                                  sizeof("play-tone-option") - 1U,
                                  (size_t)index),
            MANO_PLAY_MENU_OPTION_TONE, value != tone, (uint32_t)index);
    }
}
