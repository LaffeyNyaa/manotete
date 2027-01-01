#include "manotete/game/recording/replay_state.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/engine/platform/file.h"
#include "manotete/engine/platform/file_io.h"
#include "manotete/game/data/character.h"
#include "manotete/game/item/item.h"
#include "manotete/game/net/protocol.h"
#include "manotete/game/play/presentation.h"
#include "manotete/game/play/room.h"
#include "manotete/game/recording/definition.h"
#include "manotete/game/recording/journal.h"
#include "manotete/game/recording/manifest.h"
#include "manotete/game/recording/paths.h"
#include "manotete/game/recording/recording_text.h"
#include "manotete/game/recording/replay_state_helpers.h"

#define MANO_REPLAY_NO_MUSIC_INDEX UINT32_MAX

char *mano_replay_copy(const char *text, size_t size) {
    if (text == NULL || size == 0U) {
        return NULL;
    }

    mano_text_result_t copy = mano_recording_text_copy(text, size);
    return copy.status == MANO_OK ? copy.text : NULL;
}

char *mano_replay_copy_cstr(const char *text) {
    return text == NULL ? NULL : mano_replay_copy(text, strlen(text));
}

char *mano_replay_resolve_asset(const char *directory, const char *rel) {
    if (rel == NULL || rel[0] == '\0') {
        return NULL;
    }

    mano_text_result_t path = mano_definition_asset_path(
        directory, strlen(directory), rel, strlen(rel));

    return path.status == MANO_OK ? path.text : NULL;
}

static void mano_replay_play_map_destroy(const mano_play_map_t *map) {
    free(map->id);
    free(map->name);
    free(map->thumbnail);

    for (size_t i = 0U; i < map->scenes.count; ++i) {
        free(map->scenes.items[i].name);
        free(map->scenes.items[i].image);
        free(map->scenes.items[i].adjacent.items);
        free(map->scenes.items[i].music_id);
    }

    free(map->scenes.items);

    for (size_t i = 0U; i < map->musics.count; ++i) {
        free(map->musics.items[i].id);
        free(map->musics.items[i].name);
        free(map->musics.items[i].rel);
        free(map->musics.items[i].path);
    }

    free(map->musics.items);
    memset(map, 0, sizeof(*map));
}

void mano_replay_play_character_destroy(
    const mano_play_character_t *character) {
    free(character->id);
    free(character->name);

    for (size_t i = 0U; i < character->expressions.count; ++i) {
        free(character->expressions.items[i].name);
        free(character->expressions.items[i].sprite);
    }

    free(character->expressions.items);

    for (size_t i = 0U; i < character->terms.count; ++i) {
        free(character->terms.items[i].source);
        free(character->terms.items[i].target);
    }

    free(character->terms.items);

    for (size_t i = 0U; i < character->presets.count; ++i) {
        free(character->presets.items[i].name);
        free(character->presets.items[i].text);
        free(character->presets.items[i].voice);
    }

    free(character->presets.items);
    free(character->voice_rel);
    free(character->fish_audio_voice);
    free(character->voice);
    memset(character, 0, sizeof(*character));
}

bool mano_replay_list_reserve(void **items, size_t *capacity, size_t needed,
                              size_t element_size) {
    if (needed <= *capacity) {
        return true;
    }

    size_t next = *capacity == 0U ? 8U : *capacity;

    while (next < needed) {
        next *= 2U;
    }

    void *block = realloc(*items, next * element_size);

    if (block == NULL) {
        return false;
    }

    *items = block;
    *capacity = next;
    return true;
}

