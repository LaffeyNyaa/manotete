#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/json.h"
#include "manotete/game/data/json_fields.h"
#include "manotete/game/recording/event.h"
#include "manotete/game/recording/event_codec.h"

static bool player_to_json(const mano_recording_message_player_t *player,
                           mano_json_t **out) {
    mano_json_t *item = mano_json_create_object();

    if (item == NULL) {
        return false;
    }

    bool ok =
        mano_event_codec_set_number(item, "id", (double)player->id) &&
        mano_event_codec_set_number(item, "resource_owner",
                                    (double)player->resource_owner) &&
        mano_event_codec_set_number(item, "stand", (double)player->stand) &&
        mano_event_codec_set_number(item, "expression",
                                    (double)player->expression) &&
        mano_event_codec_set_number(item, "scene", (double)player->scene) &&
        mano_event_codec_set_number(item, "ping", (double)player->ping) &&
        mano_event_codec_set_number(item, "in_game", (double)player->in_game) &&
        mano_event_codec_set_number(item, "joined", (double)player->joined) &&
        mano_event_codec_set_number(item, "synced", (double)player->synced) &&
        mano_event_codec_set_text(item, "nickname", player->nickname) &&
        mano_event_codec_set_text(item, "character_id", player->character_id) &&
        mano_event_codec_set_text(item, "character_name",
                                  player->character_name) &&
        mano_event_codec_set_byte_array(item, "color", player->color, 3U) &&
        mano_event_codec_set_number(item, "virtual_role",
                                    (double)player->virtual_role) &&
        mano_event_codec_set_number(item, "observer",
                                    (double)player->observer) &&
        mano_event_codec_set_number(item, "bot", (double)player->bot);

    if (!ok) {
        mano_json_destroy(item);
        return false;
    }

    *out = item;
    return true;
}

static bool player_from_json(const mano_json_t *value,
                             mano_recording_message_player_t *out) {
    if (value == NULL || value->kind != MANO_JSON_OBJECT) {
        return false;
    }

    mano_recording_message_player_t player = {0};
    player.id = mano_json_fields_uint32_or(value, "id", sizeof("id") - 1U, 0U);

    player.resource_owner = mano_json_fields_uint32_or(
        value, "resource_owner", sizeof("resource_owner") - 1U, 0U);

    player.stand =
        mano_json_fields_uint32_or(value, "stand", sizeof("stand") - 1U, 0U);

    player.expression = mano_json_fields_uint32_or(
        value, "expression", sizeof("expression") - 1U, 0U);

    player.scene =
        mano_json_fields_int32_or(value, "scene", sizeof("scene") - 1U, 0);

    player.ping =
        mano_json_fields_uint16_or(value, "ping", sizeof("ping") - 1U, 0U);

    player.in_game =
        mano_json_fields_byte_or(value, "in_game", sizeof("in_game") - 1U, 0U);

    player.joined = mano_json_fields_byte_or(
        value, "joined", sizeof("joined") - 1U, player.in_game != 0U ? 1U : 0U);

    player.synced =
        mano_json_fields_byte_or(value, "synced", sizeof("synced") - 1U, 0U);

    char *text = NULL;
    const char *fields[3] = {"nickname", "character_id", "character_name"};

    char *targets[3] = {player.nickname, player.character_id,
                        player.character_name};

    size_t capacities[3] = {sizeof(player.nickname),
                            sizeof(player.character_id),
                            sizeof(player.character_name)};

    for (size_t index = 0; index < 3U; ++index) {
        if (mano_json_fields_text_or(value, fields[index],
                                     strlen(fields[index]), &text) != MANO_OK) {
            return false;
        }

        mano_event_codec_set_wire_cstr(targets[index], capacities[index], text);
        free(text);
        text = NULL;
    }

    mano_event_codec_read_byte_array(value, "color", player.color, 3U);

    player.virtual_role = mano_json_fields_byte_or(
        value, "virtual_role", sizeof("virtual_role") - 1U, 0U);

    player.observer = mano_json_fields_byte_or(value, "observer",
                                               sizeof("observer") - 1U, 0U);

    player.bot = mano_json_fields_byte_or(value, "bot", sizeof("bot") - 1U, 0U);

    *out = player;
    return true;
}

