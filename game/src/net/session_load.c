#include "manotete/game/net/session_load.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/json.h"
#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text.h"
#include "manotete/engine/platform/file_io.h"
#include "manotete/game/data/model_json.h"
#include "manotete/game/net/character_json.h"
#include "manotete/game/net/net_collections.h"
#include "manotete/game/net/net_util.h"
#include "manotete/game/net/resource_manifest.h"
#include "manotete/game/net/resource_store.h"
#include "manotete/game/net/session.h"
#include "manotete/game/net/session_context.h"
#include "manotete/game/net/session_load_character.h"
#include "manotete/game/net/session_load_map.h"
#include "manotete/game/net/session_load_owned.h"
#include "manotete/game/net/session_private.h"

char *mano_session_private_resource_path(const mano_session_t *session,
                                         uint32_t owner, const char *rel,
                                         size_t rel_size) {
    const mano_session_context_t *ctx =
        (const mano_session_context_t *)mano_session_context(
            (mano_session_t *)session);

    if (ctx == NULL || ctx->resources == NULL || rel == NULL ||
        rel_size == 0U) {
        return NULL;
    }

    const mano_resource_store_t *store =
        (const mano_resource_store_t *)ctx->resources;

    const int index = mano_resource_store_find(store, owner, rel, rel_size);

    if (index < 0) {
        return NULL;
    }

    const mano_resource_entry_t *entry =
        mano_resource_store_at(store, (size_t)index);

    if (entry == NULL || !entry->available) {
        return NULL;
    }

    return mano_net_str_dup(entry->path,
                            mano_text_length(entry->path, sizeof(entry->path)));
}

mano_text_result_t
mano_session_private_resource_text(const mano_session_t *session,
                                   uint32_t owner, const char *rel,
                                   size_t rel_size) {
    mano_text_result_t result = {MANO_ERR_NOT_FOUND, NULL};

    char *path =
        mano_session_private_resource_path(session, owner, rel, rel_size);

    if (path == NULL) {
        return result;
    }

    result = mano_file_io_read_text(path, strlen(path));
    free(path);
    return result;
}

void mano_session_load_map(mano_session_t *session) {
    if (session == NULL) {
        return;
    }

    if (mano_session_map_load(session) == MANO_OK) {
        mano_session_load_resolve_music(session);
    }
}

void mano_session_load_character(mano_session_t *session,
                                 mano_play_player_t *player) {
    if (session == NULL || player == NULL) {
        return;
    }

    if (player->character.loaded) {
        mano_session_resolve_character(session, player);
        return;
    }

    if (player->info.character_id[0] == '\0') {
        return;
    }

    const size_t id_size = mano_text_length(player->info.character_id,
                                            sizeof(player->info.character_id));

    char *rel = mano_character_json_rel(player->info.character_id, id_size);

    if (rel == NULL) {
        return;
    }

    const mano_text_result_t text = mano_session_private_resource_text(
        session, player->info.resource_owner, rel, strlen(rel));

    free(rel);

    if (text.status == MANO_OK && text.text != NULL) {
        (void)mano_session_character_load(session, player, text.text,
                                          strlen(text.text));

        free(text.text);
    }
}

mano_status_t mano_session_load_owned_add(mano_session_t *session,
                                          const uint8_t hash[MANO_HASH_SIZE],
                                          uint32_t size, uint8_t kind,
                                          uint32_t owner, const char *rel,
                                          size_t rel_size, const char *path,
                                          size_t path_size) {
    return mano_session_owned_add(session, hash, size, kind, owner, rel,
                                  rel_size, path, path_size);
}

int mano_session_load_owned_find_hash(const mano_session_t *session,
                                      const uint8_t hash[MANO_HASH_SIZE]) {
    return mano_session_owned_find_hash(session, hash);
}

int mano_session_load_owned_find_rel(const mano_session_t *session,
                                     const char *rel, size_t rel_size) {
    return mano_session_owned_find_rel(session, rel, rel_size);
}