static bool replay_make_map(mano_play_map_t *out, const char *directory,
                            const mano_recording_map_definition_t *value) {
    memset(out, 0, sizeof(*out));
    out->id = mano_replay_copy_cstr(value->id);
    out->name = mano_replay_copy_cstr(value->name);
    out->thumbnail = mano_replay_resolve_asset(directory, value->thumbnail);
    out->has_spawn_scene = value->has_spawn_scene;
    out->spawn_scene = value->spawn_scene;

    if (value->scenes.count > 0U &&
        !mano_replay_list_reserve((void **)&out->scenes.items,
                                  &out->scenes.capacity, value->scenes.count,
                                  sizeof(*out->scenes.items))) {
        return false;
    }

    for (size_t i = 0U; i < value->scenes.count; ++i) {
        const mano_scene_t *source = &value->scenes.items[i];
        mano_play_scene_t *scene = &out->scenes.items[out->scenes.count++];
        memset(scene, 0, sizeof(*scene));
        scene->name = mano_replay_copy_cstr(source->name);
        scene->image = mano_replay_resolve_asset(directory, source->image);
        memcpy(scene->position, source->position, sizeof(scene->position));
        scene->yaw = source->yaw;
        scene->indoor_echo = source->indoor_echo;
        scene->music_id = mano_replay_copy_cstr(source->music_id);

        if (source->adjacent.count > 0U) {
            scene->adjacent.items =
                malloc(source->adjacent.count * sizeof(*scene->adjacent.items));

            if (scene->adjacent.items == NULL) {
                return false;
            }

            scene->adjacent.count = source->adjacent.count;
            scene->adjacent.capacity = source->adjacent.count;

            memcpy(scene->adjacent.items, source->adjacent.items,
                   source->adjacent.count * sizeof(*scene->adjacent.items));
        }
    }

    if (value->musics.count > 0U &&
        !mano_replay_list_reserve((void **)&out->musics.items,
                                  &out->musics.capacity, value->musics.count,
                                  sizeof(*out->musics.items))) {
        return false;
    }

    for (size_t i = 0U; i < value->musics.count; ++i) {
        const mano_music_track_t *source = &value->musics.items[i];
        mano_play_music_t *music = &out->musics.items[out->musics.count++];
        memset(music, 0, sizeof(*music));
        music->id = mano_replay_copy_cstr(source->id);
        music->name = mano_replay_copy_cstr(source->name);
        music->rel = mano_replay_copy_cstr(source->rel);
        music->path = mano_replay_resolve_asset(directory, source->rel);
        music->gain = source->gain;
        music->global = source->global;
    }

    return true;
}

static bool replay_make_character(mano_play_character_t *out,
                                  const char *directory,
                                  const mano_character_t *value) {
    mano_character_t temp = {0};

    if (mano_character_clone(value, &temp) != MANO_OK) {
        return false;
    }

    for (size_t i = 0U; i < temp.expressions.count; ++i) {
        mano_expression_t *expression = &temp.expressions.items[i];
        const bool has_sprite =
            expression->sprite != NULL && expression->sprite[0] != '\0';
        char *resolved =
            has_sprite
                ? mano_replay_resolve_asset(directory, expression->sprite)
                : NULL;

        if (has_sprite && resolved == NULL) {
            mano_character_destroy(&temp);
            return false;
        }

        free(expression->sprite);
        expression->sprite = resolved;
    }

    char *voice_rel = NULL;
    char *voice = NULL;

    if (temp.voice != NULL && temp.voice[0] != '\0') {
        voice_rel = mano_replay_copy_cstr(temp.voice);
        voice = mano_replay_resolve_asset(directory, temp.voice);

        if (voice_rel == NULL || voice == NULL) {
            free(voice_rel);
            free(voice);
            mano_character_destroy(&temp);
            return false;
        }
    }

    free(temp.persona);
    temp.persona = NULL;
    free(temp.voice);
    temp.voice = NULL;

    memset(out, 0, sizeof(*out));
    out->id = temp.id;
    out->name = temp.name;
    memcpy(out->color, temp.color, sizeof(out->color));
    out->gender = temp.gender;
    out->humanoid = temp.humanoid;
    out->speech_language = temp.speech_language;
    out->expressions = temp.expressions;
    out->terms = temp.terms;
    out->presets = temp.presets;
    out->voice_rel = voice_rel;
    out->fish_audio_voice = temp.fish_audio_voice;
    out->voice = voice;
    out->loaded = true;
    return true;
}

static bool replay_source_push_character(mano_replay_source_t *source,
                                         const char *directory,
                                         const mano_character_t *value) {
    if (!mano_replay_list_reserve(
            (void **)&source->characters, &source->character_capacity,
            source->character_count + 1U, sizeof(*source->characters))) {
        return false;
    }

    if (!replay_make_character(&source->characters[source->character_count],
                               directory, value)) {
        return false;
    }

    ++source->character_count;
    return true;
}

