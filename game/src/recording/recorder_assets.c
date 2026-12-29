#include "manotete/game/recording/recorder_assets.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/log.h"
#include "manotete/engine/online/online_providers.h"
#include "manotete/engine/platform/archive.h"
#include "manotete/engine/platform/file_io.h"
#include "manotete/game/assets/online_voice.h"
#include "manotete/game/assets/voice_runtime.h"
#include "manotete/game/data/character.h"
#include "manotete/game/net/resource_store.h"
#include "manotete/game/recording/asset_copy_builder.h"
#include "manotete/game/recording/asset_index.h"
#include "manotete/game/recording/definition.h"
#include "manotete/game/recording/paths.h"
#include "manotete/game/recording/recording_text.h"

static void recorder_copy_wire(char *out, size_t capacity, const char *text) {
    if (text == NULL) {
        return;
    }

    size_t size = strlen(text);

    if (size >= capacity) {
        size = capacity - 1U;
    }

    memcpy(out, text, size);
    out[size] = 0;
}

static char *recorder_asset_copy(const char *text, size_t size) {
    if (text == NULL || size == 0U) {
        return NULL;
    }

    return mano_recording_text_copy(text, size).text;
}

static char *recorder_asset_copy_cstr(const char *text) {
    return text == NULL || text[0] == '\0'
               ? NULL
               : recorder_asset_copy(text, strlen(text));
}

static void recorder_warn_missing(const char *rel, size_t rel_size) {
    char *name = recorder_asset_copy(rel, rel_size);

    char *reason = mano_recording_text_localized(
                       "scriptErrorAsset", sizeof("scriptErrorAsset") - 1U)
                       .text;

    mano_log_message_args(MANO_LOG_LEVEL_WARNING, "logFileCopyFailed",
                          name != NULL ? name : "",
                          reason != NULL ? reason : "");

    free(name);
    free(reason);
}

/// Resolves the cache path of `(owner, rel)`, mirroring session::resource_path.
static char *recorder_resource_path(const mano_session_context_t *context,
                                    uint32_t owner, const char *rel,
                                    size_t rel_size) {
    if (context == NULL || rel == NULL || rel_size == 0U ||
        context->resources == NULL) {
        return NULL;
    }

    const mano_resource_store_t *store = context->resources;

    const mano_resource_entry_list_t *entries =
        mano_resource_store_entries(store);

    if (entries == NULL) {
        return NULL;
    }

    for (size_t i = 0U; i < entries->count; ++i) {
        const mano_resource_entry_t *entry = &entries->items[i];

        if (entry->owner == owner && entry->available &&
            strlen(entry->rel) == rel_size &&
            memcmp(entry->rel, rel, rel_size) == 0) {
            return recorder_asset_copy_cstr(entry->path);
        }
    }

    return NULL;
}

void mano_map_assets_init(mano_map_assets_t *assets) {
    memset(assets, 0, sizeof(*assets));
    mano_recording_map_definition_init(&assets->definition);
}

void mano_map_assets_destroy(mano_map_assets_t *assets) {
    if (assets == NULL) {
        return;
    }

    mano_recording_map_definition_destroy(&assets->definition);
    mano_asset_copy_list_destroy(&assets->copies);
}

void mano_character_assets_destroy(mano_character_assets_t *assets) {
    if (assets == NULL) {
        return;
    }

    mano_character_destroy(&assets->definition);
    mano_asset_copy_list_destroy(&assets->copies);
}