void mano_session_load_release_character(mano_session_t *session,
                                         uint32_t player_id) {
    if (session == NULL) {
        return;
    }

    mano_session_owned_release(session, player_id);
    mano_play_room_t *room = mano_session_room(session);

    if (room == NULL) {
        return;
    }

    for (size_t index = 0U; index < room->players.count; ++index) {
        mano_play_player_t *player = &room->players.items[index];

        if (player->info.id == player_id && player->character.loaded) {
            free(player->character.id);
            free(player->character.name);
            free(player->character.voice_rel);
            free(player->character.fish_audio_voice);
            free(player->character.voice);
            MANO_NET_LIST_DESTROY(&player->character.expressions);
            MANO_NET_LIST_DESTROY(&player->character.terms);
            MANO_NET_LIST_DESTROY(&player->character.presets);
            memset(&player->character, 0, sizeof(player->character));
        }
    }
}

mano_status_t mano_session_load_parse_character(const char *text, size_t size,
                                                mano_play_character_t *out) {
    if (text == NULL || out == NULL) {
        return MANO_ERR_PARSE;
    }

    mano_character_json_t parsed;
    memset(&parsed, 0, sizeof(parsed));

    if (mano_parse_character_json(text, size, &parsed) != MANO_OK) {
        mano_character_json_destroy(&parsed);
        return MANO_ERR_PARSE;
    }

    free(out->name);
    out->name = parsed.name != NULL ? parsed.name : mano_net_str_dup("", 0U);
    parsed.name = NULL;

    if (parsed.has_color) {
        for (size_t index = 0U; index < 3U; ++index) {
            if (parsed.color.present[index]) {
                out->color[index] = parsed.color.value[index];
            }
        }
    }

    if (parsed.has_gender) {
        out->gender = parsed.gender;
    }

    if (parsed.has_humanoid) {
        out->humanoid = parsed.humanoid;
    }

    if (parsed.has_speech_language) {
        out->speech_language = parsed.speech_language;
    }

    free(out->fish_audio_voice);
    out->fish_audio_voice = parsed.fish_audio_voice;
    parsed.fish_audio_voice = NULL;

    free(out->voice_rel);
    out->voice_rel = parsed.voice;
    parsed.voice = NULL;

    MANO_NET_LIST_DESTROY(&out->expressions);
    out->expressions.count = 0U;
    MANO_NET_LIST_RESERVE(&out->expressions, parsed.expressions.count);

    for (size_t index = 0U; index < parsed.expressions.count; ++index) {
        const mano_character_expression_json_t *src =
            &parsed.expressions.items[index];

        if (src->name == NULL || src->sprite == NULL) {
            continue;
        }

        mano_expression_t entry = {
            .name = src->name,
            .sprite = src->sprite,
            .non_humanoid =
                src->has_non_humanoid ? src->non_humanoid : !out->humanoid,
        };

        MANO_NET_LIST_PUSH(&out->expressions, entry);
        parsed.expressions.items[index].name = NULL;
        parsed.expressions.items[index].sprite = NULL;
    }

    MANO_NET_LIST_DESTROY(&out->presets);
    MANO_NET_LIST_RESERVE(&out->presets, parsed.presets.count);

    for (size_t index = 0U; index < parsed.presets.count; ++index) {
        const mano_character_preset_json_t *src = &parsed.presets.items[index];

        if (src->text == NULL) {
            continue;
        }

        mano_preset_t entry = {
            .name = src->name,
            .text = src->text,
            .voice = src->voice,
        };

        MANO_NET_LIST_PUSH(&out->presets, entry);
        parsed.presets.items[index].name = NULL;
        parsed.presets.items[index].text = NULL;
        parsed.presets.items[index].voice = NULL;
    }

    MANO_NET_LIST_DESTROY(&out->terms);
    out->terms.items = parsed.terms.items;
    out->terms.count = parsed.terms.count;
    out->terms.capacity = parsed.terms.capacity;
    memset(&parsed.terms, 0, sizeof(parsed.terms));

    out->loaded = true;
    mano_character_json_destroy(&parsed);
    return MANO_OK;
}