static void replay_collect_assets(mano_replay_source_t *source) {
    for (size_t i = 0U; i < source->event_count; ++i) {
        const mano_recording_event_t *event = &source->events[i];

        if (event->kind == MANO_EVENT_KIND_ITEM &&
            event->item.has_image != 0U) {
            const char *hash = (const char *)event->item.image_hash;
            mano_sha256_digest_t digest = {0};
            memcpy(digest.bytes, event->item.image_hash, sizeof(digest.bytes));
            mano_text_result_t rel = mano_item_image_rel(digest);

            if (rel.status != MANO_OK) {
                continue;
            }

            mano_text_result_t path = mano_definition_asset_path(
                source->directory, strlen(source->directory), rel.text,
                strlen(rel.text));

            free(rel.text);

            if (path.status != MANO_OK) {
                continue;
            }

            bool exists = false;
            (void)mano_file_io_exists(path.text, strlen(path.text), &exists);
            free(path.text);

            if (!exists) {
                continue;
            }

            bool found = false;

            for (size_t j = 0U; j < source->available_item_image_count; ++j) {
                if (memcmp(source->available_item_images[j], hash,
                           MANO_RECORDING_HASH_SIZE) == 0) {
                    found = true;
                    break;
                }
            }

            if (!found && mano_replay_list_reserve(
                              (void **)&source->available_item_images,
                              &source->available_item_image_capacity,
                              source->available_item_image_count + 1U,
                              sizeof(*source->available_item_images))) {
                memcpy(source->available_item_images
                           [source->available_item_image_count++],
                       hash, MANO_RECORDING_HASH_SIZE);
            }

            continue;
        }

        if (event->kind != MANO_EVENT_KIND_VOICE ||
            event->voice.utterance == 0U || event->voice.file == NULL ||
            event->voice.file[0] == '\0') {
            continue;
        }

        mano_text_result_t path = mano_definition_voice_path(
            source->directory, strlen(source->directory), event->voice.file,
            strlen(event->voice.file));

        if (path.status == MANO_OK) {
            bool exists = false;
            (void)mano_file_io_exists(path.text, strlen(path.text), &exists);
            free(path.text);

            if (exists && mano_replay_list_reserve(
                              (void **)&source->available_utterances,
                              &source->available_utterance_capacity,
                              source->available_utterance_count + 1U,
                              sizeof(*source->available_utterances))) {
                source->available_utterances
                    [source->available_utterance_count++] =
                    event->voice.utterance;
            }
        }
    }
}

static int compare_uint32(const void *left, const void *right) {
    uint32_t a = *(const uint32_t *)left;
    uint32_t b = *(const uint32_t *)right;
    return a < b ? -1 : (a > b ? 1 : 0);
}

static void replay_collect_voice_schedule(mano_replay_source_t *source) {
    for (size_t i = 0U; i < source->event_count; ++i) {
        const mano_recording_event_t *event = &source->events[i];

        if (event->kind != MANO_EVENT_KIND_VOICE) {
            continue;
        }

        if (event->voice.duration_ms != 0U &&
            mano_replay_list_reserve((void **)&source->voice_schedule,
                                     &source->voice_schedule_capacity,
                                     source->voice_schedule_count + 1U,
                                     sizeof(*source->voice_schedule))) {
            source->voice_schedule[source->voice_schedule_count++] = i;
        }

        if (event->voice.utterance == 0U ||
            !mano_replay_list_reserve((void **)&source->utterance_events,
                                      &source->utterance_event_capacity,
                                      source->utterance_event_count + 1U,
                                      sizeof(*source->utterance_events)) ||
            !mano_replay_list_reserve(
                (void **)&source->utterance_event_indices,
                &source->utterance_event_index_capacity,
                source->utterance_event_count + 1U,
                sizeof(*source->utterance_event_indices))) {
            continue;
        }

        size_t at = source->utterance_event_count++;
        source->utterance_events[at] = event->voice.utterance;
        source->utterance_event_indices[at] = i;
    }

    // Stable insertion sort by start_ms, preserving journal order on ties.
    for (size_t i = 1U; i < source->voice_schedule_count; ++i) {
        size_t current = source->voice_schedule[i];
        uint64_t start = source->events[current].voice.start_ms;
        size_t j = i;

        while (j > 0U &&
               source->events[source->voice_schedule[j - 1U]].voice.start_ms >
                   start) {
            source->voice_schedule[j] = source->voice_schedule[j - 1U];
            --j;
        }

        source->voice_schedule[j] = current;
    }

    if (source->available_utterance_count > 1U) {
        qsort(source->available_utterances, source->available_utterance_count,
              sizeof(*source->available_utterances), compare_uint32);
    }

    size_t unique = 0U;

    for (size_t i = 0U; i < source->available_utterance_count; ++i) {
        if (unique == 0U || source->available_utterances[unique - 1U] !=
                                source->available_utterances[i]) {
            source->available_utterances[unique++] =
                source->available_utterances[i];
        }
    }

    source->available_utterance_count = unique;
}

void mano_replay_source_destroy(mano_replay_source_t *source) {
    if (source == NULL) {
        return;
    }

    free(source->directory);
    mano_replay_play_map_destroy(&source->map);

    for (size_t i = 0U; i < source->character_count; ++i) {
        mano_replay_play_character_destroy(&source->characters[i]);
    }

    free(source->characters);

    for (size_t i = 0U; i < source->event_count; ++i) {
        mano_recording_event_destroy(&source->events[i]);
    }

    free(source->events);
    free(source->voice_schedule);
    free(source->utterance_events);
    free(source->utterance_event_indices);
    free(source->available_utterances);
    free(source->available_item_images);
    memset(source, 0, sizeof(*source));
}