void mano_recorder_assets_initial_room_state(
    const mano_session_context_t *context, mano_recording_room_event_t *out) {
    memset(out, 0, sizeof(*out));

    if (context == NULL || context->room == NULL) {
        return;
    }

    const mano_play_room_t *room = context->room;
    recorder_copy_wire(out->room_name, sizeof(out->room_name), room->room_name);
    recorder_copy_wire(out->map_id, sizeof(out->map_id), room->map_id);
    recorder_copy_wire(out->map_name, sizeof(out->map_name), room->map_name);
    out->capacity = room->capacity;
    out->voice_synthesis = room->voice_synthesis ? 1U : 0U;
    out->voice_translation = room->voice_translation ? 1U : 0U;

    const mano_asset_voice_runtime_t *runtime = context->voice;

    const mano_asset_voice_online_config_t *online =
        runtime != NULL ? mano_asset_voice_runtime_online_config(runtime)
                        : NULL;

    bool tts_online = online != NULL && online->tts_provider != NULL &&
                      online->tts_provider[0] != '\0';

    bool mt_online =
        runtime != NULL && mano_asset_voice_runtime_mt_online(runtime);

    out->voice_online = room->voice_synthesis && tts_online ? 1U : 0U;
    out->mt_online = room->voice_translation && mt_online ? 1U : 0U;

    bool fish_online =
        room->voice_synthesis && tts_online && online != NULL &&
        online->tts_provider != NULL &&
        strcmp(online->tts_provider, MANO_FISHAUDIO_PROVIDER_ID) == 0;

    uint8_t fish_flag = fish_online ? 1U : 0U;

    out->voice_fish = context->room_state_seen
                          ? context->last_room_state.voice_fish
                          : fish_flag;

    mano_asset_voice_model_ref_t model_ref = {0};

    if (online != NULL) {
        model_ref.provider = online->tts_provider;
        model_ref.provider_size = strlen(online->tts_provider);
        model_ref.model = online->tts_model;
        model_ref.model_size = strlen(online->tts_model);
    }

    bool tone_online =
        room->voice_synthesis && mano_asset_tts_supports_tone(model_ref);

    uint8_t tone_flag = tone_online ? 1U : 0U;

    out->voice_tone = context->room_state_seen
                          ? context->last_room_state.voice_tone
                          : tone_flag;

    for (size_t i = 0U;
         i < room->players.count && i < MANO_RECORDING_MAX_PLAYERS; ++i) {
        const mano_message_player_t *s = &room->players.items[i].info;
        mano_recording_message_player_t *d = &out->players[out->count++];
        d->id = s->id;
        d->resource_owner = s->resource_owner;
        d->stand = s->stand;
        d->expression = s->expression;
        d->scene = s->scene;
        d->ping = s->ping;
        d->in_game = s->in_game;
        d->joined = s->joined;
        d->synced = s->synced;
        memcpy(d->nickname, s->nickname, sizeof(d->nickname));
        memcpy(d->character_id, s->character_id, sizeof(d->character_id));
        memcpy(d->character_name, s->character_name, sizeof(d->character_name));
        memcpy(d->color, s->color, 3U);
        d->virtual_role = s->virtual_role;
        d->observer = s->observer;
        d->bot = s->bot;
    }
}

bool mano_recorder_assets_build_map_assets(
    const mano_session_context_t *context, mano_map_assets_t *out) {
    memset(out, 0, sizeof(*out));
    mano_recording_map_definition_init(&out->definition);

    if (context == NULL || context->room == NULL) {
        return true;
    }

    const mano_play_room_t *room = context->room;

    const char *map_id = room->map.id != NULL && room->map.id[0] != '\0'
                             ? room->map.id
                             : room->map_id;

    const char *map_name = room->map.name != NULL && room->map.name[0] != '\0'
                               ? room->map.name
                               : room->map_name;

    mano_asset_index_t *index = mano_asset_index_create(context);
    out->definition.id = recorder_asset_copy_cstr(map_id);
    out->definition.name = recorder_asset_copy_cstr(map_name);
    out->definition.has_spawn_scene = room->map.has_spawn_scene;
    out->definition.spawn_scene = room->map.spawn_scene;

    out->definition.thumbnail = mano_asset_copy_builder_add_map_asset(
        index, map_id, strlen(map_id), room->map.thumbnail,
        strlen(room->map.thumbnail), &out->copies);

    for (size_t i = 0U; i < room->map.scenes.count; ++i) {
        const mano_play_scene_t *source = &room->map.scenes.items[i];

        if (out->definition.scenes.count == out->definition.scenes.capacity) {
            size_t next = out->definition.scenes.capacity == 0U
                              ? 8U
                              : out->definition.scenes.capacity * 2U;

            mano_scene_t *scenes =
                realloc(out->definition.scenes.items, next * sizeof(*scenes));

            if (scenes == NULL) {
                mano_asset_index_destroy(index);
                return false;
            }

            out->definition.scenes.items = scenes;
            out->definition.scenes.capacity = next;
        }

        mano_scene_t *scene =
            &out->definition.scenes.items[out->definition.scenes.count++];

        memset(scene, 0, sizeof(*scene));
        scene->name = recorder_asset_copy_cstr(source->name);

        scene->image = mano_asset_copy_builder_add_map_asset(
            index, map_id, strlen(map_id), source->image, strlen(source->image),
            &out->copies);

        memcpy(scene->position, source->position, sizeof(scene->position));
        scene->yaw = source->yaw;
        scene->indoor_echo = source->indoor_echo;
        scene->music_id = recorder_asset_copy_cstr(source->music_id);

        if (source->adjacent.count > 0U) {
            scene->adjacent.items =
                malloc(source->adjacent.count * sizeof(*scene->adjacent.items));

            if (scene->adjacent.items == NULL) {
                mano_asset_index_destroy(index);
                return false;
            }

            scene->adjacent.count = source->adjacent.count;
            scene->adjacent.capacity = source->adjacent.count;

            memcpy(scene->adjacent.items, source->adjacent.items,
                   source->adjacent.count * sizeof(*scene->adjacent.items));
        }
    }

    for (size_t i = 0U; i < room->map.musics.count; ++i) {
        const mano_play_music_t *source = &room->map.musics.items[i];

        if (out->definition.musics.count == out->definition.musics.capacity) {
            size_t next = out->definition.musics.capacity == 0U
                              ? 8U
                              : out->definition.musics.capacity * 2U;

            mano_music_track_t *musics =
                realloc(out->definition.musics.items, next * sizeof(*musics));

            if (musics == NULL) {
                mano_asset_index_destroy(index);
                return false;
            }

            out->definition.musics.items = musics;
            out->definition.musics.capacity = next;
        }

        mano_music_track_t *music =
            &out->definition.musics.items[out->definition.musics.count++];

        memset(music, 0, sizeof(*music));
        music->id = recorder_asset_copy_cstr(source->id);
        music->name = recorder_asset_copy_cstr(source->name);

        music->rel = mano_asset_copy_builder_add_map_asset(
            index, map_id, strlen(map_id), source->path, strlen(source->path),
            &out->copies);

        music->gain = source->gain;
        music->global = source->global;
    }

    if (map_id[0] != '\0') {
        size_t rel_size = strlen(map_id) + 9U;
        char *rel = malloc(rel_size + 1U);

        if (rel != NULL) {
            memcpy(rel, "maps/", 5U);
            memcpy(rel + 5U, map_id, strlen(map_id));
            memcpy(rel + 5U + strlen(map_id), "/map.json", 9U);
            rel[rel_size] = '\0';
            char *source = recorder_resource_path(context, 0U, rel, rel_size);

            if (source == NULL) {
                recorder_warn_missing(rel, rel_size);
            } else {
                (void)mano_asset_copy_builder_add_copy(
                    &out->copies, source, strlen(source), rel, rel_size);

                free(source);
            }

            free(rel);
        }
    }

    mano_asset_index_destroy(index);
    return true;
}