bool mano_event_codec_encode_room(const mano_recording_event_t *value,
                                  const mano_json_t *root) {
    const mano_recording_room_event_t *state = &value->room;
    mano_json_t *players = mano_json_create_array();

    if (players == NULL) {
        return false;
    }

    uint32_t count = state->count < MANO_RECORDING_MAX_PLAYERS
                         ? state->count
                         : MANO_RECORDING_MAX_PLAYERS;

    bool ok = mano_event_codec_set_text(root, "room_name", state->room_name) &&
              mano_event_codec_set_text(root, "map_id", state->map_id) &&
              mano_event_codec_set_text(root, "map_name", state->map_name) &&
              mano_event_codec_set_number(root, "capacity",
                                          (double)state->capacity) &&
              mano_event_codec_set_number(root, "count", (double)count) &&
              mano_event_codec_set_bool(root, "voice_synthesis",
                                        state->voice_synthesis != 0U) &&
              mano_event_codec_set_bool(root, "voice_translation",
                                        state->voice_translation != 0U);

    for (uint32_t index = 0; ok && index < count; ++index) {
        mano_json_t *player = NULL;

        ok = player_to_json(&state->players[index], &player);

        if (ok) {
            ok = mano_json_array_push(players, player) == MANO_OK;

            if (!ok) {
                mano_json_destroy(player);
            }
        }
    }

    ok = ok &&
         mano_json_set(root, "players", sizeof("players") - 1U, players) ==
             MANO_OK &&
         mano_event_codec_set_bool(root, "voice_online",
                                   state->voice_online != 0U) &&
         mano_event_codec_set_bool(root, "mt_online", state->mt_online != 0U) &&
         mano_event_codec_set_bool(root, "voice_fish",
                                   state->voice_fish != 0U) &&
         mano_event_codec_set_bool(root, "voice_tone", state->voice_tone != 0U);

    if (!ok) {
        mano_json_destroy(players);
    }

    return ok;
}

bool mano_event_codec_decode_room(const mano_json_t *root,
                                  mano_recording_event_t *out) {
    static const char *const required[] = {
        "room_name",         "map_id",       "map_name",
        "capacity",          "count",        "voice_synthesis",
        "voice_translation", "voice_online", "mt_online",
    };

    for (size_t index = 0; index < sizeof(required) / sizeof(required[0]);
         ++index) {
        if (!mano_json_has(root, required[index], strlen(required[index]))) {
            return false;
        }
    }

    const mano_json_t *array =
        mano_json_get(root, "players", sizeof("players") - 1U);

    if (array == NULL || array->kind != MANO_JSON_ARRAY) {
        return false;
    }

    mano_recording_room_event_t state = {0};
    char *text = NULL;
    const char *fields[3] = {"room_name", "map_id", "map_name"};
    char *targets[3] = {state.room_name, state.map_id, state.map_name};

    size_t capacities[3] = {sizeof(state.room_name), sizeof(state.map_id),
                            sizeof(state.map_name)};

    bool ok = true;

    for (size_t index = 0; index < 3U; ++index) {
        if (mano_json_fields_text_or(root, fields[index], strlen(fields[index]),
                                     &text) != MANO_OK) {
            ok = false;
            break;
        }

        mano_event_codec_set_wire_cstr(targets[index], capacities[index], text);
        free(text);
        text = NULL;
    }

    if (!ok) {
        return false;
    }

    state.capacity = mano_json_fields_uint32_or(root, "capacity",
                                                sizeof("capacity") - 1U, 0U);

    uint32_t count = (uint32_t)mano_json_fields_unsigned_or(
        root, "count", sizeof("count") - 1U, 0U);

    if (count > MANO_RECORDING_MAX_PLAYERS) {
        count = MANO_RECORDING_MAX_PLAYERS;
    }

    state.count = count;

    state.voice_synthesis =
        mano_json_fields_boolean_or(root, "voice_synthesis",
                                    sizeof("voice_synthesis") - 1U, false)
            ? 1U
            : 0U;

    state.voice_translation =
        mano_json_fields_boolean_or(root, "voice_translation",
                                    sizeof("voice_translation") - 1U, false)
            ? 1U
            : 0U;

    state.voice_online =
        mano_json_fields_boolean_or(root, "voice_online",
                                    sizeof("voice_online") - 1U, false)
            ? 1U
            : 0U;

    state.mt_online = mano_json_fields_boolean_or(
                          root, "mt_online", sizeof("mt_online") - 1U, false)
                          ? 1U
                          : 0U;

    state.voice_fish = mano_json_fields_boolean_or(
                           root, "voice_fish", sizeof("voice_fish") - 1U, false)
                           ? 1U
                           : 0U;

    state.voice_tone =
        (mano_json_has(root, "voice_tone", sizeof("voice_tone") - 1U) &&
         mano_json_fields_boolean_or(root, "voice_tone",
                                     sizeof("voice_tone") - 1U, false))
            ? 1U
            : 0U;

    size_t encoded = 0U;

    for (const mano_json_t *item = array->child;
         item != NULL && encoded < count; item = item->next, ++encoded) {
        if (!player_from_json(item, &state.players[encoded])) {
            return false;
        }
    }

    out->room = state;
    out->kind = MANO_EVENT_KIND_ROOM;
    return true;
}