bool mano_replay_state_load(mano_replay_source_t *out, const char *directory,
                            size_t directory_size, char **error) {
    if (out == NULL) {
        return false;
    }

    mano_replay_source_destroy(out);
    out->directory = mano_replay_copy(directory, directory_size);

    if (out->directory == NULL) {
        return mano_recording_text_fail(error, "errFileOperation",
                                        sizeof("errFileOperation") - 1U);
    }

    mano_recording_map_definition_t map_recorded;
    mano_recording_map_definition_init(&map_recorded);

    if (!mano_definition_read_map(directory, directory_size, &map_recorded,
                                  error)) {
        mano_recording_map_definition_destroy(&map_recorded);
        return false;
    }

    mano_character_definition_list_t characters_recorded = {0};

    if (!mano_definition_read_characters(directory, directory_size,
                                         &characters_recorded, error)) {
        mano_recording_map_definition_destroy(&map_recorded);
        mano_character_definition_list_destroy(&characters_recorded);
        return false;
    }

    char *events_path = NULL;

    mano_text_result_t joined =
        mano_file_join(directory, directory_size, MANO_RECORDING_EVENTS_NAME,
                       sizeof(MANO_RECORDING_EVENTS_NAME) - 1U);

    if (joined.status != MANO_OK) {
        mano_recording_map_definition_destroy(&map_recorded);
        mano_character_definition_list_destroy(&characters_recorded);

        return mano_recording_text_fail(error, "errFileOperation",
                                        sizeof("errFileOperation") - 1U);
    }

    events_path = joined.text;

    bool ok = false;
    mano_recording_event_list_t events_recorded = {0};

    if (!mano_journal_read_events(events_path, strlen(events_path),
                                  &events_recorded, error)) {
        goto cleanup;
    }

    mano_manifest_t meta = {0};
    char *manifest_error = NULL;

    if (mano_manifest_read(directory, directory_size, &meta, &manifest_error)) {
        out->protocol_version = meta.protocol_version;
        mano_manifest_destroy(&meta);
    } else {
        free(manifest_error);
    }

    if (!replay_make_map(&out->map, out->directory, &map_recorded)) {
        ok = mano_recording_text_fail(error, "errFileOperation",
                                      sizeof("errFileOperation") - 1U);

        goto cleanup;
    }

    for (size_t i = 0U; i < characters_recorded.count; ++i) {
        if (!replay_source_push_character(out, out->directory,
                                          &characters_recorded.items[i])) {
            ok = mano_recording_text_fail(error, "errFileOperation",
                                          sizeof("errFileOperation") - 1U);

            goto cleanup;
        }
    }

    out->events = events_recorded.items;
    out->event_count = events_recorded.count;
    out->event_capacity = events_recorded.capacity;
    memset(&events_recorded, 0, sizeof(events_recorded));

    if (out->protocol_version > 0 &&
        (uint32_t)out->protocol_version < MANO_RECORDING_PROTOCOL_VERSION) {
        mano_replay_state_pair_legacy_voice_utterances(out->events,
                                                       out->event_count);
    }

    if (out->event_count > 0U) {
        out->duration_ms = out->events[out->event_count - 1U].time_ms;
    }

    replay_collect_assets(out);
    replay_collect_voice_schedule(out);
    ok = true;

cleanup:
    free(events_path);

    mano_recording_event_list_destroy(&events_recorded);
    mano_character_definition_list_destroy(&characters_recorded);
    mano_recording_map_definition_destroy(&map_recorded);

    if (!ok) {
        mano_replay_source_destroy(out);
    }

    return ok;
}

void mano_replay_state_pair_legacy_voice_utterances(
    const mano_recording_event_t *events, size_t count) {
    for (size_t i = 0U; i < count; ++i) {
        mano_recording_event_t *chat = &events[i];

        if (chat->kind != MANO_EVENT_KIND_CHAT || chat->chat.speaker == 0U ||
            chat->chat.utterance != 0U) {
            continue;
        }

        uint64_t best_start = 0U;
        uint32_t best_utterance = 0U;
        bool found = false;

        for (size_t j = 0U; j < count; ++j) {
            const mano_recording_event_t *voice = &events[j];

            if (voice->kind != MANO_EVENT_KIND_VOICE ||
                voice->voice.speaker != chat->chat.speaker ||
                voice->voice.utterance == 0U ||
                voice->voice.start_ms < chat->time_ms) {
                continue;
            }

            if (!found || voice->voice.start_ms < best_start ||
                (voice->voice.start_ms == best_start &&
                 voice->voice.utterance < best_utterance)) {
                found = true;
                best_start = voice->voice.start_ms;
                best_utterance = voice->voice.utterance;
            }
        }

        if (found) {
            chat->chat.utterance = best_utterance;
        }
    }
}