mano_status_t mano_session_load_parse_map(const char *text, size_t size,
                                          mano_play_map_t *out) {
    if (text == NULL || size == 0U || out == NULL) {
        return MANO_ERR_PARSE;
    }

    mano_json_t *root = NULL;

    if (mano_json_parse(text, size, &root) != MANO_OK || root == NULL ||
        root->kind != MANO_JSON_OBJECT) {
        mano_json_destroy(root);
        return MANO_ERR_PARSE;
    }

    const mano_json_t *name = mano_json_get(root, "name", 4U);

    if (name != NULL && name->kind == MANO_JSON_STRING) {
        free(out->name);
        out->name = mano_net_str_dup(name->text, name->text_size);
    }

    const mano_json_t *spawn = mano_json_get(root, "spawn_scene", 11U);

    if (spawn != NULL && spawn->kind == MANO_JSON_NUMBER &&
        spawn->value.number >= 0.0) {
        out->has_spawn_scene = true;
        out->spawn_scene = (int)spawn->value.number;
    }

    const mano_json_t *thumbnail = mano_json_get(root, "thumbnail", 9U);

    if (thumbnail != NULL && thumbnail->kind == MANO_JSON_STRING) {
        free(out->thumbnail);

        out->thumbnail =
            mano_net_str_dup(thumbnail->text, thumbnail->text_size);
    }

    MANO_NET_LIST_DESTROY(&out->scenes);
    MANO_NET_LIST_DESTROY(&out->musics);

    const mano_json_t *scenes = mano_json_get(root, "scenes", 6U);

    if (scenes != NULL && scenes->kind == MANO_JSON_ARRAY) {
        for (const mano_json_t *item = scenes->child; item != NULL;
             item = item->next) {
            mano_scene_t parsed;
            memset(&parsed, 0, sizeof(parsed));

            if (mano_model_json_scene_from_json(item, &parsed) != MANO_OK) {
                continue;
            }

            mano_play_scene_t entry;
            memset(&entry, 0, sizeof(entry));
            entry.name = parsed.name;
            entry.image = parsed.image;
            memcpy(entry.position, parsed.position, sizeof(entry.position));
            entry.yaw = parsed.yaw;
            entry.indoor_echo = parsed.indoor_echo;
            entry.adjacent.items = parsed.adjacent.items;
            entry.adjacent.count = parsed.adjacent.count;
            entry.adjacent.capacity = parsed.adjacent.capacity;
            entry.music_id = parsed.music_id;
            MANO_NET_LIST_PUSH(&out->scenes, entry);
        }
    }

    const mano_json_t *musics = mano_json_get(root, "musics", 6U);

    if (musics != NULL && musics->kind == MANO_JSON_ARRAY) {
        for (const mano_json_t *item = musics->child; item != NULL;
             item = item->next) {
            mano_music_track_t parsed;
            memset(&parsed, 0, sizeof(parsed));

            if (mano_model_json_music_from_json(item, &parsed) != MANO_OK) {
                continue;
            }

            mano_play_music_t entry;
            memset(&entry, 0, sizeof(entry));
            entry.id = parsed.id;
            entry.name = parsed.name;
            entry.rel = parsed.rel;
            entry.gain = parsed.gain;
            entry.global = parsed.global;
            MANO_NET_LIST_PUSH(&out->musics, entry);
        }
    }

    mano_json_destroy(root);
    if (out->scenes.count > 0U) {
        return MANO_OK;
    }

    return MANO_ERR_PARSE;
}

void mano_session_load_resolve_music(mano_session_t *session) {
    if (session == NULL) {
        return;
    }

    mano_play_room_t *room = mano_session_room(session);

    if (room == NULL) {
        return;
    }

    for (size_t index = 0U; index < room->map.musics.count; ++index) {
        mano_play_music_t *music = &room->map.musics.items[index];

        if (music->path == NULL && music->rel != NULL &&
            music->rel[0] != '\0') {
            music->path = mano_session_private_resource_path(
                session, 0U, music->rel, strlen(music->rel));
        }
    }
}