bool mano_recorder_assets_build_character_assets(
    const mano_session_context_t *context,
    const mano_play_character_t *character, uint32_t owner,
    mano_character_assets_t *out) {
    memset(out, 0, sizeof(*out));

    if (character == NULL || character->id == NULL) {
        return true;
    }

    char *id = recorder_asset_copy_cstr(character->id);

    if (id == NULL) {
        return true;
    }

    out->definition.id = id;
    out->definition.name = recorder_asset_copy_cstr(character->name);
    memcpy(out->definition.color, character->color, 3U);
    out->definition.gender = character->gender;
    out->definition.humanoid = character->humanoid;
    out->definition.speech_language = character->speech_language;

    for (size_t i = 0U; i < character->expressions.count; ++i) {
        const mano_expression_t *source = &character->expressions.items[i];

        if (!mano_character_expression_add(&out->definition, source->name,
                                           strlen(source->name), source->sprite,
                                           strlen(source->sprite))) {
            return false;
        }

        mano_expression_t *expression =
            &out->definition.expressions
                 .items[out->definition.expressions.count - 1U];

        expression->non_humanoid = source->non_humanoid;

        if (source->sprite[0] != '\0') {
            char *rel = NULL;

            if (source->sprite[0] != '\0' &&
                strstr(source->sprite, "characters/") == source->sprite) {
                // Stored relative name is kept as-is when the session reports
                // one; otherwise build the character folder fallback.
            }

            if (rel == NULL) {
                const char *stored = source->sprite;
                size_t prefix = strlen("characters/") + strlen(id) + 1U;

                if (strncmp(stored, "characters/", 11U) == 0 &&
                    strncmp(stored + 11U, id, strlen(id)) == 0 &&
                    stored[11U + strlen(id)] == '/') {
                    rel = recorder_asset_copy_cstr(stored);
                } else {
                    char *file_name = mano_asset_copy_builder_file_name_of(
                        source->sprite, strlen(source->sprite));

                    size_t size = prefix + strlen(file_name);
                    rel = malloc(size + 1U);

                    if (rel != NULL) {
                        memcpy(rel, "characters/", 11U);
                        memcpy(rel + 11U, id, strlen(id));
                        rel[11U + strlen(id)] = '/';
                        memcpy(rel + prefix, file_name, strlen(file_name) + 1U);
                    }

                    free(file_name);
                }
            }

            if (rel == NULL) {
                return false;
            }

            (void)mano_asset_copy_builder_add_copy(&out->copies, source->sprite,
                                                   strlen(source->sprite), rel,
                                                   strlen(rel));

            free(expression->sprite);
            expression->sprite = rel;
        }
    }

    for (size_t i = 0U; i < character->presets.count; ++i) {
        const mano_preset_t *source = &character->presets.items[i];
        mano_preset_t *preset = mano_character_preset_add(&out->definition);

        if (preset == NULL) {
            return false;
        }

        preset->name = recorder_asset_copy_cstr(source->name);
        preset->text = recorder_asset_copy_cstr(source->text);
        preset->voice = recorder_asset_copy_cstr(source->voice);
    }

    for (size_t i = 0U; i < character->terms.count; ++i) {
        const mano_story_term_t *source = &character->terms.items[i];
        mano_story_term_t *term = mano_character_term_add(&out->definition);

        if (term == NULL) {
            return false;
        }

        term->source = recorder_asset_copy_cstr(source->source);
        term->target = recorder_asset_copy_cstr(source->target);
    }

    if (character->voice != NULL && character->voice[0] != '\0') {
        char *rel = NULL;

        if (character->voice_rel != NULL && character->voice_rel[0] != '\0') {
            rel = recorder_asset_copy_cstr(character->voice_rel);
        } else {
            char *name = mano_asset_copy_builder_file_name_of(
                character->voice, strlen(character->voice));

            size_t prefix = strlen("characters/") + strlen(id) + 1U;
            rel = malloc(prefix + strlen(name) + 1U);

            if (rel != NULL) {
                memcpy(rel, "characters/", 11U);
                memcpy(rel + 11U, id, strlen(id));
                rel[11U + strlen(id)] = '/';
                memcpy(rel + prefix, name, strlen(name) + 1U);
            }

            free(name);
        }

        if (rel == NULL) {
            return false;
        }

        (void)mano_asset_copy_builder_add_copy(&out->copies, character->voice,
                                               strlen(character->voice), rel,
                                               strlen(rel));

        free(out->definition.voice);
        out->definition.voice = rel;
    }

    size_t rel_size = strlen("characters/") + strlen(id) + 13U;
    char *rel = malloc(rel_size + 1U);

    if (rel == NULL) {
        return false;
    }

    memcpy(rel, "characters/", 11U);
    memcpy(rel + 11U, id, strlen(id));
    memcpy(rel + 11U + strlen(id), "/character.json", 15U);
    char *source = recorder_resource_path(context, owner, rel, rel_size);

    if (source == NULL) {
        recorder_warn_missing(rel, rel_size);
    } else {
        (void)mano_asset_copy_builder_add_copy(&out->copies, source,
                                               strlen(source), rel, rel_size);

        free(source);
    }

    free(rel);
    return true;
}

void mano_recorder_assets_copy_asset(const char *recording_directory,
                                     size_t directory_size,
                                     const mano_asset_copy_t *copy) {
    if (copy == NULL || copy->source == NULL || copy->rel == NULL ||
        copy->source[0] == '\0' || copy->rel[0] == '\0') {
        return;
    }

    if (!mano_archive_safe_relative(copy->rel, strlen(copy->rel))) {
        recorder_warn_missing(copy->rel, strlen(copy->rel));
        return;
    }

    bool exists = false;
    (void)mano_file_io_exists(copy->source, strlen(copy->source), &exists);

    if (!exists) {
        recorder_warn_missing(copy->rel, strlen(copy->rel));
        return;
    }

    mano_text_result_t target = mano_definition_asset_path(
        recording_directory, directory_size, copy->rel, strlen(copy->rel));

    if (target.status != MANO_OK) {
        return;
    }

    size_t slash = strlen(target.text);

    while (slash > 0U && target.text[slash - 1U] != '/' &&
           target.text[slash - 1U] != '\\') {
        --slash;
    }

    if (slash > 0U) {
        mano_asset_copy_builder_make_directories(target.text, slash - 1U);
    }

    mano_file_path_pair_t paths = {
        .source = copy->source,
        .source_size = strlen(copy->source),
        .destination = target.text,
        .destination_size = strlen(target.text),
    };

    if (mano_file_io_copy_stream(&paths) != MANO_OK) {
        mano_asset_copy_builder_warn_copy_failed(copy->rel, strlen(copy->rel));
    }

    free(target.text);
}
